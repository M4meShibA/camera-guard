#include <cstdint>
#include <cstdio>
#include <vector>

#include "detector/detection_gate.hpp"
#include "detector/motion_analyzer.hpp"

// 外部ライブラリなしの簡単なテスト(第11週で GoogleTest に切り替える予定)
static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

constexpr int W = 100;
constexpr int H = 60;

// 一様な明るさの画像(noise を足すと、決まったパターンで少しだけ揺らす)
static std::vector<std::uint8_t> flat(int value, int noise = 0, int seed = 0) {
    std::vector<std::uint8_t> img(W * H, static_cast<std::uint8_t>(value));
    if (noise > 0) {
        for (int i = 0; i < W * H; ++i) {
            const int n = ((i * 31 + seed * 17) % (2 * noise + 1)) - noise;
            img[i] = static_cast<std::uint8_t>(value + n);
        }
    }
    return img;
}

// 画像の一部(x0,y0 から w x h)を、明るさ value で塗る
static void paint(std::vector<std::uint8_t>& img, int x0, int y0, int w, int h, int value) {
    for (int y = y0; y < y0 + h; ++y)
        for (int x = x0; x < x0 + w; ++x) img[y * W + x] = static_cast<std::uint8_t>(value);
}

static void test_static_scene_has_no_motion() {
    cg::MotionAnalyzer a(25, 0.005);
    CHECK(!a.update(flat(100).data(), W, H));  // 最初の1枚は、必ず false
    CHECK(a.last_ratio() == 0.0);
    for (int i = 0; i < 100; ++i) {
        CHECK(!a.update(flat(100, 3, i).data(), W, H));  // ±3の小さなノイズだけ: 動きなし
    }
}

static void test_object_appearing_is_motion() {
    cg::MotionAnalyzer a(25, 0.005);
    a.update(flat(100).data(), W, H);
    auto img = flat(100);
    paint(img, 10, 10, 20, 20, 200);  // 20x20 = 400画素 / 6000 = 6.7% が、大きく変化
    CHECK(a.update(img.data(), W, H));
    CHECK(a.last_ratio() > 0.06 && a.last_ratio() < 0.07);
}

static void test_small_brightness_change_is_ignored() {
    cg::MotionAnalyzer a(25, 0.005);
    a.update(flat(100).data(), W, H);
    CHECK(!a.update(flat(110).data(), W, H));  // 全体が+10明るくなっても、しきい値(25)未満なら、動きではない
}

static void test_large_global_change_is_motion() {
    cg::MotionAnalyzer a(25, 0.005);
    a.update(flat(100).data(), W, H);
    CHECK(a.update(flat(180).data(), W, H));  // 照明をつけたような、大きな変化は、動きとして扱う
    CHECK(a.last_ratio() > 0.99);
}

static void test_below_min_ratio_is_not_motion() {
    cg::MotionAnalyzer a(25, 0.05);  // 5%以上で、動き
    a.update(flat(100).data(), W, H);
    auto img = flat(100);
    paint(img, 0, 0, 10, 10, 220);   // 100画素 / 6000 = 1.7%: 小さすぎる
    CHECK(!a.update(img.data(), W, H));
}

static void test_background_adapts_to_static_object() {
    cg::MotionAnalyzer a(25, 0.005, 0.05);
    a.update(flat(100).data(), W, H);
    auto img = flat(100);
    paint(img, 10, 10, 20, 20, 200);
    CHECK(a.update(img.data(), W, H));       // 置かれた直後は、動き
    bool still_moving = true;
    for (int i = 0; i < 300; ++i) still_moving = a.update(img.data(), W, H);
    CHECK(!still_moving);                    // 置かれたままなら、いつか背景になって、動きではなくなる
}

static void test_size_change_and_reset() {
    cg::MotionAnalyzer a(25, 0.005);
    a.update(flat(100).data(), W, H);
    std::vector<std::uint8_t> other(50 * 30, 100);
    CHECK(!a.update(other.data(), 50, 30));  // 大きさが変わったら、やり直し(動きではない)
    CHECK(!a.update(other.data(), 50, 30));
    a.reset();
    CHECK(!a.update(flat(100).data(), W, H));
    CHECK(!a.update(nullptr, W, H));         // 不正な入力でも、落ちない
    CHECK(!a.update(flat(100).data(), 0, 0));
}

static void test_gate() {
    cg::DetectionGate g(5.0);
    CHECK(g.should_detect(false, false, 0.0));    // 起動直後は、動かす
    CHECK(g.should_detect(false, false, 4.9));
    CHECK(!g.should_detect(false, false, 5.0));   // 5秒、何もなければ、休む
    CHECK(!g.should_detect(false, false, 60.0));
    CHECK(g.should_detect(true, false, 61.0));    // 動きがあれば、すぐ再開
    CHECK(g.should_detect(false, false, 65.9));   // そのあと5秒は、動かし続ける
    CHECK(!g.should_detect(false, false, 66.0));
    CHECK(g.should_detect(false, true, 100.0));   // 人が見えている間は、動きがなくても、動かし続ける
    CHECK(g.should_detect(false, true, 500.0));
    CHECK(g.should_detect(false, false, 504.9));  // 人がいなくなったあとも、5秒は動かす
    CHECK(!g.should_detect(false, false, 505.0));

    cg::DetectionGate zero(0.0);                  // 余韻なし: 動きか人がいるときだけ
    CHECK(!zero.should_detect(false, false, 0.0));
    CHECK(zero.should_detect(true, false, 1.0));
    CHECK(!zero.should_detect(false, false, 1.1));
}

int main() {
    test_static_scene_has_no_motion();
    test_object_appearing_is_motion();
    test_small_brightness_change_is_ignored();
    test_large_global_change_is_motion();
    test_below_min_ratio_is_not_motion();
    test_background_adapts_to_static_object();
    test_size_change_and_reset();
    test_gate();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
