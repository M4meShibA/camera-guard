#include <cstdio>
#include <string>
#include <vector>

#include "capture/camera_source.hpp"

static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

static void test_index() {
    CHECK(cg::is_camera_index("0"));
    CHECK(cg::is_camera_index("12"));
    CHECK(!cg::is_camera_index(""));
    CHECK(!cg::is_camera_index("name:0"));
    CHECK(!cg::is_camera_index("0.mp4"));
}

static void test_name() {
    CHECK(cg::camera_name("name:Camo") == "Camo");
    CHECK(cg::camera_name("name:Integrated Camera") == "Integrated Camera");  // 空白が入った名前
    CHECK(cg::camera_name("name:0") == "0");
    CHECK(cg::camera_name("0").empty());
    CHECK(cg::camera_name("videos/name:x.mp4").empty());  // 先頭にあるときだけ
    CHECK(cg::camera_name("rtsp://example/stream").empty());
}

static void test_find() {
    const std::vector<std::string> cameras = {"Integrated IR Camera", "Integrated Camera", "Camo", "Camo"};
    CHECK(cg::find_camera(cameras, "Camo") == 2);               // 同じ名前なら、最初の1台
    CHECK(cg::find_camera(cameras, "Integrated Camera") == 1);  // 似た名前の「IR」を選ばない
    CHECK(cg::find_camera(cameras, "camo") == -1);              // 大文字と小文字は、区別する
    CHECK(cg::find_camera(cameras, "Camera") == -1);            // 一部だけの一致は、選ばない
    CHECK(cg::find_camera({}, "Camo") == -1);
}

int main() {
    test_index();
    test_name();
    test_find();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
