#include "notifier/snapshot.hpp"

#include <filesystem>
#include <vector>

#include <opencv2/imgcodecs.hpp>
#include <spdlog/spdlog.h>

namespace cg {

std::string save_snapshot(const cv::Mat& image, const std::string& dir, std::time_t t) {
    if (image.empty()) return "";
    try {
        std::filesystem::create_directories(dir);
        const std::string path = dir + "/intrusion_" + format_time(t, "%Y%m%d_%H%M%S") + ".jpg";
        const std::vector<int> params = {cv::IMWRITE_JPEG_QUALITY, 85};
        if (!cv::imwrite(path, image, params)) {
            spdlog::warn("画像を保存できませんでした: {}", path);
            return "";
        }
        return path;
    } catch (const std::exception& e) {
        spdlog::warn("画像の保存で例外が発生しました: {}", e.what());
        return "";
    }
}

}  // namespace cg
