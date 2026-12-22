#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include <opencv2/core.hpp>

#include "detector/detector.hpp"

namespace cg {

// 検出を、映像表示とは別のスレッドで行うクラス。
//
//   main(表示) --submit--> [待機中の最新1枚] --> 検出スレッド --> [最新の結果] <--get_result-- main
//
// 検出が遅れている間に新しいフレームが来たら、待機中の古いフレームは捨てる(最新だけを処理する)。
// そのため、検出が遅くても、表示は止まらない。
class DetectionWorker {
public:
    struct Result {
        std::vector<Detection> detections;  // 最新の検出結果
        std::uint64_t frame_id = 0;         // この結果が、どのフレームのものか
        double infer_ms = 0.0;              // 1回の検出にかかった時間
        std::uint64_t processed_count = 0;  // これまでに検出を終えた回数
        std::uint64_t consecutive_failures = 0;  // 続けて失敗した回数(成功すると0に戻る)
    };

    explicit DetectionWorker(std::unique_ptr<IDetector> detector);
    ~DetectionWorker();

    DetectionWorker(const DetectionWorker&) = delete;
    DetectionWorker& operator=(const DetectionWorker&) = delete;

    void start();
    void stop();

    // 検出してほしいフレームを渡す(コピーして保持する。待機中の古いフレームは上書きされる)
    void submit(const cv::Mat& frame, std::uint64_t frame_id);

    // 最新の検出結果を取得する
    Result get_result() const;

    // いま行っている検出が始まってからの秒数(検出していなければ0)
    double busy_seconds() const;

    // 検出結果を空にする(映像が切れたときに使う)
    void clear_result();

private:
    void run();  // 別スレッドで動く本体

    std::unique_ptr<IDetector> detector_;  // 検出スレッドからしか触らない
    std::thread worker_;
    bool stop_ = false;  // pending_mutex_ で守る

    std::mutex pending_mutex_;  // 待機中のフレームと stop_ を守る
    std::condition_variable pending_cv_;
    cv::Mat pending_;
    std::uint64_t pending_id_ = 0;
    bool has_pending_ = false;

    std::atomic<std::int64_t> busy_since_ms_{-1};  // 検出を始めた時刻(検出していなければ -1)

    mutable std::mutex result_mutex_;  // 検出結果を守る
    Result result_;
};

}  // namespace cg
