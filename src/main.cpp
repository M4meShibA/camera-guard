#include <exception>
#include <iostream>
#include <string>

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

#include "common/config.hpp"
#include "common/logger.hpp"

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
    spdlog::info("カメラ入力: (秘密情報を含むため表示しません) 再接続間隔={}ms", cfg.camera.reconnect_interval_ms);
    spdlog::info("検知エリア: {}点, 滞留 {}秒で侵入と判定", cfg.zone.points.size(), cfg.zone.dwell_seconds);
    // Webhook URLは秘密情報なので、設定済みかどうかだけをログに出す
    spdlog::info("Discord通知: {}", cfg.notify.discord_webhook_url.empty() ? "未設定" : "設定済み");

    // TODO(第2週): ここで映像取得(capture)を開始する

    spdlog::info("初期化が完了しました");
    spdlog::shutdown();
    return 0;
}
