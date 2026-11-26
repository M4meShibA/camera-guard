#pragma once
#include <ctime>
#include <string>

#include <opencv2/core.hpp>

#include "common/time_util.hpp"  // format_time

namespace cg {

// 画像を、dir フォルダに「intrusion_年月日_時分秒.jpg」の名前で保存する。
// 保存できたらそのパスを、失敗したら空の文字を返す。
std::string save_snapshot(const cv::Mat& image, const std::string& dir, std::time_t t);

}  // namespace cg
