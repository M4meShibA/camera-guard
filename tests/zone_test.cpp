#include <cstdio>
#include <vector>

#include "zone/zone.hpp"

// 外部ライブラリなしの簡単なテスト(第11週で GoogleTest に切り替える予定)
static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

using cg::IntrusionDetector;
using cg::Point;
using State = cg::IntrusionDetector::State;

static void test_point_in_polygon() {
    const std::vector<Point> square = {{0.2, 0.3}, {0.8, 0.3}, {0.8, 0.9}, {0.2, 0.9}};
    CHECK(cg::point_in_polygon(square, {0.5, 0.5}));    // 真ん中
    CHECK(!cg::point_in_polygon(square, {0.1, 0.5}));   // 左の外
    CHECK(!cg::point_in_polygon(square, {0.9, 0.5}));   // 右の外
    CHECK(!cg::point_in_polygon(square, {0.5, 0.1}));   // 上の外
    CHECK(!cg::point_in_polygon(square, {0.5, 0.95}));  // 下の外

    // L字(凹んだ形)。凹みの部分は、外側
    const std::vector<Point> l_shape = {{0.0, 0.0}, {0.5, 0.0}, {0.5, 0.5}, {1.0, 0.5}, {1.0, 1.0}, {0.0, 1.0}};
    CHECK(cg::point_in_polygon(l_shape, {0.25, 0.25}));
    CHECK(cg::point_in_polygon(l_shape, {0.75, 0.75}));
    CHECK(!cg::point_in_polygon(l_shape, {0.75, 0.25}));  // 凹みの中

    // 頂点が3つ未満は、エリアとして成立しない
    CHECK(!cg::point_in_polygon({{0.0, 0.0}, {1.0, 1.0}}, {0.5, 0.5}));
}

// カメラに近くて、足が画面の下に切れている人(枠の下辺 = 画面の下端)
static void test_foot_at_bottom_edge() {
    const std::vector<Point> to_bottom = {{0.2, 0.3}, {0.8, 0.3}, {0.8, 1.0}, {0.2, 1.0}};
    const std::vector<Point> to_90 = {{0.2, 0.3}, {0.8, 0.3}, {0.8, 0.9}, {0.2, 0.9}};
    const Point cut_off = cg::foot_point(220, 100, 200, 380, 640, 480);
    CHECK(cg::point_in_polygon(to_bottom, cut_off));    // エリアが下端まであれば、内側
    CHECK(!cg::point_in_polygon(to_90, cut_off));       // 90%までなら、外側のまま
    CHECK(!cg::point_in_polygon(to_bottom, cg::foot_point(0, 100, 100, 380, 640, 480)));  // 左の外

    const Point normal = cg::foot_point(300, 100, 40, 140, 640, 480);  // 足が映っている人は、そのままの位置
    CHECK(normal.x == 0.5 && normal.y == 0.5);
}

static void test_dwell_and_release() {
    IntrusionDetector d(2.0, 1.0);  // 2秒いたら侵入 / 1秒見えなければ解除

    CHECK(d.update(false, 0.0).state == State::Idle);

    auto u = d.update(true, 1.0);  // 入った
    CHECK(u.state == State::Present);
    CHECK(!u.intrusion_started);

    u = d.update(true, 2.9);  // 1.9秒: まだ
    CHECK(u.state == State::Present);

    u = d.update(true, 3.0);  // 2.0秒: 侵入
    CHECK(u.state == State::Intruding);
    CHECK(u.intrusion_started);

    u = d.update(true, 3.1);  // 侵入の通知は、1回だけ
    CHECK(u.state == State::Intruding);
    CHECK(!u.intrusion_started);

    u = d.update(false, 3.9);  // 見えなくなって0.8秒: まだ侵入のまま
    CHECK(u.state == State::Intruding);

    u = d.update(false, 4.2);  // 1.1秒: 解除
    CHECK(u.state == State::Idle);
    CHECK(u.dwell_seconds == 0.0);
}

static void test_flicker_is_tolerated() {
    IntrusionDetector d(2.0, 1.0);
    d.update(true, 0.0);
    CHECK(d.update(false, 0.5).state == State::Present);  // 検出が一瞬途切れても、リセットしない
    CHECK(d.update(true, 1.0).state == State::Present);
    auto u = d.update(true, 2.0);                         // 最初に入った時刻から数えて2秒
    CHECK(u.state == State::Intruding);
    CHECK(u.intrusion_started);
}

static void test_leave_and_reenter_restarts_timer() {
    IntrusionDetector d(2.0, 1.0);
    d.update(true, 0.0);
    CHECK(d.update(false, 1.5).state == State::Idle);     // 1秒以上見えない: 解除
    d.update(true, 5.0);                                  // 再び入った
    CHECK(d.update(true, 6.9).state == State::Present);   // 1.9秒: まだ
    CHECK(d.update(true, 7.0).state == State::Intruding);
}

static void test_zero_dwell_is_immediate() {
    IntrusionDetector d(0.0, 1.0);
    auto u = d.update(true, 0.0);
    CHECK(u.state == State::Intruding);
    CHECK(u.intrusion_started);
}

int main() {
    test_point_in_polygon();
    test_foot_at_bottom_edge();
    test_dwell_and_release();
    test_flicker_is_tolerated();
    test_leave_and_reenter_restarts_timer();
    test_zero_dwell_is_immediate();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
