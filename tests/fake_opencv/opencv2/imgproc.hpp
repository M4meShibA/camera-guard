#pragma once
#include "opencv2/core.hpp"

namespace cv {

constexpr int INTER_NEAREST = 0;
constexpr int COLOR_BGR2GRAY = 6;
inline void resize(const Mat& in, Mat& out, Size, double, double, int) { out = in; }
inline void cvtColor(const Mat& in, Mat& out, int) { out = in; }

}  // namespace cv
