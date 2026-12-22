#include <cstdio>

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
    CHECK(cg::camera_ok(true, 0.1));
    CHECK(!cg::camera_ok(false, 0.1));        // 切断中
    CHECK(!cg::camera_ok(true, 10.0));        // つながっているが、読み取りが戻らない

    CHECK(cg::capture_thread_ok(5.0, 3.0));
    CHECK(!cg::capture_thread_ok(33.0, 3.0));
    CHECK(cg::capture_thread_ok(60.0, 60.0));  // 再接続の間隔が長い設定なら、待っているだけ

    CHECK(cg::detector_ok(4, 1.0));
    CHECK(!cg::detector_ok(5, 0.0));          // 続けて失敗
    CHECK(!cg::detector_ok(0, 60.0));         // 1回の検出が終わらない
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
    test_outage_alert();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
