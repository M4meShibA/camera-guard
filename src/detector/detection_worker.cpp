#include "detector/detection_worker.hpp"

#include <chrono>
#include <exception>
#include <utility>

#include <spdlog/spdlog.h>

namespace cg {
namespace {

std::int64_t steady_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

}  // namespace

DetectionWorker::DetectionWorker(std::unique_ptr<IDetector> detector)
    : detector_(std::move(detector)) {}

DetectionWorker::~DetectionWorker() { stop(); }

void DetectionWorker::start() {
    if (worker_.joinable()) return;  // すでに動いている
    {
        std::lock_guard<std::mutex> lock(pending_mutex_);
        stop_ = false;
    }
    worker_ = std::thread(&DetectionWorker::run, this);
}

void DetectionWorker::stop() {
    {
        std::lock_guard<std::mutex> lock(pending_mutex_);
        stop_ = true;
    }
    pending_cv_.notify_all();  // 待機中の検出スレッドを起こす
    if (worker_.joinable()) worker_.join();
}

void DetectionWorker::submit(const cv::Mat& frame, std::uint64_t frame_id) {
    {
        std::lock_guard<std::mutex> lock(pending_mutex_);
        frame.copyTo(pending_);  // 待機中の古いフレームがあれば、ここで上書きされる
        pending_id_ = frame_id;
        has_pending_ = true;
    }
    pending_cv_.notify_one();  // 「新しいフレームが来たよ」と検出スレッドに知らせる
}

DetectionWorker::Result DetectionWorker::get_result() const {
    std::lock_guard<std::mutex> lock(result_mutex_);
    return result_;
}

double DetectionWorker::busy_seconds() const {
    const std::int64_t since = busy_since_ms_.load();
    return since < 0 ? 0.0 : static_cast<double>(steady_ms() - since) / 1000.0;
}

void DetectionWorker::clear_result() {
    std::lock_guard<std::mutex> lock(result_mutex_);
    result_.detections.clear();
}

void DetectionWorker::run() {
    while (true) {
        cv::Mat frame;
        std::uint64_t frame_id = 0;

        // 1. 新しいフレームが来るまで、眠って待つ(CPUを使わない)
        {
            std::unique_lock<std::mutex> lock(pending_mutex_);
            pending_cv_.wait(lock, [this] { return stop_ || has_pending_; });
            if (stop_) break;
            frame = std::move(pending_);
            frame_id = pending_id_;
            has_pending_ = false;
        }

        // 2. 検出する(ここが重い。ロックは持たない=この間も、表示は止まらない)
        std::vector<Detection> detections;
        bool failed = false;
        busy_since_ms_ = steady_ms();
        const auto t0 = std::chrono::steady_clock::now();
        try {
            detections = detector_->detect(frame);
        } catch (const std::exception& e) {
            failed = true;
            spdlog::warn("検出に失敗しました: {}", e.what());
        }
        busy_since_ms_ = -1;
        const double ms =
            std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();

        // 3. 結果を保存する
        {
            std::lock_guard<std::mutex> lock(result_mutex_);
            result_.detections = std::move(detections);
            result_.frame_id = frame_id;
            result_.infer_ms = ms;
            ++result_.processed_count;
            result_.consecutive_failures = failed ? result_.consecutive_failures + 1 : 0;
        }
    }
}

}  // namespace cg
