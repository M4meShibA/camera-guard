#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "notifier/cooldown.hpp"
#include "notifier/intrusion_notice.hpp"
#include "notifier/notification_worker.hpp"

// 外部ライブラリなしの簡単なテスト(第11週で GoogleTest に切り替える予定)
static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

// 条件が満たされるまで、最大 timeout_ms 待つ
static bool wait_until(const std::function<bool()>& pred, int timeout_ms = 3000) {
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(timeout_ms);
    while (std::chrono::steady_clock::now() < deadline) {
        if (pred()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
    return pred();
}

// 「最初の fail_times 回は失敗して、そのあとは成功する」偽の送信先
class FakeNotifier : public cg::INotifier {
public:
    FakeNotifier(int fail_times, std::atomic<int>& attempts) : fail_times_(fail_times), attempts_(attempts) {}
    bool send(const cg::Notification&, std::string& error) override {
        const int n = ++attempts_;
        if (n <= fail_times_) {
            error = "fake error";
            return false;
        }
        return true;
    }

private:
    int fail_times_;
    std::atomic<int>& attempts_;
};

static void test_cooldown() {
    cg::Cooldown c(60.0);
    CHECK(c.try_acquire(0.0));      // 最初は通知してよい
    CHECK(!c.try_acquire(30.0));    // 冷却中
    CHECK(!c.try_acquire(59.9));
    CHECK(c.try_acquire(60.0));     // 60秒たったので、よい
    CHECK(!c.try_acquire(100.0));   // 前回(60秒)から40秒: まだ冷却中

    cg::Cooldown none(0.0);         // 0秒なら、常に許可
    CHECK(none.try_acquire(0.0));
    CHECK(none.try_acquire(0.0));
}

static void test_worker_sends() {
    std::atomic<int> attempts{0};
    cg::NotificationWorker w(std::make_unique<FakeNotifier>(0, attempts), {10, 10});
    w.start();
    w.enqueue({"a", ""});
    w.enqueue({"b", ""});
    w.enqueue({"c", ""});
    CHECK(wait_until([&] { return w.sent_count() == 3; }));
    CHECK(attempts == 3);
    CHECK(w.failed_count() == 0);
    w.stop();
}

static void test_worker_retries_then_succeeds() {
    std::atomic<int> attempts{0};
    cg::NotificationWorker w(std::make_unique<FakeNotifier>(2, attempts), {10, 10});  // 2回失敗 → 3回目に成功
    w.start();
    w.enqueue({"x", ""});
    CHECK(wait_until([&] { return w.sent_count() == 1; }));
    CHECK(attempts == 3);
    CHECK(w.failed_count() == 0);
    w.stop();
}

static void test_worker_gives_up() {
    std::atomic<int> attempts{0};
    cg::NotificationWorker w(std::make_unique<FakeNotifier>(100, attempts), {10, 10});  // ずっと失敗
    w.start();
    w.enqueue({"x", ""});
    CHECK(wait_until([&] { return w.failed_count() == 1; }));
    CHECK(attempts == 3);  // 1回目 + 再送2回で、あきらめる
    CHECK(w.sent_count() == 0);
    w.stop();
}

static void test_stop_does_not_hang() {
    std::atomic<int> attempts{0};
    // 再送の待ち時間が長くても、stop() ですぐ止まること
    cg::NotificationWorker w(std::make_unique<FakeNotifier>(100, attempts), {60000, 60000});
    w.start();
    w.enqueue({"x", ""});
    CHECK(wait_until([&] { return attempts >= 1; }));
    const auto t0 = std::chrono::steady_clock::now();
    w.stop();
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - t0).count();
    CHECK(ms < 1000);
    w.stop();  // 2回呼んでも安全
}

// 届いた通知を、すべて覚えておく、偽の送信先
class RecordingNotifier : public cg::INotifier {
public:
    RecordingNotifier(std::vector<cg::Notification>& sent, std::mutex& mutex) : sent_(sent), mutex_(mutex) {}
    bool send(const cg::Notification& n, std::string&) override {
        std::lock_guard<std::mutex> lock(mutex_);
        sent_.push_back(n);
        return true;
    }

private:
    std::vector<cg::Notification>& sent_;
    std::mutex& mutex_;
};

// 画像を保存できなくても(ディスクがいっぱいなど)、侵入は、文字だけで通知する
static void test_intrusion_is_notified_without_image() {
    std::vector<cg::Notification> sent;
    std::mutex mutex;
    cg::NotificationWorker w(std::make_unique<RecordingNotifier>(sent, mutex), {10, 10});
    cg::Cooldown cooldown(60.0);
    w.start();
    CHECK(cg::notify_intrusion(&w, cooldown, 0.0, "2026-01-01 00:00:00", 1, ""));
    CHECK(!cg::notify_intrusion(&w, cooldown, 30.0, "2026-01-01 00:00:30", 1, "a.jpg"));  // 連発防止
    CHECK(cg::notify_intrusion(&w, cooldown, 60.0, "2026-01-01 00:01:00", 2, "b.jpg"));
    CHECK(wait_until([&] { return w.sent_count() == 2; }));
    w.stop();

    CHECK(sent.size() == 2);
    if (sent.size() == 2) {
        CHECK(sent[0].image_path.empty());
        CHECK(sent[0].message.find("画像は保存できませんでした") != std::string::npos);
        CHECK(sent[1].image_path == "b.jpg");
        CHECK(sent[1].message.find("画像は保存できませんでした") == std::string::npos);
    }

    cg::Cooldown unused(60.0);
    CHECK(!cg::notify_intrusion(nullptr, unused, 0.0, "", 1, ""));  // 通知が無効
    CHECK(unused.try_acquire(0.0));                                 // 連発防止の時間も、使わない
}

int main() {
    test_cooldown();
    test_worker_sends();
    test_worker_retries_then_succeeds();
    test_worker_gives_up();
    test_stop_does_not_hang();
    test_intrusion_is_notified_without_image();
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
