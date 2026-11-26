#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "common/heartbeat.hpp"

// 外部ライブラリなしの簡単なテスト(第11週で GoogleTest に切り替える予定)
static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

static std::string read_file(const std::string& path) {
    std::ifstream in(path);
    std::string text;
    std::getline(in, text);
    return text;
}

int main() {
    const std::string dir = "heartbeat_test_dir";
    const std::string path = dir + "/sub/hb.txt";  // フォルダがなくても、作られること
    std::filesystem::remove_all(dir);

    cg::Heartbeat hb(path, 5.0);

    hb.beat_if_due(100.0);                 // 最初は、すぐ書く
    CHECK(std::filesystem::exists(path));
    CHECK(read_file(path) == "1");

    hb.beat_if_due(102.0);                 // 5秒たっていない: 書かない
    CHECK(read_file(path) == "1");

    hb.beat_if_due(104.9);
    CHECK(read_file(path) == "1");

    hb.beat_if_due(105.0);                 // 5秒たった: 書く
    CHECK(read_file(path) == "2");

    hb.beat_if_due(110.0);
    CHECK(read_file(path) == "3");

    // 書けない場所(親がファイル)でも、例外を外に出さず、止まらない
    cg::Heartbeat bad(path + "/x/hb.txt", 5.0);
    bad.beat_if_due(0.0);
    bad.beat_if_due(10.0);

    std::filesystem::remove_all(dir);
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
