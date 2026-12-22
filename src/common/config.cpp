#include "common/config.hpp"

#include <fstream>
#include <set>
#include <stdexcept>

#include <nlohmann/json.hpp>

namespace cg {
namespace {

using json = nlohmann::json;

// キーがあればその値、なければ既定値を返す
template <typename T>
T get_or(const json& j, const char* key, const T& fallback) {
    return j.contains(key) ? j.at(key).get<T>() : fallback;
}

void validate(const Config& c) {
    if (c.camera.source.empty()) {
        throw std::runtime_error("camera.source が空です");
    }
    if (c.camera.source == "name:") {
        throw std::runtime_error("camera.source の name: のあとに、カメラの名前を書いてください");
    }
    if (c.camera.reconnect_interval_ms <= 0) {
        throw std::runtime_error("camera.reconnect_interval_ms は1以上にしてください");
    }
    if (c.detector.model_path.empty()) {
        throw std::runtime_error("detector.model_path が空です");
    }
    if (c.detector.confidence_threshold < 0.0 || c.detector.confidence_threshold > 1.0) {
        throw std::runtime_error("detector.confidence_threshold は0.0〜1.0にしてください");
    }
    if (c.detector.nms_threshold < 0.0 || c.detector.nms_threshold > 1.0) {
        throw std::runtime_error("detector.nms_threshold は0.0〜1.0にしてください");
    }
    if (c.detector.input_size < 32) {
        throw std::runtime_error("detector.input_size は32以上にしてください");
    }
    if (c.motion.pixel_threshold < 1 || c.motion.pixel_threshold > 255) {
        throw std::runtime_error("motion.pixel_threshold は1〜255にしてください");
    }
    if (c.motion.min_changed_ratio < 0.0 || c.motion.min_changed_ratio > 1.0) {
        throw std::runtime_error("motion.min_changed_ratio は0.0〜1.0にしてください");
    }
    if (c.motion.hold_seconds < 0.0) {
        throw std::runtime_error("motion.hold_seconds は0以上にしてください");
    }
    if (c.tracking.iou_threshold < 0.0 || c.tracking.iou_threshold > 1.0) {
        throw std::runtime_error("tracking.iou_threshold は0.0〜1.0にしてください");
    }
    if (c.tracking.max_age_seconds < 0.0) {
        throw std::runtime_error("tracking.max_age_seconds は0以上にしてください");
    }
    if (c.zone.points.size() < 3) {
        throw std::runtime_error("zone.points は3点以上必要です");
    }
    for (const auto& p : c.zone.points) {
        if (p.x < 0.0 || p.x > 1.0 || p.y < 0.0 || p.y > 1.0) {
            throw std::runtime_error("zone.points の値は0.0〜1.0にしてください");
        }
    }
    if (c.zone.dwell_seconds < 0.0) {
        throw std::runtime_error("zone.dwell_seconds は0以上にしてください");
    }
    if (c.zone.release_seconds < 0.0) {
        throw std::runtime_error("zone.release_seconds は0以上にしてください");
    }
    if (c.notify.snapshot_dir.empty()) {
        throw std::runtime_error("notify.snapshot_dir が空です");
    }
    if (c.notify.snapshot_keep_days < 0) {
        throw std::runtime_error("notify.snapshot_keep_days は0以上にしてください(0なら消さない)");
    }
    if (c.storage.db_path.empty()) {
        throw std::runtime_error("storage.db_path が空です");
    }
    if (c.watchdog.heartbeat_path.empty()) {
        throw std::runtime_error("watchdog.heartbeat_path が空です");
    }
    if (c.watchdog.heartbeat_interval_seconds <= 0.0) {
        throw std::runtime_error("watchdog.heartbeat_interval_seconds は0より大きくしてください");
    }
    if (c.notify.cooldown_seconds < 0) {
        throw std::runtime_error("notify.cooldown_seconds は0以上にしてください");
    }
    static const std::set<std::string> levels = {"trace", "debug", "info", "warn", "error"};
    if (levels.count(c.log.level) == 0) {
        throw std::runtime_error("log.level は trace/debug/info/warn/error のどれかにしてください");
    }
}

}  // namespace

Config load_config(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs) {
        throw std::runtime_error("設定ファイルを開けません: " + path);
    }

    json j;
    try {
        ifs >> j;
    } catch (const json::exception& e) {
        throw std::runtime_error(std::string("設定ファイルのJSONが正しくありません: ") + e.what());
    }

    Config c;
    try {
        const json& cam = j.at("camera");
        c.camera.source = cam.at("source").get<std::string>();
        c.camera.reconnect_interval_ms = get_or<int>(cam, "reconnect_interval_ms", 3000);

        if (j.contains("detector")) {
            const json& d = j.at("detector");
            c.detector.model_path = get_or<std::string>(d, "model_path", "models/yolo11n.onnx");
            c.detector.confidence_threshold = get_or<double>(d, "confidence_threshold", 0.5);
            c.detector.nms_threshold = get_or<double>(d, "nms_threshold", 0.45);
            c.detector.input_size = get_or<int>(d, "input_size", 640);
        }

        if (j.contains("motion")) {
            const json& m = j.at("motion");
            c.motion.enabled = get_or<bool>(m, "enabled", true);
            c.motion.pixel_threshold = get_or<int>(m, "pixel_threshold", 25);
            c.motion.min_changed_ratio = get_or<double>(m, "min_changed_ratio", 0.005);
            c.motion.hold_seconds = get_or<double>(m, "hold_seconds", 5.0);
        }

        if (j.contains("tracking")) {
            const json& t = j.at("tracking");
            c.tracking.enabled = get_or<bool>(t, "enabled", true);
            c.tracking.iou_threshold = get_or<double>(t, "iou_threshold", 0.2);
            c.tracking.max_age_seconds = get_or<double>(t, "max_age_seconds", 1.5);
        }

        const json& zone = j.at("zone");
        for (const auto& p : zone.at("points")) {
            if (!p.is_array() || p.size() != 2) {
                throw std::runtime_error("zone.points は [x, y] の組の配列にしてください");
            }
            c.zone.points.push_back({p[0].get<double>(), p[1].get<double>()});
        }
        c.zone.dwell_seconds = get_or<double>(zone, "dwell_seconds", 2.0);
        c.zone.release_seconds = get_or<double>(zone, "release_seconds", 1.5);

        if (j.contains("notify")) {
            const json& n = j.at("notify");
            c.notify.discord_webhook_url = get_or<std::string>(n, "discord_webhook_url", "");
            c.notify.cooldown_seconds = get_or<int>(n, "cooldown_seconds", 60);
            c.notify.snapshot_dir = get_or<std::string>(n, "snapshot_dir", "snapshots");
            c.notify.snapshot_keep_days = get_or<int>(n, "snapshot_keep_days", 30);
        }
        if (j.contains("storage")) {
            const json& st = j.at("storage");
            c.storage.db_path = get_or<std::string>(st, "db_path", "data/camera_guard.db");
        }
        if (j.contains("display")) {
            c.display.show_window = get_or<bool>(j.at("display"), "show_window", true);
        }
        if (j.contains("watchdog")) {
            const json& w = j.at("watchdog");
            c.watchdog.heartbeat_path = get_or<std::string>(w, "heartbeat_path", "data/heartbeat.txt");
            c.watchdog.heartbeat_interval_seconds = get_or<double>(w, "heartbeat_interval_seconds", 5.0);
        }
        if (j.contains("log")) {
            const json& l = j.at("log");
            c.log.level = get_or<std::string>(l, "level", "info");
            c.log.file = get_or<std::string>(l, "file", "logs/camera_guard.log");
        }
    } catch (const json::exception& e) {
        // 必須キーがない、型が違う、など
        throw std::runtime_error(std::string("設定ファイルの内容が正しくありません: ") + e.what());
    }

    validate(c);
    return c;
}

}  // namespace cg
