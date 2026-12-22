#include <cstdio>
#include <vector>

#include "zone/intrusion_monitor.hpp"

static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

using cg::IntrusionMonitor;
using State = IntrusionMonitor::State;
static const std::vector<IntrusionMonitor::Observation> kPerson = {{{100, 100, 50, 100}, true}};

// 検出が period 秒ごとに終わり、人が leave 秒まで見えている場面。侵入と判定した時刻を返す(なければ -1)
static double simulate(bool tracking, double period, double leave) {
    IntrusionMonitor m(tracking, 0.2, 1.5, 2.0, 1.5);
    for (int i = 0; i * period <= 10.0; ++i) {
        const double t = i * period;
        if (m.update(t <= leave ? kPerson : std::vector<IntrusionMonitor::Observation>{}, t)) return t;
    }
    return -1.0;
}

// 最後に見えたのが2秒より前なら、検出の間隔が長くても、侵入にしない
static void test_short_pass_with_slow_detector() {
    for (const bool tracking : {true, false}) {
        CHECK(simulate(tracking, 0.3, 1.85) < 0.0);
        CHECK(simulate(tracking, 0.7, 1.45) < 0.0);
        CHECK(simulate(tracking, 1.1, 1.2) < 0.0);
    }
}

// 居続ける人は、検出が遅いPC(間隔が max_age や release より長い)でも、見逃さない
static void test_staying_person_is_detected() {
    for (const bool tracking : {true, false}) {
        CHECK(simulate(tracking, 0.5, 10.0) == 2.0);
        CHECK(simulate(tracking, 2.5, 10.0) == 2.5);
    }
}

static void test_ids_and_video_lost() {
    IntrusionMonitor m(true, 0.2, 1.5, 2.0, 1.5);
    m.update(kPerson, 0.0);
    CHECK(m.track_ids().size() == 1);
    CHECK(m.status().state == State::Present);
    m.video_lost(1.0);
    CHECK(m.track_ids().empty());
    CHECK(m.status().state == State::Idle);
    CHECK(!m.update(kPerson, 2.0));  // 映像が戻ったあとは、時間を数え直す
    CHECK(m.update(kPerson, 4.0));
    CHECK(m.newly_intruding().size() == 1);
}

int main() {
    test_short_pass_with_slow_detector();
    test_staying_person_is_detected();
    test_ids_and_video_lost();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
