#pragma once
#include <string>
#include <vector>

namespace cg {

// つながっているカメラの名前(UTF-8)。並びは、OpenCVの Media Foundation(cv::CAP_MSMF)の番号と同じ。
// Windows以外では、空
std::vector<std::string> list_cameras();

}  // namespace cg
