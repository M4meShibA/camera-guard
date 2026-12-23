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

static void test_video_file() {
    CHECK(cg::is_video_file("videos/test.mp4"));
    CHECK(cg::is_video_file("C:\\videos\\0.mp4"));
    CHECK(!cg::is_video_file(""));
    CHECK(!cg::is_video_file("0"));
    CHECK(!cg::is_video_file("name:Camo"));
    CHECK(!cg::is_video_file("rtsp://example/stream"));
}

static bool near(double a, double b) { return a - b < 0.001 && b - a < 0.001; }

static void test_pacer() {
    cg::FramePacer p(25.0);  // 1枚40ms
    CHECK(near(p.wait_ms(1000.0), 40.0));
    CHECK(near(p.wait_ms(1040.0), 40.0));
    CHECK(near(p.wait_ms(1090.0), 30.0));  // 10ms遅れたら、次で取り戻す
    CHECK(near(p.wait_ms(5000.0), 0.0));   // 大きく遅れたら、待たずに読む
    CHECK(near(p.wait_ms(5001.0), 39.0));  // そのあとは、元の速さに戻る(早送りしない)

    // 処理に5msかかっても、100枚(25fps)で、ちょうど4秒になる
    cg::FramePacer q(25.0);
    double now = 0.0;
    for (int i = 0; i < 100; ++i) {
        now += q.wait_ms(now);
        if (i < 99) now += 5.0;
    }
    CHECK(near(now, 4000.0));

    // 速さが分からない動画は、30fpsとみなす
    cg::FramePacer unknown(0.0);
    CHECK(near(unknown.wait_ms(0.0), 1000.0 / 30.0));
}

int main() {
    test_index();
    test_name();
    test_find();
    test_video_file();
    test_pacer();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
