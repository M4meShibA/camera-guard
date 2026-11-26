#include "notifier/notification_worker.hpp"

#include <chrono>
#include <utility>

#include <spdlog/spdlog.h>

namespace cg {

NotificationWorker::NotificationWorker(std::unique_ptr<INotifier> notifier,
                                       std::vector<int> retry_delays_ms, std::size_t max_queue)
    : notifier_(std::move(notifier)),
      retry_delays_ms_(std::move(retry_delays_ms)),
      max_queue_(max_queue == 0 ? 1 : max_queue) {}

NotificationWorker::~NotificationWorker() { stop(); }

void NotificationWorker::start() {
    if (worker_.joinable()) return;
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = false;
    }
    worker_ = std::thread(&NotificationWorker::run, this);
}

void NotificationWorker::stop() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    cv_.notify_all();
    if (worker_.joinable()) worker_.join();
}

void NotificationWorker::enqueue(Notification notification) {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (queue_.size() >= max_queue_) {
            queue_.pop_front();  // 満杯なら、いちばん古い依頼を捨てる
            spdlog::warn("通知の待ち行列が満杯のため、古い通知を1件捨てました");
        }
        queue_.push_back(std::move(notification));
    }
    cv_.notify_one();
}

bool NotificationWorker::wait_or_stop(int ms) {
    std::unique_lock<std::mutex> lock(mutex_);
    return cv_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return stop_; });
}

void NotificationWorker::run() {
    while (true) {
        Notification n;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            cv_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (stop_) break;  // 残っている通知は、捨てる(終了を優先する)
            n = std::move(queue_.front());
            queue_.pop_front();
        }

        // 送る。失敗したら、間隔をあけて、再送する
        const std::size_t max_attempts = 1 + retry_delays_ms_.size();
        bool sent = false;
        for (std::size_t attempt = 0; attempt < max_attempts; ++attempt) {
            std::string error;
            if (notifier_->send(n, error)) {
                sent = true;
                break;
            }
            spdlog::warn("通知の送信に失敗しました({}/{}回目): {}", attempt + 1, max_attempts, error);
            if (attempt + 1 < max_attempts) {
                if (wait_or_stop(retry_delays_ms_[attempt])) return;  // 待っている間に、終了された
            }
        }

        if (sent) {
            ++sent_count_;
            spdlog::info("通知を送信しました");
        } else {
            ++failed_count_;
            spdlog::error("通知を送れませんでした(再送の上限に達しました)");
        }
    }
}

}  // namespace cg
