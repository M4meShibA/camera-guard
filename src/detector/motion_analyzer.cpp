#include "detector/motion_analyzer.hpp"

#include <cstddef>
#include <cstdlib>

namespace cg {

MotionAnalyzer::MotionAnalyzer(int pixel_threshold, double min_changed_ratio, double background_alpha)
    : pixel_threshold_(pixel_threshold), min_changed_ratio_(min_changed_ratio), alpha_(background_alpha) {}

void MotionAnalyzer::reset() {
    background_.clear();
    width_ = 0;
    height_ = 0;
    last_ratio_ = 0.0;
}

bool MotionAnalyzer::update(const std::uint8_t* gray, int width, int height) {
    if (gray == nullptr || width <= 0 || height <= 0) return false;
    const std::size_t total = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);

    // 最初の1枚、または画像の大きさが変わったときは、それを背景にして、やり直す
    if (background_.size() != total || width != width_ || height != height_) {
        width_ = width;
        height_ = height;
        background_.assign(gray, gray + total);
        last_ratio_ = 0.0;
        return false;
    }

    std::size_t changed = 0;
    for (std::size_t i = 0; i < total; ++i) {
        const float value = static_cast<float>(gray[i]);
        const float diff = value > background_[i] ? value - background_[i] : background_[i] - value;
        if (diff >= static_cast<float>(pixel_threshold_)) ++changed;
        // 背景を、新しい画面に、少しだけ近づける
        background_[i] += static_cast<float>(alpha_) * (value - background_[i]);
    }
    last_ratio_ = static_cast<double>(changed) / static_cast<double>(total);
    return last_ratio_ >= min_changed_ratio_;
}

}  // namespace cg
