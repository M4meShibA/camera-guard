#pragma once

namespace cg {

// 通知の連発を防ぐ。「前回の通知から、一定時間たつまで、次の通知を許可しない」。
// 時間は、呼び出し側が now_seconds で渡す(テストしやすくするため)。
class Cooldown {
public:
    explicit Cooldown(double cooldown_seconds) : cooldown_seconds_(cooldown_seconds) {}

    // 通知してよければ true を返して、「いま通知した」と記録する。
    // 許可されなかったとき(まだ冷却中)は、false を返し、記録は変えない。
    bool try_acquire(double now_seconds) {
        if (has_last_ && now_seconds - last_seconds_ < cooldown_seconds_) return false;
        has_last_ = true;
        last_seconds_ = now_seconds;
        return true;
    }

private:
    double cooldown_seconds_;
    bool has_last_ = false;
    double last_seconds_ = 0.0;
};

}  // namespace cg
