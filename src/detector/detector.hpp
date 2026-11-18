#pragma once
#include <vector>

#include <opencv2/core.hpp>

namespace cg {

// 検出された1つの物体
struct Detection {
    cv::Rect box;      // 元の映像での位置と大きさ(ピクセル)
    float confidence;  // 自信の度合い(0.0〜1.0)
    int class_id;      // 物体の種類(0 = 人)
};

// 検出器の「共通の形」。
// YOLOでも別のモデルでも、この形に合わせれば、main側を変えずに差し替えられる。
class IDetector {
public:
    virtual ~IDetector() = default;
    virtual std::vector<Detection> detect(const cv::Mat& frame) = 0;
};

}  // namespace cg
