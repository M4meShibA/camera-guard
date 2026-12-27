#include <chrono>
#include <cstdint>
#include <cstdio>
#include <functional>
#include <string>
#include <thread>
#include <vector>

#include "capture/camera_list.hpp"
#include "capture/reconnecting_capture.hpp"
#include "common/health.hpp"

// 映像取得のテスト。偽のOpenCV(tests/fake_opencv)を使うので、カメラもOpenCVも要らない
static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

namespace cg {
std::vector<std::string> list_cameras() { return {}; }  // 名前での指定は、ここでは試さない
}  // namespace cg

static bool wait_until(const std::function<bool()>& pred, int timeout_ms = 3000) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        if (pred()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return pred();
}

// 開けるのに映像が1枚も届かないカメラを、「つながった」と扱わない。
// 扱ってしまうと、再接続のたびに異常の時間が数え直しになり、いつまでも通知されない
static void test_open_without_frames_is_an_outage() {
    FakeCamera::can_open = true;
    FakeCamera::has_frame = false;
    FakeCamera::open_count = 0;
    cg::ReconnectingCapture capture("0", 30);
    cg::OutageAlert alert(0.3);
    int lost = 0;
    int restored = 0;
    bool ever_connected = false;

    capture.start();
    const auto start = std::chrono::steady_clock::now();
    double t = 0.0;
    while (t < 1.0) {
        t = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        const bool connected = capture.connected();
        ever_connected = ever_connected || connected;
        const auto change = alert.update(
            cg::camera_feed_good(connected, capture.idle_seconds(), capture.dark_seconds()), t);
        if (change == cg::OutageAlert::Change::Lost) ++lost;
        if (change == cg::OutageAlert::Change::Restored) ++restored;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    CHECK(FakeCamera::open_count >= 3);  // 何度も開き直している
    CHECK(!ever_connected);
    CHECK(lost == 1);
    CHECK(restored == 0);

    FakeCamera::has_frame = true;  // 映像が届き始めたら、つながったと扱う
    CHECK(wait_until([&] { return capture.connected(); }));
    capture.stop();
}

static void test_disconnect_and_reconnect() {
    FakeCamera::can_open = true;
    FakeCamera::has_frame = true;
    cg::ReconnectingCapture capture("0", 30);
    capture.start();
    CHECK(wait_until([&] { return capture.connected(); }));
    cv::Mat frame;
    std::uint64_t id = 0;
    CHECK(capture.get_latest(frame, id));  // 「つながった」ときには、もう映像がある
    CHECK(id >= 1);

    FakeCamera::can_open = false;  // カメラが抜けた
    FakeCamera::has_frame = false;
    CHECK(wait_until([&] { return !capture.connected(); }));
    CHECK(wait_until([&] { return !capture.get_latest(frame, id); }));  // 古い映像を残さない

    FakeCamera::can_open = true;
    FakeCamera::has_frame = true;
    CHECK(wait_until([&] { return capture.connected(); }));
    CHECK(capture.reconnect_count() >= 1);
    capture.stop();
    CHECK(!capture.connected());
}

int main() {
    test_open_without_frames_is_an_outage();
    test_disconnect_and_reconnect();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
