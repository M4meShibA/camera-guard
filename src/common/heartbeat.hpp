#pragma once
#include <string>

namespace cg {

// 「生きています」という合図を、一定間隔でファイルに書き込む。
// 見守りスクリプト(scripts/run_guard.ps1)が、このファイルの更新時刻を見て、
// 「プログラムが固まって、動かなくなっていないか」を判断する。
class Heartbeat {
public:
    Heartbeat(std::string path, double interval_seconds);

    // メインのループから、毎回呼ぶ。前回から interval_seconds 以上たっていたら、書き込む。
    void beat_if_due(double now_seconds);

private:
    std::string path_;
    double interval_seconds_;
    bool has_last_ = false;
    double last_seconds_ = 0.0;
    unsigned long count_ = 0;
    bool warned_ = false;  // 書き込みの失敗を、何度もログに出さないため
};

}  // namespace cg
