#pragma once
#include <cstddef>
#include <cstdint>

namespace cg {

// 「動いているように見えて、実は監視できていない」状態を見つけるための判断。
// 時間は、呼び出し側が渡す(テストしやすくするため)。

constexpr double kCameraStallSeconds = 10.0;        // 映像の読み取りがこの秒数戻らなければ、切断とみなす
constexpr double kCaptureHangSeconds = 30.0;        // 取得スレッドがこの秒数(+再接続の間隔)進まなければ、固まったとみなす
constexpr double kDetectorHangSeconds = 60.0;       // 1回の検出がこの秒数終わらなければ、固まったとみなす
constexpr std::uint64_t kDetectorMaxFailures = 5;   // 検出がこの回数続けて失敗したら、故障とみなす

constexpr double kFrameLateSeconds = 2.0;           // 次の映像がこの秒数来なければ、途切れ始めたとみなす
constexpr double kDarkSeconds = 10.0;               // 真っ黒な映像がこの秒数続いたら、見えていないとみなす
constexpr double kDarkReopenSeconds = 300.0;        // 開き直しても真っ黒なら、次に開き直すまでの秒数

// 映像が、いま監視に使えるか。
// capture_idle_seconds: 取得スレッドが、最後に進んでからの秒数 / dark_seconds: 真っ黒な映像が続いている秒数
inline bool camera_ok(bool connected, double capture_idle_seconds, double dark_seconds) {
    return connected && capture_idle_seconds < kCameraStallSeconds && dark_seconds < kDarkSeconds;
}

// 映像に、まったく問題がないか。通知までの時間(OutageAlert)を、途切れ始め・黒くなり始めから数えるために使う
inline bool camera_feed_good(bool connected, double capture_idle_seconds, double dark_seconds) {
    return connected && capture_idle_seconds < kFrameLateSeconds && dark_seconds <= 0.0;
}

// グレー画像のうち、真っ黒ではない画素の割合(0.0〜1.0)
inline double bright_pixel_ratio(const std::uint8_t* gray, std::size_t count) {
    constexpr std::uint8_t kBrightLevel = 32;
    if (gray == nullptr || count == 0) return 0.0;
    std::size_t bright = 0;
    for (std::size_t i = 0; i < count; ++i) {
        if (gray[i] > kBrightLevel) ++bright;
    }
    return static_cast<double>(bright) / static_cast<double>(count);
}

// 真っ黒な映像(カメラの不調、レンズがふさがれた、部屋が真っ暗など)が、続いているかを調べる。
class DarkMonitor {
public:
    void update(double bright_ratio, double now_seconds) {
        // 黒と判断する基準(2%)より、戻ったと判断する基準(5%)を高くして、境目で行ったり来たりしないようにする
        if (!dark_ && bright_ratio < 0.02) {
            dark_ = true;
            since_ = now_seconds;
            next_reopen_ = now_seconds + kDarkSeconds;
        } else if (dark_ && bright_ratio >= 0.05) {
            dark_ = false;
        }
    }
    void reset() { dark_ = false; }

    double dark_seconds(double now_seconds) const { return dark_ ? now_seconds - since_ : 0.0; }

    // カメラを開き直すべきときに、1回だけ true。直らなければ、間隔をあけて、また true
    bool should_reopen(double now_seconds) {
        if (!dark_ || now_seconds < next_reopen_) return false;
        next_reopen_ = now_seconds + kDarkReopenSeconds;
        return true;
    }

private:
    bool dark_ = false;
    double since_ = 0.0;
    double next_reopen_ = 0.0;
};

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
