#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <string>

#include "storage/snapshot_cleaner.hpp"

static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

namespace fs = std::filesystem;
static const fs::path kDir = "snapshot_cleaner_test_dir";

static void make_file(const std::string& name) { std::ofstream(kDir / name) << "x"; }
static bool exists(const std::string& name) { return fs::exists(kDir / name); }

static std::time_t local_time(int year, int month, int day, int hour) {
    std::tm tm{};
    tm.tm_year = year - 1900;
    tm.tm_mon = month - 1;
    tm.tm_mday = day;
    tm.tm_hour = hour;
    tm.tm_isdst = -1;
    return std::mktime(&tm);
}

int main() {
    fs::remove_all(kDir);
    fs::create_directories(kDir / "sub");
    fs::create_directories(kDir / "intrusion_20260101_000000.jpg");  // 名前は同じ形だが、フォルダ
    make_file("intrusion_20261101_120000.jpg");    // 古い
    make_file("intrusion_20261122_110000.jpg");    // 30日と1時間前
    make_file("intrusion_20261122_130000.jpg");    // 30日に、1時間足りない
    make_file("intrusion_20261222_110000.jpg");    // 新しい
    make_file("intrusion_20270101_000000.jpg");    // 未来(時計のずれ)
    make_file("intrusion_20251399_000000.jpg");    // ありえない日付
    make_file("intrusion_20251101_120000_copy.jpg");
    make_file("holiday_20200101.jpg");             // 利用者が置いた、別のファイル
    make_file("sub/intrusion_20261101_120000.jpg");
    const std::time_t now = local_time(2026, 12, 22, 12);

    CHECK(cg::delete_old_snapshots(kDir.string(), 0, now) == 0);  // 0日は、消さない設定
    CHECK(exists("intrusion_20261101_120000.jpg"));

    CHECK(cg::delete_old_snapshots(kDir.string(), 30, now) == 2);
    CHECK(!exists("intrusion_20261101_120000.jpg"));
    CHECK(!exists("intrusion_20261122_110000.jpg"));
    CHECK(exists("intrusion_20261122_130000.jpg"));
    CHECK(exists("intrusion_20261222_110000.jpg"));
    CHECK(exists("intrusion_20270101_000000.jpg"));
    CHECK(exists("intrusion_20251399_000000.jpg"));
    CHECK(exists("intrusion_20251101_120000_copy.jpg"));
    CHECK(exists("holiday_20200101.jpg"));
    CHECK(exists("sub/intrusion_20261101_120000.jpg"));
    CHECK(exists("intrusion_20260101_000000.jpg"));

    CHECK(cg::delete_old_snapshots(kDir.string(), 30, now) == 0);  // 2回目は、消すものがない
    CHECK(cg::delete_old_snapshots("no_such_dir", 30, now) == 0);  // フォルダがなくても、落ちない

    fs::remove_all(kDir);
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
