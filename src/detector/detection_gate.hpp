#pragma once

namespace cg {

// AIの検出を「動かすか、休ませるか」を決める。
//
//   動きがあった / 人が見えている  → 検出を動かす(最後にそうなった時刻を、更新する)
//   そのあと hold_seconds の間は、動き続ける(人が出ていく・戻ってくる場面を、見逃さないため)
//   hold_seconds たっても、何もなければ → 検出を休ませる(CPUを節約)
//
// 時間は、呼び出し側が now_seconds で渡す(テストしやすくするため)。
class DetectionGate {
public:
    explicit DetectionGate(double hold_seconds) : hold_seconds_(hold_seconds) {}

    // 今、検出を動かすべきなら true。
    // 最初の呼び出しは、起動直後なので、hold_seconds の間は、動かす。
    bool should_detect(bool motion, bool person_seen, double now_seconds) {
        if (!started_ || motion || person_seen) {
            last_active_ = now_seconds;
            started_ = true;
        }
        return now_seconds - last_active_ < hold_seconds_ || motion || person_seen;
    }

private:
    double hold_seconds_;
    bool started_ = false;
    double last_active_ = 0.0;
};

}  // namespace cg
