#include <chrono>
#include <cstdint>
#include <cstdio>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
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

    // 第2週: 映像取得(切れたら自動で再接続)
    cg::ReconnectingCapture capture(cfg.camera.source, cfg.camera.reconnect_interval_ms);
    capture.start();
    spdlog::info("映像取得を開始しました。終了するには、映像ウィンドウで q か Esc を押してください");

    const std::string window_name = "camera_guard";
    cv::Mat frame;
    std::uint64_t last_id = 0;
    std::vector<cg::Detection> detections;
    double infer_ms = 0.0;
    std::size_t last_person_count = 0;

    // FPS(1秒ごとに、直近の1秒間で何フレーム処理したかを計算)
    auto fps_start = std::chrono::steady_clock::now();
    int frames_in_window = 0;
    double fps = 0.0;

    while (true) {
        std::uint64_t id = 0;
        const bool have_frame = capture.get_latest(frame, id);

        if (!have_frame) {
            detections.clear();  // 切断中は、古い検出結果を残さない
        } else if (id != last_id) {
            // 新しいフレームが来たときだけ、検出する
            last_id = id;
            ++frames_in_window;

            const auto t0 = std::chrono::steady_clock::now();
            try {
                detections = detector->detect(frame);
            } catch (const std::exception& e) {
                spdlog::warn("検出に失敗しました: {}", e.what());
                detections.clear();
            }
            infer_ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

            if (detections.size() != last_person_count) {
                spdlog::info("検出人数が変わりました: {}人 → {}人", last_person_count, detections.size());
                last_person_count = detections.size();
            }
        }

        const auto now = std::chrono::steady_clock::now();
        const double elapsed = std::chrono::duration<double>(now - fps_start).count();
        if (elapsed >= 1.0) {
            fps = frames_in_window / elapsed;
            frames_in_window = 0;
            fps_start = now;
        }

        // 映像がないとき(切断中)は、黒い画面を出す。映像があるときは、コピーに枠を描く
        cv::Mat view = have_frame ? frame.clone() : cv::Mat::zeros(360, 640, CV_8UC3);

        for (const auto& d : detections) {
            cv::rectangle(view, d.box, cv::Scalar(0, 255, 0), 2);
            char label[32];
            std::snprintf(label, sizeof(label), "person %.2f", d.confidence);
            cv::putText(view, label, cv::Point(d.box.x, std::max(d.box.y - 6, 14)),
                        cv::FONT_HERSHEY_SIMPLEX, 0.5, cv::Scalar(0, 255, 0), 1);
        }

        if (!capture.connected()) {
            cv::putText(view, "NO SIGNAL / RECONNECTING", cv::Point(20, 40),
                        cv::FONT_HERSHEY_SIMPLEX, 0.8, cv::Scalar(0, 0, 255), 2);
        }
        char status[128];
        std::snprintf(status, sizeof(status), "FPS: %.1f  infer: %.0f ms  persons: %zu  reconnects: %llu",
                      fps, infer_ms, detections.size(),
                      static_cast<unsigned long long>(capture.reconnect_count()));
        cv::putText(view, status, cv::Point(10, view.rows - 12), cv::FONT_HERSHEY_SIMPLEX, 0.55,
                    cv::Scalar(0, 255, 0), 2);

        cv::imshow(window_name, view);

        const int key = cv::waitKey(10);
        if (key == 27 || key == 'q') break;  // Esc か q で終了
    }

    capture.stop();
    cv::destroyAllWindows();
    spdlog::info("終了します");
    spdlog::shutdown();
    return 0;
}
