#pragma once
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include "notifier/notifier.hpp"

namespace cg {

// 通知の送信を、別スレッドで行う。
// ネットワークは遅い・失敗することがあるので、映像の処理を止めないように分けている。
// 失敗したら、retry_delays_ms の間隔で、再送する(最大 1 + retry_delays_ms.size() 回)。
class NotificationWorker {
public:
    NotificationWorker(std::unique_ptr<INotifier> notifier,
                       std::vector<int> retry_delays_ms = {2000, 5000},
                       std::size_t max_queue = 10);
    ~NotificationWorker();

    NotificationWorker(const NotificationWorker&) = delete;
    NotificationWorker& operator=(const NotificationWorker&) = delete;

    void start();
    void stop();

    // 送信を依頼する(すぐ戻る)。待ち行列が満杯なら、いちばん古い依頼を捨てる。
    void enqueue(Notification notification);

    std::uint64_t sent_count() const { return sent_count_.load(); }
    std::uint64_t failed_count() const { return failed_count_.load(); }

private:
    void run();
    bool wait_or_stop(int ms);  // ms待つ。待っている間に stop されたら true

    std::unique_ptr<INotifier> notifier_;  // 送信スレッドからしか触らない
    std::vector<int> retry_delays_ms_;
    std::size_t max_queue_;

    std::thread worker_;
    std::mutex mutex_;  // queue_ と stop_ を守る
    std::condition_variable cv_;
    std::deque<Notification> queue_;
    bool stop_ = false;

    std::atomic<std::uint64_t> sent_count_{0};
    std::atomic<std::uint64_t> failed_count_{0};
};

}  // namespace cg
