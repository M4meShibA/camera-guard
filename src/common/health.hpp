#pragma once
#include <cstdint>

namespace cg {

// 「動いているように見えて、実は監視できていない」状態を見つけるための判断。
// 時間は、呼び出し側が渡す(テストしやすくするため)。

constexpr double kCameraStallSeconds = 10.0;        // 映像の読み取りがこの秒数戻らなければ、切断とみなす
constexpr double kCaptureHangSeconds = 30.0;        // 取得スレッドがこの秒数(+再接続の間隔)進まなければ、固まったとみなす
constexpr double kDetectorHangSeconds = 60.0;       // 1回の検出がこの秒数終わらなければ、固まったとみなす
constexpr std::uint64_t kDetectorMaxFailures = 5;   // 検出がこの回数続けて失敗したら、故障とみなす

// 映像が、いま届いているか。capture_idle_seconds: 取得スレッドが、最後に進んでからの秒数
inline bool camera_ok(bool connected, double capture_idle_seconds) {
    return connected && capture_idle_seconds < kCameraStallSeconds;
}

// 取得スレッドが固まっていないか(カメラが抜けて、再接続を繰り返しているだけなら、固まっていない)
inline bool capture_thread_ok(double capture_idle_seconds, double reconnect_interval_seconds) {
    return capture_idle_seconds < kCaptureHangSeconds + reconnect_interval_seconds;
}

// AIの検出が、機能しているか
inline bool detector_ok(std::uint64_t consecutive_failures, double busy_seconds) {
    return consecutive_failures < kDetectorMaxFailures && busy_seconds < kDetectorHangSeconds;
}

// 異常が delay_seconds 続いたら1回だけ Lost、そのあと直ったら1回だけ Restored を返す。
// 一瞬の途切れでは、通知しない。
class OutageAlert {
public:
    enum class Change { None, Lost, Restored };

    explicit OutageAlert(double delay_seconds) : delay_seconds_(delay_seconds) {}

    Change update(bool ok, double now_seconds) {
        if (ok) {
            failing_ = false;
            if (!alerted_) return Change::None;
            alerted_ = false;
            return Change::Restored;
        }
        if (!failing_) {
            failing_ = true;
            since_ = now_seconds;
        }
        if (alerted_ || now_seconds - since_ < delay_seconds_) return Change::None;
        alerted_ = true;
        return Change::Lost;
    }

private:
    double delay_seconds_;
    bool failing_ = false;
    bool alerted_ = false;
    double since_ = 0.0;
};

}  // namespace cg
