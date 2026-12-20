#include <cmath>
#include <cstdio>
#include <vector>

#include "tracker/iou_tracker.hpp"
#include "zone/track_zone.hpp"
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

using cg::IouTracker;
using cg::PerTrackIntrusion;
using cg::TrackBox;
using State = cg::IntrusionDetector::State;

static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }

static void test_iou() {
    CHECK(near(cg::iou({0, 0, 10, 10}, {0, 0, 10, 10}), 1.0));   // 同じ枠
    CHECK(near(cg::iou({0, 0, 10, 10}, {20, 20, 5, 5}), 0.0));   // 離れている
    CHECK(near(cg::iou({0, 0, 10, 10}, {10, 0, 10, 10}), 0.0));  // 接しているだけ
    // 半分重なる: 重なり 5x10=50、合わせて 100+100-50=150 → 1/3
    CHECK(near(cg::iou({0, 0, 10, 10}, {5, 0, 10, 10}), 50.0 / 150.0));
    CHECK(near(cg::iou({0, 0, 0, 0}, {0, 0, 0, 0}), 0.0));       // 大きさ0でも、落ちない
}

static void test_id_is_kept_while_moving() {
    IouTracker t(0.2, 1.5);
    auto& tracks = t.update({{100, 100, 50, 100}}, 0.0);
    CHECK(tracks.size() == 1);
    const int id = t.last_assignment()[0];
    CHECK(id == 1);
    // 0.5秒ごとに、10ピクセルずつ動く
    for (int i = 1; i <= 20; ++i) {
        t.update({{100.0 + 10 * i, 100, 50, 100}}, 0.5 * i);
        CHECK(t.last_assignment()[0] == id);
    }
    CHECK(t.tracks().size() == 1);
}

static void test_two_people_keep_separate_ids() {
    IouTracker t(0.2, 1.5);
    t.update({{100, 100, 50, 100}, {400, 100, 50, 100}}, 0.0);
    const int a = t.last_assignment()[0];
    const int b = t.last_assignment()[1];
    CHECK(a != b);
    // 検出の並びが入れ替わって、出てきても、IDは入れ替わらない
    t.update({{405, 100, 50, 100}, {105, 100, 50, 100}}, 0.5);
    CHECK(t.last_assignment()[0] == b);
    CHECK(t.last_assignment()[1] == a);
}

static void test_new_person_gets_new_id_and_existing_continue() {
    IouTracker t(0.2, 1.5);
    t.update({{100, 100, 50, 100}}, 0.0);
    const int a = t.last_assignment()[0];
    t.update({{102, 100, 50, 100}, {500, 100, 50, 100}}, 0.5);
    CHECK(t.last_assignment()[0] == a);
    CHECK(t.last_assignment()[1] != a);
    CHECK(t.tracks().size() == 2);
}

static void test_expiry_and_reappear() {
    IouTracker t(0.2, 1.5);
    t.update({{100, 100, 50, 100}}, 0.0);
    const int a = t.last_assignment()[0];
    t.update({}, 1.0);                           // 1秒、見えない: まだ追跡中
    CHECK(t.tracks().size() == 1);
    t.update({{100, 100, 50, 100}}, 1.4);        // 1.4秒後に、同じ場所に戻った: 同じID
    CHECK(t.last_assignment()[0] == a);
    t.update({}, 2.0);
    t.update({}, 3.5);                           // 1.5秒より長く、見えない: 追跡をやめる
    CHECK(t.tracks().empty());
    t.update({{100, 100, 50, 100}}, 4.0);        // そのあとに現れたら、新しいID
    CHECK(t.last_assignment()[0] != a);
}

static void test_greedy_picks_best_overlap() {
    IouTracker t(0.1, 1.5);
    t.update({{100, 100, 100, 100}}, 0.0);
    const int a = t.last_assignment()[0];
    // 2つの検出が、どちらも、重なる。より重なるほうが、aを受け継ぐ
    t.update({{150, 100, 100, 100}, {110, 100, 100, 100}}, 0.5);
    CHECK(t.last_assignment()[1] == a);
    CHECK(t.last_assignment()[0] != a);
}

static void test_reset_and_empty() {
    IouTracker t(0.2, 1.5);
    t.update({{100, 100, 50, 100}}, 0.0);
    const int a = t.last_assignment()[0];
    t.reset();
    CHECK(t.tracks().empty());
    t.update({{100, 100, 50, 100}}, 1.0);
    CHECK(t.last_assignment()[0] != a);          // 番号は、続きから振る(同じ番号を、使い回さない)
    t.update({}, 2.0);
    CHECK(t.last_assignment().empty());
}

// ---- 人ごとの滞留 ----
static PerTrackIntrusion::Update step(PerTrackIntrusion& p, std::vector<PerTrackIntrusion::Observation> obs,
                                      std::vector<int> alive, double now) {
    return p.update(obs, alive, now);
}

static void test_one_person_stays_and_intrudes_once() {
    PerTrackIntrusion p(2.0, 1.5);
    auto u = step(p, {{1, true}}, {1}, 0.0);
    CHECK(u.state == State::Present);
    CHECK(u.newly_intruding.empty());
    u = step(p, {{1, true}}, {1}, 1.9);
    CHECK(u.state == State::Present);
    u = step(p, {{1, true}}, {1}, 2.0);
    CHECK(u.state == State::Intruding);
    CHECK(u.newly_intruding.size() == 1 && u.newly_intruding[0] == 1);
    u = step(p, {{1, true}}, {1}, 3.0);
    CHECK(u.state == State::Intruding);
    CHECK(u.newly_intruding.empty());           // 同じ人の侵入は、1回だけ
}

// この機能を入れた理由の場面:
// Aさんが1秒、続けてBさんが1秒、エリアを横切る。従来の方式は、これを「2秒いた」として、侵入と誤判定する。
static void test_two_people_passing_is_not_intrusion() {
    PerTrackIntrusion per_person(2.0, 1.5);
    cg::IntrusionDetector old_way(2.0, 1.5);
    bool per_person_intruded = false;
    bool old_intruded = false;

    struct Frame { double t; std::vector<PerTrackIntrusion::Observation> obs; std::vector<int> alive; bool anyone; };
    const std::vector<Frame> frames = {
        {0.0, {{1, true}}, {1}, true},
        {0.5, {{1, true}}, {1}, true},
        {1.0, {{1, true}, {2, true}}, {1, 2}, true},   // Aが出る頃に、Bが入る
        {1.5, {{1, false}, {2, true}}, {1, 2}, true},
        {2.0, {{2, true}}, {2}, true},
        {2.5, {{2, false}}, {2}, false},
    };
    for (const auto& f : frames) {
        if (!step(per_person, f.obs, f.alive, f.t).newly_intruding.empty()) per_person_intruded = true;
        if (old_way.update(f.anyone, f.t).intrusion_started) old_intruded = true;
    }
    CHECK(old_intruded);             // 従来の方式は、誤って、侵入と判定する
    CHECK(!per_person_intruded);     // 人ごとの方式は、判定しない
}

static void test_second_person_intrudes_separately() {
    PerTrackIntrusion p(2.0, 1.5);
    step(p, {{1, true}}, {1}, 0.0);
    auto u = step(p, {{1, true}}, {1}, 2.0);
    CHECK(u.newly_intruding.size() == 1 && u.newly_intruding[0] == 1);
    u = step(p, {{1, true}, {2, true}}, {1, 2}, 5.0);   // 2人目が入る(1人目は、ずっといる)
    CHECK(u.newly_intruding.empty());
    CHECK(u.people_in_zone.size() == 2);
    u = step(p, {{1, true}, {2, true}}, {1, 2}, 7.0);   // 2人目が、2秒いた
    CHECK(u.newly_intruding.size() == 1 && u.newly_intruding[0] == 2);
}

static void test_flicker_and_release() {
    PerTrackIntrusion p(2.0, 1.5);
    step(p, {{1, true}}, {1}, 0.0);
    auto u = step(p, {{1, false}}, {1}, 0.5);           // エリアの外で見えた(0.5秒): まだ、時間を保つ
    CHECK(u.state == State::Present);
    step(p, {{1, true}}, {1}, 1.0);
    u = step(p, {{1, true}}, {1}, 2.0);                 // 最初に入った時刻から数えて2秒
    CHECK(u.newly_intruding.size() == 1);

    PerTrackIntrusion q(2.0, 1.5);
    step(q, {{1, true}}, {1}, 0.0);
    u = step(q, {{1, false}}, {1}, 2.0);                // 1.5秒以上、エリア内で見えない: 出たとみなす
    CHECK(u.state == State::Idle);
    step(q, {{1, true}}, {1}, 3.0);                     // 再び入る: 時間は、3.0から数え直し
    u = step(q, {{1, true}}, {1}, 4.9);
    CHECK(u.state == State::Present);
    u = step(q, {{1, true}}, {1}, 5.0);
    CHECK(u.state == State::Intruding);
}

static void test_unobserved_person_is_released_and_cleaned_up() {
    PerTrackIntrusion p(2.0, 1.5);
    step(p, {{1, true}}, {1}, 0.0);
    auto u = step(p, {}, {1}, 1.0);                     // 今回は、検出に出ていない(1.0秒)
    CHECK(u.state == State::Present);
    u = step(p, {}, {1}, 1.6);                          // 1.5秒たった
    CHECK(u.state == State::Idle);

    PerTrackIntrusion q(2.0, 1.5);
    step(q, {{1, true}}, {1}, 0.0);
    u = step(q, {}, {}, 0.5);                           // トラッカーが、追跡をやめた → 記録も捨てる
    CHECK(u.state == State::Idle);
    CHECK(u.people_in_zone.empty());
}

// 1秒で通り過ぎた人は、侵入にしない。
// 見えなくなったあとの猶予(1.5秒)の間に、2秒に達しても、侵入と判定しないことを確かめる。
static void test_short_pass_is_not_intrusion() {
    PerTrackIntrusion p(2.0, 1.5);
    step(p, {{1, true}}, {1}, 0.0);
    step(p, {{1, true}}, {1}, 1.0);                     // エリア内で見えたのは、ここまで(1秒)
    auto u = step(p, {}, {1}, 2.0);                     // もう見えない。猶予の間に、2秒に達する
    CHECK(u.newly_intruding.empty());
    CHECK(u.state == State::Present);
    u = step(p, {}, {1}, 2.5);                          // 1.5秒見えない: 出たとみなす
    CHECK(u.newly_intruding.empty());
    CHECK(u.state == State::Idle);
}

int main() {
    test_iou();
    test_id_is_kept_while_moving();
    test_two_people_keep_separate_ids();
    test_new_person_gets_new_id_and_existing_continue();
    test_expiry_and_reappear();
    test_greedy_picks_best_overlap();
    test_reset_and_empty();
    test_one_person_stays_and_intrudes_once();
    test_two_people_passing_is_not_intrusion();
    test_second_person_intrudes_separately();
    test_flicker_and_release();
    test_unobserved_person_is_released_and_cleaned_up();
    test_short_pass_is_not_intrusion();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
