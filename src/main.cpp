#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include <opencv2/highgui.hpp>
#include <opencv2/imgproc.hpp>
#include <spdlog/spdlog.h>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include "capture/reconnecting_capture.hpp"
#include "common/config.hpp"
#include "common/logger.hpp"
#include "detector/detection_worker.hpp"
#include "detector/detector.hpp"
#include "detector/yolo_dnn_detector.hpp"

int main(int argc, char** argv) {
#ifdef _WIN32
    // コンソールの出力をUTF-8にする(日本語のログが文字化けしないように)
    SetConsoleOutputCP(CP_UTF8);
#endif

    // 使い方: camera_guard.exe [設定ファイルのパス]
    const std::string config_path = (argc > 1) ? argv[1] : "config/config.json";

    // ログの設定を読む前に失敗したときは、標準エラーに出して終了する
    cg::Config cfg;
    try {
        cfg = cg::load_config(config_path);
    } catch (const std::exception& e) {
        std::cerr << "[起動失敗] " << e.what() << std::endl;
        return 1;
    }

    cg::init_logger(cfg.log.level, cfg.log.file);

    spdlog::info("camera_guard を起動しました");
    spdlog::info("設定ファイル: {}", config_path);
    // カメラURLにはIDやパスワードが含まれることがあるので、ログには出さない
    spdlog::info("再接続間隔={}ms", cfg.camera.reconnect_interval_ms);
    spdlog::info("検知エリア: {}点, 滞留 {}秒で侵入と判定", cfg.zone.points.size(), cfg.zone.dwell_seconds);
    // Webhook URLは秘密情報なので、設定済みかどうかだけをログに出す
    spdlog::info("Discord通知: {}", cfg.notify.discord_webhook_url.empty() ? "未設定" : "設定済み");

    // 第3週: 検出器を読み込む(IDetector型で持つので、あとでモデルを差し替えやすい)
    std::unique_ptr<cg::IDetector> detector;
    try {
        detector = std::make_unique<cg::YoloDnnDetector>(
            cfg.detector.model_path, static_cast<float>(cfg.detector.confidence_threshold),
            static_cast<float>(cfg.detector.nms_threshold), cfg.detector.input_size);
    } catch (const std::exception& e) {
        spdlog::error("検出器を準備できません: {}", e.what());
        spdlog::shutdown();
        return 1;
    }
    spdlog::info("検出器を読み込みました: {}", cfg.detector.model_path);

    // 第4週: 検出を別スレッドで行う(表示は、検出を待たない)
    cg::DetectionWorker worker(std::move(detector));
    worker.start();

    // 第2週: 映像取得(切れたら自動で再接続)
    cg::ReconnectingCapture capture(cfg.camera.source, cfg.camera.reconnect_interval_ms);
    capture.start();
    spdlog::info("映像取得を開始しました。終了するには、映像ウィンドウで q か Esc を押してください");

    const std::string window_name = "camera_guard";
    cv::Mat frame;
    std::uint64_t last_id = 0;
    std::size_t last_person_count = 0;

    // 1秒ごとに計算する数字
    auto window_start = std::chrono::steady_clock::now();
    int frames_in_window = 0;
    std::uint64_t processed_at_window_start = 0;
    double view_fps = 0.0;    // 映像が更新された回数/秒
    double detect_fps = 0.0;  // 検出が終わった回数/秒

    while (true) {
        std::uint64_t id = 0;
        const bool have_frame = capture.get_latest(frame, id);

        if (!have_frame) {
            worker.clear_result();  // 切断中は、古い検出結果を残さない
        } else if (id != last_id) {
            // 新しいフレームが来たら、検出スレッドに渡す(検出の完了は待たない)
            last_id = id;
            ++frames_in_window;
            worker.submit(frame, id);
        }

        const cg::DetectionWorker::Result result = worker.get_result();

        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(now - window_start).count();
        if (elapsed >= 1.0) {
            view_fps = frames_in_window / elapsed;
            detect_fps = static_cast<double>(result.processed_count - processed_at_window_start) / elapsed;
            frames_in_window = 0;
            processed_at_window_start = result.processed_count;
            window_start = now;
        }

        if (have_frame && result.detections.size() != last_person_count) {
            spdlog::info("検出人数が変わりました: {}人 → {}人", last_person_count, result.detections.size());
            last_person_count = result.detections.size();
        }

        // 映像がないとき(切断中)は、黒い画面を出す。映像があるときは、コピーに枠を描く
        cv::Mat view = have_frame ? frame.clone() : cv::Mat::zeros(360, 640, CV_8UC3);

        if (have_frame) {
            // 枠は、直近に検出が終わったフレームのもの。少し遅れて、ついてくる
            for (const auto& d : result.detections) {
                cv::rectangle(view, d.box, cv::Scalar(0, 255, 0), 2);
                char label[32];
                std::snprintf(label, sizeof(label), "person %.2f", d.confidence);
                cv::putText(view, label, cv::Point(d.box.x, std::max(d.box.y - 6, 14)),
                            cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 255, 0), 1);
            }
        }

        if (!capture.connected()) {
            cv::putText(view, "NO SIGNAL / RECONNECTING", cv::Point(20, 40),
                        cv::FONT_HERSHEY_SIMPLEX, 0.8, cv::Scalar(0, 0, 255), 2);
        }
        char status[160];
        std::snprintf(status, sizeof(status),
                      "view: %.0f fps  detect: %.1f /s (%.0f ms)  persons: %zu  reconnects: %llu",
                      view_fps, detect_fps, result.infer_ms, result.detections.size(),
                      static_cast<unsigned long long>(capture.reconnect_count()));
        cv::putText(view, status, cv::Point(10, view.rows - 12), cv::FONT_HERSHEY_SIMPLEX, 0.5,
                    cv::Scalar(0, 255, 0), 1);

        cv::imshow(window_name, view);

        const int key = cv::waitKey(10);
        if (key == 27 || key == 'q') break;  // Esc か q で終了
    }

    capture.stop();
    worker.stop();
    cv::destroyAllWindows();
    spdlog::info("終了します");
    spdlog::shutdown();
    return 0;
}
