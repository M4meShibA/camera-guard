#include "capture/reconnecting_capture.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <utility>

#include <opencv2/imgproc.hpp>
#include <spdlog/spdlog.h>

#include "common/health.hpp"

namespace cg {
namespace {

// "0" や "1" のような数字だけの文字列は、カメラ番号として扱う
bool is_camera_index(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](unsigned char c) {
               return std::isdigit(c) != 0;
           });
}

std::int64_t steady_ms() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch()).count();
}

// 映像の、真っ黒ではない画素の割合。小さく間引いてから調べるので、とても軽い
double bright_ratio(const cv::Mat& frame) {
    cv::Mat small;
    cv::resize(frame, small, cv::Size(160, 90), 0, 0, cv::INTER_NEAREST);
    if (small.channels() == 3) cv::cvtColor(small, small, cv::COLOR_BGR2GRAY);
    return bright_pixel_ratio(small.data, small.total());
}

}  // namespace

ReconnectingCapture::ReconnectingCapture(std::string source, int reconnect_interval_ms)
    : source_(std::move(source)), reconnect_interval_ms_(reconnect_interval_ms) {}

ReconnectingCapture::~ReconnectingCapture() { stop(); }

void ReconnectingCapture::start() {
    if (worker_.joinable()) return;  // すでに動いている
    stop_ = false;
    touch();
    worker_ = std::thread(&ReconnectingCapture::run, this);
}

void ReconnectingCapture::stop() {
    {
        std::lock_guard<std::mutex> lock(wait_mutex_);
        stop_ = true;
    }
    wait_cv_.notify_all();  // 待機中のスレッドをすぐ起こす
    if (worker_.joinable()) worker_.join();
}

void ReconnectingCapture::touch() { last_activity_ms_ = steady_ms(); }

double ReconnectingCapture::idle_seconds() const {
    return static_cast<double>(steady_ms() - last_activity_ms_.load()) / 1000.0;
}

bool ReconnectingCapture::get_latest(cv::Mat& out, std::uint64_t& frame_id) const {
    std::lock_guard<std::mutex> lock(frame_mutex_);
    if (latest_.empty()) return false;
    latest_.copyTo(out);
    frame_id = frame_id_;
    return true;
}

bool ReconnectingCapture::wait_or_stop(int ms) {
    std::unique_lock<std::mutex> lock(wait_mutex_);
    return wait_cv_.wait_for(lock, std::chrono::milliseconds(ms), [this] { return stop_.load(); });
}

bool ReconnectingCapture::open(cv::VideoCapture& cap) const {
    if (is_camera_index(source_)) {
        const int index = std::stoi(source_);
#ifdef _WIN32
        return cap.open(index, cv::CAP_DSHOW);  // Windowsのカメラは、DirectShowが起動が速い
#else
        return cap.open(index);
#endif
    }
    return cap.open(source_);  // 動画ファイル、またはRTSPのURL
}

void ReconnectingCapture::run() {
    cv::VideoCapture cap;
    DarkMonitor dark;

    while (!stop_) {
        touch();
        // 1. 開いていなければ、開く(失敗したら少し待って再試行)
        if (!cap.isOpened()) {
            bool opened = false;
            try {
                opened = open(cap);
            } catch (const cv::Exception& e) {
                spdlog::warn("映像入力を開く際に例外が発生しました: {}", e.what());
            }
            if (!opened) {
                spdlog::warn("映像入力を開けません。{}ms後に再試行します", reconnect_interval_ms_);
                if (wait_or_stop(reconnect_interval_ms_)) break;
                continue;
            }
            touch();
            connected_ = true;
            spdlog::info("映像入力に接続しました");
        }

        // 2. 1フレーム読む
        cv::Mat frame;
        bool ok = false;
        try {
            ok = cap.read(frame) && !frame.empty();
        } catch (const cv::Exception& e) {
            spdlog::warn("映像の読み取りで例外が発生しました: {}", e.what());
        }

        // 3. 読めなかったら「切断」とみなして、閉じて再接続へ
        if (!ok) {
            connected_ = false;
            dark.reset();
            dark_seconds_ = 0.0;
            cap.release();
            ++reconnect_count_;
            {
                std::lock_guard<std::mutex> lock(frame_mutex_);
                latest_.release();  // 古い映像を残さない
            }
            spdlog::warn("映像を取得できません(切断)。{}ms後に再接続します(累計{}回)",
                         reconnect_interval_ms_, reconnect_count_.load());
            if (wait_or_stop(reconnect_interval_ms_)) break;
            continue;
        }

        // 4. 真っ黒な映像が続いたら、カメラの不調かもしれないので、開き直す(黒い時間は、数え続ける)
        const double now = static_cast<double>(steady_ms()) / 1000.0;
        dark.update(bright_ratio(frame), now);
        dark_seconds_ = dark.dark_seconds(now);
        if (dark.should_reopen(now)) {
            spdlog::warn("真っ黒な映像が{:.0f}秒続いています。カメラを開き直します", dark.dark_seconds(now));
            connected_ = false;
            cap.release();
            ++reconnect_count_;
            if (wait_or_stop(1000)) break;  // カメラが完全に閉じるまで、少し待つ
            continue;
        }

        // 5. 最新のフレームとして保存する
        {
            std::lock_guard<std::mutex> lock(frame_mutex_);
            latest_ = std::move(frame);
            ++frame_id_;
        }
    }

    connected_ = false;
    cap.release();
}

}  // namespace cg
