#pragma once
#include <string>
#include <vector>

#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>

#include "detector/detector.hpp"

namespace cg {

// OpenCVのDNN機能で、YOLO11(ONNX形式)を動かして「人」だけを検出する。
class YoloDnnDetector : public IDetector {
public:
    // モデルを読み込めないときは std::runtime_error を投げる
    YoloDnnDetector(const std::string& model_path, float confidence_threshold,
                    float nms_threshold, int input_size);

    std::vector<Detection> detect(const cv::Mat& frame) override;

private:
    cv::dnn::Net net_;
    float confidence_threshold_;
    float nms_threshold_;
    int input_size_;
};

}  // namespace cg
