#pragma once
#include <atomic>
#include <chrono>
#include <string>
#include <thread>

#include "opencv2/core.hpp"

// テストから操作する、偽のカメラの状態
struct FakeCamera {
    static inline std::atomic<bool> can_open{true};   // 開けるか
    static inline std::atomic<bool> has_frame{true};  // 映像が届くか
    static inline std::atomic<int> open_count{0};
};

namespace cv {

constexpr int CAP_DSHOW = 700;
constexpr int CAP_MSMF = 1400;
constexpr int CAP_PROP_FPS = 5;

class VideoCapture {
public:
    bool open(int, int = 0) { return open_camera(); }
    bool open(const std::string&) { return open_camera(); }
    bool isOpened() const { return opened_; }
    void release() { opened_ = false; }
    double get(int) const { return 30.0; }
    bool read(Mat& out) {
        std::this_thread::sleep_for(std::chrono::milliseconds(20));  // 本物のカメラも、すぐには戻らない
        if (!FakeCamera::has_frame) return false;
        out = Mat(100, 128);
        return true;
    }

private:
    bool open_camera() {
        ++FakeCamera::open_count;
        opened_ = FakeCamera::can_open;
        return opened_;
    }
    bool opened_ = false;
};

}  // namespace cv
