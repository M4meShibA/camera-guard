#pragma once
#include <string>
#include <vector>

namespace cg {

struct Point {
    double x;  // 0.0〜1.0(画面の左端〜右端)
    double y;  // 0.0〜1.0(画面の上端〜下端)
};

struct CameraConfig {
    std::string source;                // カメラ番号("0")、カメラの名前("name:Camo")、動画ファイルのパス(RTSPのURLは、未対応)
    int reconnect_interval_ms = 3000;  // 切れたとき、再接続を試す間隔
};

struct DetectorConfig {
    std::string model_path = "models/yolo11n.onnx";
    double confidence_threshold = 0.5;  // これ未満の自信の検出は捨てる
    double nms_threshold = 0.45;        // 重なった枠を、1つにまとめる強さ
    int input_size = 640;               // モデルの入力サイズ(書き出し時の imgsz と同じ)
};

struct MotionConfig {
    bool enabled = true;               // false なら、動き検知を使わず、常にAIの検出を動かす
    int pixel_threshold = 25;          // 明るさが、これ以上変わった画素を「変化」とみなす(1〜255。小さいほど敏感)
    double min_changed_ratio = 0.005;  // 変化した画素が、画面のこの割合以上なら「動き」(0.0〜1.0。小さいほど敏感)
    double hold_seconds = 5.0;         // 動き・人がなくなってから、この秒数は、検出を続ける
};

struct TrackingConfig {
    bool enabled = true;           // true: 人ごとに追跡して、人ごとに滞留時間を数える / false: 「エリア内に誰かいる」時間を数える
    double iou_threshold = 0.2;    // 前回の人と同じ人とみなす、枠の重なり具合の下限(0.0〜1.0)
    double max_age_seconds = 1.5;  // この秒数、見えない人は、追跡をやめる
};

struct ZoneConfig {
    std::vector<Point> points;   // 検知エリアの頂点(3点以上)
    double dwell_seconds = 2.0;  // この秒数いたら侵入と判定
    double release_seconds = 1.5;  // 人が見えなくなってから、この秒数たったら「いなくなった」とみなす
};

struct NotifyConfig {
    std::string discord_webhook_url;  // 秘密情報。ログに出さない
    int cooldown_seconds = 60;        // 通知の連発を防ぐ間隔
    std::string snapshot_dir = "snapshots";  // 侵入時の画像の保存先
    int snapshot_keep_days = 30;      // 撮影からこの日数より古い画像を、自動で消す(0なら消さない)
};

struct StorageConfig {
    std::string db_path = "data/camera_guard.db";  // イベント履歴(SQLite)の保存先
};

struct DisplayConfig {
    bool show_window = true;  // false にすると、映像ウィンドウを出さずに動く(常時稼働向け。終了は Ctrl+C)
};

struct WatchdogConfig {
    std::string heartbeat_path = "data/heartbeat.txt";  // 生存の合図を書くファイル
    double heartbeat_interval_seconds = 5.0;            // 合図を書く間隔
};

struct LogConfig {
    std::string level = "info";  // trace/debug/info/warn/error
    std::string file = "logs/camera_guard.log";
};

struct Config {
    CameraConfig camera;
    DetectorConfig detector;
    MotionConfig motion;
    TrackingConfig tracking;
    ZoneConfig zone;
    NotifyConfig notify;
    StorageConfig storage;
    DisplayConfig display;
    WatchdogConfig watchdog;
    LogConfig log;
};

// 設定ファイル(JSON)を読み込む。
// 開けない・形式が違う・値がおかしいときは std::runtime_error を投げる。
Config load_config(const std::string& path);

}  // namespace cg
