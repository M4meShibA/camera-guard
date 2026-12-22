#include "storage/snapshot_cleaner.hpp"

#include <filesystem>
#include <regex>
#include <system_error>
#include <vector>

#include <spdlog/spdlog.h>

namespace cg {
namespace {

// ファイル名から、撮影日時を読む。このプログラムが付けた名前でなければ false
bool parse_taken_time(const std::string& name, std::time_t& taken) {
    static const std::regex pattern(R"(intrusion_(\d{4})(\d{2})(\d{2})_(\d{2})(\d{2})(\d{2})\.jpg)");
    std::smatch m;
    if (!std::regex_match(name, m, pattern)) return false;

    std::tm tm{};
    tm.tm_year = std::stoi(m[1]) - 1900;
    tm.tm_mon = std::stoi(m[2]) - 1;
    tm.tm_mday = std::stoi(m[3]);
    tm.tm_hour = std::stoi(m[4]);
    tm.tm_min = std::stoi(m[5]);
    tm.tm_sec = std::stoi(m[6]);
    tm.tm_isdst = -1;
    const std::tm given = tm;
    taken = std::mktime(&tm);
    // 「13月」のような、ありえない日時は、mktime が別の日に直してしまうので、対象にしない
    return taken != static_cast<std::time_t>(-1) && tm.tm_mon == given.tm_mon && tm.tm_mday == given.tm_mday;
}

}  // namespace

int delete_old_snapshots(const std::string& dir, int keep_days, std::time_t now) {
    if (keep_days <= 0) return 0;
    namespace fs = std::filesystem;
    int deleted = 0;
    try {
        if (!fs::is_directory(dir)) return 0;

        // 一覧を作り終えてから消す(調べている途中のフォルダを、変えないため)
        std::vector<fs::path> old_files;
        for (const auto& entry : fs::directory_iterator(dir)) {
            if (entry.is_symlink() || !entry.is_regular_file()) continue;
            std::time_t taken = 0;
            if (!parse_taken_time(entry.path().filename().u8string(), taken)) continue;
            if (std::difftime(now, taken) > keep_days * 24.0 * 60.0 * 60.0) old_files.push_back(entry.path());
        }
        for (const auto& path : old_files) {
            std::error_code ec;
            if (fs::remove(path, ec)) {
                ++deleted;
            } else {
                spdlog::warn("古い画像を消せませんでした: {}", path.filename().u8string());
            }
        }
    } catch (const std::exception& e) {
        spdlog::warn("古い画像の片付けで例外が発生しました: {}", e.what());
    }
    if (deleted > 0) spdlog::info("{}日より古い侵入時の画像を、{}枚消しました", keep_days, deleted);
    return deleted;
}

}  // namespace cg
