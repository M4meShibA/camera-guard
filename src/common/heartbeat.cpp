#include "common/heartbeat.hpp"

#include <filesystem>
#include <fstream>
#include <utility>

#include <spdlog/spdlog.h>

namespace cg {

Heartbeat::Heartbeat(std::string path, double interval_seconds)
    : path_(std::move(path)), interval_seconds_(interval_seconds) {}

void Heartbeat::beat_if_due(double now_seconds) {
    if (has_last_ && now_seconds - last_seconds_ < interval_seconds_) return;
    has_last_ = true;
    last_seconds_ = now_seconds;
    ++count_;

    try {
        const std::filesystem::path p(path_);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
        std::ofstream out(path_, std::ios::trunc);  // 書くたびに、ファイルの更新時刻が新しくなる
        out << count_ << "\n";
        if (!out && !warned_) {
            spdlog::warn("ハートビートを書き込めません: {}", path_);
            warned_ = true;
        }
    } catch (const std::exception& e) {
        if (!warned_) {
            spdlog::warn("ハートビートの書き込みで例外が発生しました: {}", e.what());
            warned_ = true;
        }
    }
}

}  // namespace cg
