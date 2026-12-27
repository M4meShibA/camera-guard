#include "capture/reconnecting_capture.hpp"

#include <chrono>
#include <utility>
#include <vector>

#include <opencv2/imgproc.hpp>
#include <spdlog/spdlog.h>

#include "capture/camera_list.hpp"
#include "capture/camera_source.hpp"
#include "common/health.hpp"

namespace cg {
namespace {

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

// 動画を先頭に戻す前の、映像のない時間。前の周の人と、次の周の人を、続けて数えないため
constexpr int kVideoRestartMs = 2000;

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
    const std::string name = camera_name(source_);
    if (!name.empty()) {
        // 番号は、カメラをつなぎ直すと変わることがあるので、開くたびに名前から探す。
        // スマホをカメラにするアプリ(Camo)は、DirectShowだと真っ黒になったので、Media Foundationで開く
        const std::vector<std::string> cameras = list_cameras();
        const int index = find_camera(cameras, name);
        if (index >= 0) return cap.open(index, cv::CAP_MSMF);
        std::string found;
        for (const std::string& camera : cameras) found += (found.empty() ? "" : ", ") + camera;
        spdlog::warn("カメラ「{}」が見つかりません。見つかったカメラ: {}", name, found.empty() ? "なし" : found);
        return false;
    }
    return cap.open(source_);  // 動画ファイル
}

void ReconnectingCapture::run() {
    cv::VideoCapture cap;
    DarkMonitor dark;
    const bool is_video = is_video_file(source_);
    FramePacer pacer(0.0);
    bool has_read = false;  // 開いてから、1枚でも読めたか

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
            has_read = false;
            if (is_video) pacer = FramePacer(cap.get(cv::CAP_PROP_FPS));
        }

        // 2. 1フレーム読む
        cv::Mat frame;
        bool ok = false;
        try {
            ok = cap.read(frame) && !frame.empty();
        } catch (const cv::Exception& e) {
            spdlog::warn("映像の読み取りで例外が発生しました: {}", e.what());
        }

        // 3. 動画ファイルを途中まで読めていたなら、最後まで再生したとみなして、先頭から繰り返す(切断ではない)
        if (!ok && is_video && has_read) {
            dark.reset();
            dark_seconds_ = 0.0;
            cap.release();
            {
                std::lock_guard<std::mutex> lock(frame_mutex_);
                latest_.release();
            }
            spdlog::info("動画を最後まで再生しました。先頭から繰り返します");
            if (wait_or_stop(kVideoRestartMs)) break;
            continue;
        }

        // 読めなかったら「切断」とみなして、閉じて再接続へ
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

        has_read = true;

        // 4. 真っ黒な映像が続いたら、カメラの不調かもしれないので、開き直す(黒い時間は、数え続ける)
        //    動画ファイルは、開き直すと先頭に戻ってしまうので、そのまま続ける
        const double now = static_cast<double>(steady_ms()) / 1000.0;
        dark.update(bright_ratio(frame), now);
        dark_seconds_ = dark.dark_seconds(now);
        if (!is_video && dark.should_reopen(now)) {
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
        // 開けただけでは「つながった」としない。開けるのに映像が来ないカメラで、
        // 再接続のたびに異常の時間が数え直しになり、通知されなくなるため
        if (!connected_.exchange(true)) spdlog::info("映像入力に接続しました");

        // 6. 動画ファイルは、元の速さになるように待つ(カメラは、次の映像が来るまで read が待つ)
        if (is_video) {
            const int wait = static_cast<int>(pacer.wait_ms(static_cast<double>(steady_ms())));
            if (wait > 0 && wait_or_stop(wait)) break;
        }
    }

    connected_ = false;
    cap.release();
}

}  // namespace cg
