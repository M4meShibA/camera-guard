#pragma once
#include <string>
#include <vector>

namespace cg {

struct Point {
    double x;  // 0.0〜1.0(画面の左端〜右端)
    double y;  // 0.0〜1.0(画面の上端〜下端)
};

struct CameraConfig {
    std::string source;                // RTSPのURL、動画ファイルのパスなど
    int reconnect_interval_ms = 3000;  // 切れたとき、再接続を試す間隔
};

struct ZoneConfig {
    std::vector<Point> points;   // 検知エリアの頂点(3点以上)
    double dwell_seconds = 2.0;  // この秒数いたら侵入と判定
};

struct NotifyConfig {
    std::string discord_webhook_url;  // 秘密情報。ログに出さない
    int cooldown_seconds = 60;        // 通知の連発を防ぐ間隔
};

struct LogConfig {
    std::string level = "info";  // trace/debug/info/warn/error
    std::string file = "logs/camera_guard.log";
};

struct Config {
    CameraConfig camera;
    ZoneConfig zone;
    NotifyConfig notify;
    LogConfig log;
};

// 設定ファイル(JSON)を読み込む。
// 開けない・形式が違う・値がおかしいときは std::runtime_error を投げる。
Config load_config(const std::string& path);

}  // namespace cg
