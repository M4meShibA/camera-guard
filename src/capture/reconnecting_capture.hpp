#pragma once
#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#include <opencv2/core.hpp>
#include <opencv2/videoio.hpp>

namespace cg {

// 映像を別スレッドで取り込み続け、切れたら自動で再接続するクラス。
// source: "0"(カメラ番号), "name:Camo"(カメラの名前), 動画ファイルのパス(RTSPのURLは、未対応)
// 動画ファイルは、元の速さで読み、最後まで行ったら、先頭から繰り返す(カメラの切断とは、区別する)
class ReconnectingCapture {
public:
    ReconnectingCapture(std::string source, int reconnect_interval_ms);
    ~ReconnectingCapture();

    // コピー禁止(スレッドを持つクラスなので)
    ReconnectingCapture(const ReconnectingCapture&) = delete;
    ReconnectingCapture& operator=(const ReconnectingCapture&) = delete;

    void start();
    void stop();

    // 最新のフレームを out にコピーする。映像がまだない・切断中なら false。
    bool get_latest(cv::Mat& out, std::uint64_t& frame_id) const;

    // 開いたあと、映像が1枚でも届いていれば true
    bool connected() const { return connected_.load(); }
    // 取得スレッドが、最後に進んでからの秒数。カメラの読み取りが戻ってこないと、増え続ける
    double idle_seconds() const;
    // 真っ黒な映像が続いている秒数(黒くなければ0)
    double dark_seconds() const { return dark_seconds_.load(); }
    std::uint64_t reconnect_count() const { return reconnect_count_.load(); }

private:
    void run();                          // 別スレッドで動く本体
    void touch();                        // 「進んだ」時刻を記録する
    bool open(cv::VideoCapture& cap) const;
    bool wait_or_stop(int ms);           // ms待つ。待っている間に stop されたら true

    std::string source_;
    int reconnect_interval_ms_;

    std::thread worker_;
    std::atomic<bool> stop_{false};
    std::atomic<bool> connected_{false};
    std::atomic<std::uint64_t> reconnect_count_{0};
    std::atomic<std::int64_t> last_activity_ms_{0};
    std::atomic<double> dark_seconds_{0.0};

    mutable std::mutex frame_mutex_;  // latest_ と frame_id_ を守る
    cv::Mat latest_;
    std::uint64_t frame_id_ = 0;

    std::mutex wait_mutex_;
    std::condition_variable wait_cv_;
};

}  // namespace cg
