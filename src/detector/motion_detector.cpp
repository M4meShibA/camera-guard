#include "detector/motion_detector.hpp"

#include <algorithm>

#include <opencv2/imgproc.hpp>

namespace cg {
namespace {
constexpr int kAnalysisWidth = 160;  // 分析用の画像の幅。小さいほど軽い(細かい動きは、見えなくなる)
}  // namespace

bool MotionDetector::update(const cv::Mat& frame) {
    if (frame.empty()) return false;

    cv::Mat gray;
    if (frame.channels() == 1) {
        gray = frame;
    } else {
        cv::cvtColor(frame, gray, cv::COLOR_BGR2GRAY);
    }

    // 小さくして(平均を取るので、細かいノイズも減る)、少しぼかす
    const int height = std::max(1, frame.rows * kAnalysisWidth / std::max(1, frame.cols));
    cv::Mat small;
    cv::resize(gray, small, cv::Size(kAnalysisWidth, height), 0, 0, cv::INTER_AREA);
    cv::GaussianBlur(small, small, cv::Size(5, 5), 0);

    return analyzer_.update(small.data, small.cols, small.rows);
}

}  // namespace cg
