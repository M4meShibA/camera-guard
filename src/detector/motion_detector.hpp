#pragma once
#include <opencv2/core.hpp>

#include "detector/motion_analyzer.hpp"

namespace cg {

// カメラの映像(カラー)を、分析用の小さなグレー画像にして、MotionAnalyzer に渡す。
class MotionDetector {
public:
    MotionDetector(int pixel_threshold, double min_changed_ratio)
        : analyzer_(pixel_threshold, min_changed_ratio) {}

    // 映像を1枚渡す。動きがあれば true。
    bool update(const cv::Mat& frame);

    double last_ratio() const { return analyzer_.last_ratio(); }
    void reset() { analyzer_.reset(); }

private:
    MotionAnalyzer analyzer_;
};

}  // namespace cg
