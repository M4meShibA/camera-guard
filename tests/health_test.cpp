#include <cstdint>
#include <cstdio>
#include <vector>

#include "common/health.hpp"

static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

using Change = cg::OutageAlert::Change;

static void test_conditions() {
    CHECK(cg::camera_ok(true, 0.1, 0.0));
    CHECK(!cg::camera_ok(false, 0.1, 0.0));        // 切断中
    CHECK(cg::camera_ok(true, 0.1, 9.9));
    CHECK(!cg::camera_ok(true, 0.1, 10.0));   // 真っ黒な映像が続いている
    CHECK(cg::camera_feed_good(true, 0.1, 0.0));
    CHECK(!cg::camera_feed_good(true, 0.1, 0.1));
    CHECK(!cg::camera_feed_good(true, 2.0, 0.0));
    CHECK(!cg::camera_ok(true, 10.0, 0.0));        // つながっているが、読み取りが戻らない

    CHECK(cg::capture_thread_ok(5.0, 3.0));
    CHECK(!cg::capture_thread_ok(33.0, 3.0));
    CHECK(cg::capture_thread_ok(60.0, 60.0));  // 再接続の間隔が長い設定なら、待っているだけ

    CHECK(cg::detector_ok(4, 1.0));
    CHECK(!cg::detector_ok(5, 0.0));          // 続けて失敗
    CHECK(!cg::detector_ok(0, 60.0));         // 1回の検出が終わらない
}

static void test_bright_pixel_ratio() {
    std::vector<std::uint8_t> image(160 * 90, 0);
    CHECK(cg::bright_pixel_ratio(image.data(), image.size()) == 0.0);
    for (int i = 0; i < 160; ++i) image[i] = 255;   // 上端の1行だけノイズ(実際に起きた不調の映像)
    CHECK(cg::bright_pixel_ratio(image.data(), image.size()) < 0.02);
    std::vector<std::uint8_t> room(160 * 90, 60);   // 薄暗いが、見えている部屋
    CHECK(cg::bright_pixel_ratio(room.data(), room.size()) == 1.0);
    CHECK(cg::bright_pixel_ratio(nullptr, 0) == 0.0);
}

static void test_dark_monitor() {
    cg::DarkMonitor d;
    d.update(0.5, 0.0);
    CHECK(d.dark_seconds(1.0) == 0.0);
    d.update(0.01, 2.0);                             // 黒くなった
    d.update(0.03, 5.0);                             // 境目の明るさでは、まだ戻ったとみなさない
    CHECK(d.dark_seconds(5.0) == 3.0);
    CHECK(!d.should_reopen(11.9));
    CHECK(d.should_reopen(12.0));                    // 10秒続いたら、開き直す
    CHECK(!d.should_reopen(13.0));                   // 続けて何度も開き直さない
    CHECK(d.should_reopen(312.0));                   // 直らなければ、5分後にもう一度
    d.update(0.5, 313.0);                            // 映像が戻った
    CHECK(d.dark_seconds(313.0) == 0.0);
    CHECK(!d.should_reopen(1000.0));
}

static void test_outage_alert() {
    cg::OutageAlert a(10.0);
    CHECK(a.update(false, 0.0) == Change::None);
    CHECK(a.update(true, 5.0) == Change::None);       // 一瞬の途切れは、通知しない
    CHECK(a.update(false, 6.0) == Change::None);
    CHECK(a.update(false, 15.9) == Change::None);     // 時間は、切れるたびに数え直す
    CHECK(a.update(false, 16.0) == Change::Lost);
    CHECK(a.update(false, 100.0) == Change::None);    // 通知は1回だけ
    CHECK(a.update(true, 101.0) == Change::Restored);
    CHECK(a.update(true, 102.0) == Change::None);

    cg::OutageAlert now(0.0);                         // 0秒なら、すぐ通知する
    CHECK(now.update(false, 0.0) == Change::Lost);
}

int main() {
    test_conditions();
    test_bright_pixel_ratio();
    test_dark_monitor();
    test_outage_alert();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
