#include <algorithm>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <iostream>
#include <memory>
#include <string>
#include <thread>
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
#include "common/health.hpp"
#include "common/heartbeat.hpp"
#include "common/logger.hpp"
#include "detector/detection_worker.hpp"
#include "detector/detector.hpp"
#include "detector/detection_gate.hpp"
#include "detector/motion_detector.hpp"
#include "detector/yolo_dnn_detector.hpp"
#include "notifier/cooldown.hpp"
#include "notifier/discord_notifier.hpp"
#include "notifier/notification_worker.hpp"
#include "notifier/snapshot.hpp"
#include "storage/event_store.hpp"
#include "storage/snapshot_cleaner.hpp"
#include "zone/intrusion_monitor.hpp"
#include "zone/zone.hpp"

// Ctrl+C や、終了の要求(SIGTERM)を受けたら、この旗を立てて、ループを抜ける
namespace {
std::atomic<bool> g_stop_requested{false};
void on_stop_signal(int) { g_stop_requested = true; }
}  // namespace

// 終了コード: 0 = 正常に終了 / 10 = 起動に失敗(設定やモデルの問題。再起動しても直らない)
// それ以外(クラッシュ、タスクマネージャーでの強制終了=1 など)は、見守りスクリプトが、自動で起動し直す
constexpr int kExitStartupFailure = 10;

int main(int argc, char** argv) {
#ifdef _WIN32
    // コンソールの出力をUTF-8にする(日本語のログが文字化けしないように)
    SetConsoleOutputCP(CP_UTF8);
#endif

    std::signal(SIGINT, on_stop_signal);
    std::signal(SIGTERM, on_stop_signal);
#ifdef SIGBREAK
    std::signal(SIGBREAK, on_stop_signal);  // Windowsで、コンソールを閉じたとき
#endif

    // 使い方: camera_guard.exe [設定ファイルのパス]
    const std::string config_path = (argc > 1) ? argv[1] : "config/config.json";

    // ログの設定を読む前に失敗したときは、標準エラーに出して終了する
    cg::Config cfg;
    try {
        cfg = cg::load_config(config_path);
    } catch (const std::exception& e) {
        std::cerr << "[起動失敗] " << e.what() << std::endl;
        return kExitStartupFailure;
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
        // 起動時に1回、試しに検出する。input_size がモデルと合わないときなどに、
        // 「動いているのに、検出がすべて失敗している」状態で始めないため
        detector->detect(cv::Mat::zeros(360, 640, CV_8UC3));
    } catch (const std::exception& e) {
        spdlog::error("検出器を準備できません(detector.model_path と input_size を確認してください): {}", e.what());
        spdlog::shutdown();
        return kExitStartupFailure;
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

    // 検知エリアに、人が一定時間いたら「侵入」と判定する(人ごとに追跡して、人ごとに時間を数える)
    cg::IntrusionMonitor monitor(cfg.tracking.enabled, cfg.tracking.iou_threshold, cfg.tracking.max_age_seconds,
                                 cfg.zone.dwell_seconds, cfg.zone.release_seconds);
    auto prev_zone_state = cg::IntrusionMonitor::State::Idle;
    std::uint64_t last_judged_count = 0;  // 侵入の判定に使い終わった、検出結果の番号
    if (cfg.tracking.enabled) {
        spdlog::info("人ごとの追跡を有効にしました(人ごとに、{}秒エリア内にいたら侵入と判定します)", cfg.zone.dwell_seconds);
    } else {
        spdlog::info("人ごとの追跡は無効です(エリア内に誰かいる時間で判定します)");
    }
    const auto program_start = std::chrono::steady_clock::now();

    // 第11週: 動きがないときは、AIの検出を休ませて、CPUを節約する(動き検知は、とても軽い)
    cg::MotionDetector motion(cfg.motion.pixel_threshold, cfg.motion.min_changed_ratio);
    cg::DetectionGate gate(cfg.motion.hold_seconds);
    bool gate_was_open = true;
    bool detector_active = true;
    if (cfg.motion.enabled) {
        spdlog::info("動き検知を有効にしました(動きがなくなって{}秒後に、検出を休止します)", cfg.motion.hold_seconds);
    } else {
        spdlog::info("動き検知は無効です(常にAIの検出を動かします)");
    }

    // 第10週: 「生きています」の合図を、ファイルに書く(固まったときに、見守りスクリプトが気づけるように)
    cg::Heartbeat heartbeat(cfg.watchdog.heartbeat_path, cfg.watchdog.heartbeat_interval_seconds);
    if (!cfg.display.show_window) {
        spdlog::info("映像ウィンドウなしで動きます。終了するには Ctrl+C を押してください");
    }

    // 第7〜8週: 侵入を検知したら、画像を保存して、Discordに通知する(連発は防ぐ)
    cg::Cooldown cooldown(cfg.notify.cooldown_seconds);
    std::unique_ptr<cg::NotificationWorker> notifier_worker;
    if (!cfg.notify.discord_webhook_url.empty()) {
        notifier_worker = std::make_unique<cg::NotificationWorker>(
            std::make_unique<cg::DiscordNotifier>(cfg.notify.discord_webhook_url));
        notifier_worker->start();
        spdlog::info("Discord通知を有効にしました(連発防止: {}秒)", cfg.notify.cooldown_seconds);
    } else {
        spdlog::warn("Discord通知は無効です(notify.discord_webhook_url が未設定)。画像の保存だけ行います");
    }
    bool snapshot_pending = false;
    double pending_dwell = 0.0;
    int pending_people = 0;
    std::string pending_detail;

    // 第9週: 出来事(起動・侵入・カメラの切断と復帰)を、SQLiteに記録する。管理画面(Python)は、これを読む
    std::unique_ptr<cg::EventStore> store;
    try {
        store = std::make_unique<cg::EventStore>(cfg.storage.db_path);
        spdlog::info("イベント履歴を記録します: {}", cfg.storage.db_path);
    } catch (const std::exception& e) {
        // 記録の不具合で、監視そのものは止めない
        spdlog::warn("イベント履歴のデータベースを使えません(記録せずに続けます): {}", e.what());
    }
    auto record = [&store](const cg::Event& event) {
        if (store) store->insert(event, std::time(nullptr));
    };
    auto record_kind = [&record](const char* kind, const char* detail = "") {
        cg::Event event;
        event.kind = kind;
        event.detail = detail;
        record(event);
    };
    record_kind("started");
    bool prev_camera_ok = false;
    bool ever_connected = false;

    // 監視できていない状態が続いたら、通知する(画像なし。侵入の連発防止とは、別に扱う)
    cg::OutageAlert camera_alert(cg::kCameraStallSeconds);
    cg::OutageAlert detector_alert(0.0);
    auto notify_text = [&notifier_worker](const std::string& text) {
        if (!notifier_worker) return;
        cg::Notification n;
        n.message = text + "\n時刻: " + cg::format_time(std::time(nullptr), "%Y-%m-%d %H:%M:%S");
        notifier_worker->enqueue(std::move(n));
    };
    bool prev_threads_ok = true;

    // 1秒ごとに計算する数字
    auto window_start = std::chrono::steady_clock::now();
    int frames_in_window = 0;
    std::uint64_t processed_at_window_start = 0;
    double view_fps = 0.0;    // 映像が更新された回数/秒
    double detect_fps = 0.0;  // 検出が終わった回数/秒

    // 古い侵入時の画像を、起動したときと、そのあと1日ごとに消す(人が映るので、残しすぎない)
    constexpr double kCleanupIntervalSeconds = 24.0 * 60.0 * 60.0;
    double next_cleanup = 0.0;
    if (cfg.notify.snapshot_keep_days > 0) {
        spdlog::info("侵入時の画像は、{}日たつと自動で消します", cfg.notify.snapshot_keep_days);
    }

    while (!g_stop_requested) {
        std::uint64_t id = 0;
        // 読み取りが固まったときは、つながっていても「切断」とみなす(最後の画像を、今の映像として扱わない)
        const double capture_idle = capture.idle_seconds();
        const double dark_seconds = capture.dark_seconds();
        const bool connected = capture.connected();
        const bool camera_ok = cg::camera_ok(connected, capture_idle, dark_seconds);
        const char* camera_problem = dark_seconds > 0.0 ? "映像が真っ黒" : "映像が届かない";
        const bool have_frame = capture.get_latest(frame, id) && camera_ok;
        const double loop_sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - program_start).count();

        if (loop_sec >= next_cleanup) {
            next_cleanup = loop_sec + kCleanupIntervalSeconds;
            cg::delete_old_snapshots(cfg.notify.snapshot_dir, cfg.notify.snapshot_keep_days, std::time(nullptr));
        }

        // カメラがつながった/切れたことを、履歴に残す
        if (camera_ok != prev_camera_ok) {
            if (camera_ok) {
                record_kind(ever_connected ? "camera_restored" : "camera_connected");
                ever_connected = true;
            } else {
                record_kind("camera_lost", camera_problem);
            }
            prev_camera_ok = camera_ok;
        }
        const auto camera_change = camera_alert.update(cg::camera_feed_good(connected, capture_idle, dark_seconds), loop_sec);
        if (camera_change == cg::OutageAlert::Change::Lost) {
            spdlog::error("カメラの異常({})。監視できていません", camera_problem);
            if (!ever_connected) record_kind("camera_lost", camera_problem);  // 起動してから、一度もつながっていない
            notify_text(dark_seconds > 0.0
                            ? "【カメラ異常】映像が真っ黒です。監視できていません\n(カメラの不調、レンズがふさがれた、部屋が真っ暗など)"
                            : "【カメラ異常】映像が届いていません。監視できていません");
        } else if (camera_change == cg::OutageAlert::Change::Restored) {
            notify_text("【復帰】カメラの映像が戻りました");
        }

        if (!have_frame) {
            worker.clear_result();  // 切断中は、古い検出結果を残さない
            motion.reset();         // 映像が途切れたら、動き検知の背景も捨てる
        } else if (id != last_id) {
            last_id = id;
            ++frames_in_window;

            // 動きがあるか(軽い処理)を調べて、AIの検出(重い処理)を動かすかを決める
            bool run_detector = true;
            if (cfg.motion.enabled) {
                const bool moving = motion.update(frame);
                const bool person_seen = !worker.get_result().detections.empty();
                const double t_now = std::chrono::duration<double>(std::chrono::steady_clock::now() - program_start).count();
                run_detector = gate.should_detect(moving, person_seen, t_now);
                if (run_detector != gate_was_open) {
                    spdlog::info(run_detector ? "動きを検知しました。AIの検出を再開します"
                                              : "動きがないため、AIの検出を休止します(CPUを節約)");
                    gate_was_open = run_detector;
                }
            }
            detector_active = run_detector;
            if (run_detector) worker.submit(frame, id);  // 検出スレッドに渡す(検出の完了は待たない)
        }

        const cg::DetectionWorker::Result result = worker.get_result();

        // AIの検出が、機能しているか
        const bool detector_ok = cg::detector_ok(result.consecutive_failures, worker.busy_seconds());
        const auto detector_change = detector_alert.update(detector_ok, loop_sec);
        if (detector_change == cg::OutageAlert::Change::Lost) {
            spdlog::error("AIの検出が機能していません(続けて{}回失敗)。監視できていません", result.consecutive_failures);
            record_kind("detector_failed");
            notify_text("【検出異常】AIの検出が機能していません。監視できていません");
        } else if (detector_change == cg::OutageAlert::Change::Restored) {
            record_kind("detector_restored");
            notify_text("【復帰】AIの検出が戻りました");
        }

        const auto now = std::chrono::steady_clock::now();
        // 映像取得か検出が固まっていたら、合図を止める。見守りスクリプトが気づいて、起動し直す
        const bool threads_ok =
            detector_ok && cg::capture_thread_ok(capture_idle, cfg.camera.reconnect_interval_ms / 1000.0);
        if (threads_ok) {
            heartbeat.beat_if_due(std::chrono::duration<double>(now - program_start).count());
        } else if (prev_threads_ok) {
            spdlog::error("映像取得か検出が機能していないため、生存の合図を止めます(見守りスクリプトが起動し直します)");
        }
        prev_threads_ok = threads_ok;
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

        // 検出された人の「足元」(枠の下辺の中央)が、検知エリアの中にあるかを調べる
        std::vector<bool> in_zone(result.detections.size(), false);
        int people_in_zone = 0;
        if (have_frame && frame.cols > 0 && frame.rows > 0) {
            for (std::size_t i = 0; i < result.detections.size(); ++i) {
                const cv::Rect& b = result.detections[i].box;
                // 画面の幅・高さを1.0とした座標にして、設定ファイルのエリアと比べる
                const cg::Point foot = cg::foot_point(b.x, b.y, b.width, b.height, frame.cols, frame.rows);
                in_zone[i] = cg::point_in_polygon(cfg.zone.points, foot);
                if (in_zone[i]) ++people_in_zone;
            }
        }

        // 滞留時間を数えて、侵入かどうかを判定する
        const double now_sec = std::chrono::duration<double>(now - program_start).count();
        const bool new_result = result.processed_count != last_judged_count;
        last_judged_count = result.processed_count;
        bool intrusion_started = false;
        std::string intrusion_detail;
        if (!have_frame) {
            monitor.video_lost(now_sec);
        } else if (new_result || !detector_active) {
            // 新しい検出結果が出たとき(と、検出の休止中)だけ、時間を進める。
            // 検出を待っている間に、古い結果で「まだいる」と数えないため
            std::vector<cg::IntrusionMonitor::Observation> observations;
            for (std::size_t i = 0; i < result.detections.size(); ++i) {
                const cv::Rect& b = result.detections[i].box;
                observations.push_back({{static_cast<double>(b.x), static_cast<double>(b.y),
                                         static_cast<double>(b.width), static_cast<double>(b.height)},
                                        in_zone[i]});
            }
            intrusion_started = monitor.update(observations, now_sec);
        }
        const auto zone_state = monitor.status().state;
        const double zone_dwell = monitor.status().dwell_seconds;
        const auto& zone_people = monitor.status().people;       // エリア内の人ごとの滞留(追跡が有効なとき)
        const auto& detection_track_ids = monitor.track_ids();  // 直近の検出それぞれに付いたID
        if (intrusion_started) {
            if (cfg.tracking.enabled) {
                intrusion_detail = "ID:";
                for (const int track_id : monitor.newly_intruding()) intrusion_detail += " " + std::to_string(track_id);
                intrusion_detail += " / ";
            }
            intrusion_detail += "エリア内の人数: " + std::to_string(people_in_zone);
        }

        if (intrusion_started) {
            spdlog::warn("侵入を検知しました(エリア内に{:.1f}秒、エリア内の人数: {}人)", zone_dwell, people_in_zone);
            snapshot_pending = true;  // 枠などを描き終わったあとで、画像を保存する
            pending_dwell = zone_dwell;
            pending_people = people_in_zone;
            pending_detail = intrusion_detail;
        }
        if (prev_zone_state == cg::IntrusionMonitor::State::Intruding &&
            zone_state == cg::IntrusionMonitor::State::Idle) {
            spdlog::info("エリア内に人がいなくなりました(侵入状態を解除)");
        }
        prev_zone_state = zone_state;

        // 映像がないとき(切断中)は、黒い画面を出す。映像があるときは、コピーに枠を描く
        cv::Mat view = have_frame ? frame.clone() : cv::Mat::zeros(360, 640, CV_8UC3);

        if (have_frame) {
            // 検知エリアを描く(色:待機=青、人がいる=黄、侵入=赤)
            cv::Scalar zone_color(255, 128, 0);
            if (zone_state == cg::IntrusionMonitor::State::Present) zone_color = cv::Scalar(0, 255, 255);
            if (zone_state == cg::IntrusionMonitor::State::Intruding) zone_color = cv::Scalar(0, 0, 255);
            std::vector<cv::Point> polygon;
            for (const auto& p : cfg.zone.points) {
                polygon.emplace_back(static_cast<int>(p.x * view.cols), static_cast<int>(p.y * view.rows));
            }
            cv::polylines(view, polygon, true, zone_color, 2);

            // 枠は、直近に検出が終わったフレームのもの。少し遅れて、ついてくる
            // エリア内の人は赤、外の人は緑。足元の点も描く
            for (std::size_t i = 0; i < result.detections.size(); ++i) {
                const auto& d = result.detections[i];
                const cv::Scalar color = in_zone[i] ? cv::Scalar(0, 0, 255) : cv::Scalar(0, 255, 0);
                cv::rectangle(view, d.box, color, 2);
                cv::circle(view, cv::Point(d.box.x + d.box.width / 2, d.box.y + d.box.height), 4, color, -1);
                char label[48];
                const bool has_id = cfg.tracking.enabled && i < detection_track_ids.size();
                if (has_id) {
                    // 「ID3  2.1s」のように、人ごとの番号と、エリア内にいる時間を出す
                    double person_dwell = -1.0;
                    for (const auto& person : zone_people) {
                        if (person.track_id == detection_track_ids[i]) person_dwell = person.dwell_seconds;
                    }
                    if (person_dwell >= 0.0) {
                        std::snprintf(label, sizeof(label), "ID%d  %.1fs", detection_track_ids[i], person_dwell);
                    } else {
                        std::snprintf(label, sizeof(label), "ID%d", detection_track_ids[i]);
                    }
                } else {
                    std::snprintf(label, sizeof(label), "person %.2f", d.confidence);
                }
                cv::putText(view, label, cv::Point(d.box.x, std::max(d.box.y - 6, 14)),
                            cv::FONT_HERSHEY_SIMPLEX, 0.5, color, 1);
            }

            // 画面の左上に、エリアの状態を出す
            char zone_text[64];
            if (zone_state == cg::IntrusionMonitor::State::Intruding) {
                std::snprintf(zone_text, sizeof(zone_text), "INTRUSION (%.1fs)", zone_dwell);
            } else if (zone_state == cg::IntrusionMonitor::State::Present) {
                std::snprintf(zone_text, sizeof(zone_text), "in zone: %.1fs / %.1fs", zone_dwell,
                              cfg.zone.dwell_seconds);
            } else {
                std::snprintf(zone_text, sizeof(zone_text), "zone: clear");
            }
            cv::putText(view, zone_text, cv::Point(10, 28), cv::FONT_HERSHEY_SIMPLEX, 0.8, zone_color, 2);
        }

        if (!camera_ok) {
            cv::putText(view, dark_seconds > 0.0 ? "NO IMAGE (DARK)" : "NO SIGNAL / RECONNECTING", cv::Point(20, 40),
                        cv::FONT_HERSHEY_SIMPLEX, 0.8, cv::Scalar(0, 0, 255), 2);
        }
        char status[192];
        std::snprintf(status, sizeof(status),
                      "view: %.0f fps  detect: %.1f /s (%.0f ms) [%s]  persons: %zu  reconnects: %llu",
                      view_fps, detect_fps, result.infer_ms, detector_active ? "ON" : "IDLE", result.detections.size(),
                      static_cast<unsigned long long>(capture.reconnect_count()));
        cv::putText(view, status, cv::Point(10, view.rows - 12), cv::FONT_HERSHEY_SIMPLEX, 0.5,
                    cv::Scalar(0, 255, 0), 1);

        // 侵入を検知した瞬間の画面(枠・エリア付き)を保存して、通知する。履歴にも残す
        if (snapshot_pending && have_frame) {
            snapshot_pending = false;
            const std::time_t wall_time = std::time(nullptr);
            const std::string path = cg::save_snapshot(view, cfg.notify.snapshot_dir, wall_time);
            bool notified = false;
            if (!path.empty()) {
                spdlog::info("侵入時の画像を保存しました: {}", path);
                // 画像は毎回保存するが、通知は、連発防止の時間が空いているときだけ
                if (notifier_worker && cooldown.try_acquire(now_sec)) {
                    cg::Notification n;
                    n.message = "【侵入検知】エリア内に人を検知しました\n時刻: " +
                                cg::format_time(wall_time, "%Y-%m-%d %H:%M:%S") +
                                "\nエリア内の人数: " + std::to_string(pending_people) + "人";
                    n.image_path = path;
                    notifier_worker->enqueue(std::move(n));
                    notified = true;
                } else if (notifier_worker) {
                    spdlog::info("連発防止のため、通知は送りません");
                }
            }
            cg::Event event;
            event.kind = "intrusion";
            event.dwell_seconds = pending_dwell;
            event.snapshot_path = path;
            event.notified = notified;
            event.detail = pending_detail;
            record(event);
        }

        if (cfg.display.show_window) {
            cv::imshow(window_name, view);
            const int key = cv::waitKey(10);
            if (key == 27 || key == 'q') break;  // Esc か q で終了
        } else {
            std::this_thread::sleep_for(std::chrono::milliseconds(10));  // ウィンドウなし: CPUを使いすぎないよう、少し休む
        }
    }
    if (g_stop_requested) spdlog::info("終了の要求を受けました");

    record_kind("stopped");
    capture.stop();
    worker.stop();
    if (notifier_worker) notifier_worker->stop();
    cv::destroyAllWindows();
    spdlog::info("終了します");
    spdlog::shutdown();
    return 0;
}
