#include "detector/yolo_dnn_detector.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#include <opencv2/imgproc.hpp>

namespace cg {
namespace {

constexpr int kPersonClassId = 0;  // COCOの「person」
constexpr int kNumClasses = 80;    // YOLO11の標準モデルの種類数

}  // namespace

YoloDnnDetector::YoloDnnDetector(const std::string& model_path, float confidence_threshold,
                                 float nms_threshold, int input_size)
    : confidence_threshold_(confidence_threshold),
      nms_threshold_(nms_threshold),
      input_size_(input_size) {
    try {
        net_ = cv::dnn::readNetFromONNX(model_path);
    } catch (const cv::Exception& e) {
        throw std::runtime_error("モデルを読み込めません: " + model_path + " (" + e.what() + ")");
    }
    if (net_.empty()) {
        throw std::runtime_error("モデルが空です: " + model_path);
    }
    net_.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
    net_.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
}

std::vector<Detection> YoloDnnDetector::detect(const cv::Mat& frame) {
    std::vector<Detection> result;
    if (frame.empty()) return result;

    // 1. 縦横の比率を保ったまま縮小して、正方形の灰色の台紙の中央に置く(letterbox)
    const float scale = std::min(static_cast<float>(input_size_) / static_cast<float>(frame.cols),
                                 static_cast<float>(input_size_) / static_cast<float>(frame.rows));
    const int new_w = std::max(1, static_cast<int>(std::round(frame.cols * scale)));
    const int new_h = std::max(1, static_cast<int>(std::round(frame.rows * scale)));
    const int pad_x = (input_size_ - new_w) / 2;
    const int pad_y = (input_size_ - new_h) / 2;

    cv::Mat resized;
    cv::resize(frame, resized, cv::Size(new_w, new_h));
    cv::Mat canvas(input_size_, input_size_, CV_8UC3, cv::Scalar(114, 114, 114));
    resized.copyTo(canvas(cv::Rect(pad_x, pad_y, new_w, new_h)));

    // 2. モデルに入れる形(0〜1に正規化、BGR→RGB)にして、推論する
    cv::Mat blob = cv::dnn::blobFromImage(canvas, 1.0 / 255.0, cv::Size(input_size_, input_size_),
                                          cv::Scalar(), true, false);
    net_.setInput(blob);
    std::vector<cv::Mat> outputs;
    net_.forward(outputs, net_.getUnconnectedOutLayersNames());
    if (outputs.empty()) return result;

    // 3. 出力は [1, 84, 候補の数] の形。84 = 中心x,y・幅・高さの4つ + 80種類の自信
    const cv::Mat& out = outputs[0];
    if (out.dims != 3 || out.size[1] != 4 + kNumClasses) {
        throw std::runtime_error("モデルの出力形式が想定と違います(YOLO11の標準出力 [1,84,N] が必要です)");
    }
    const int num_boxes = out.size[2];
    const float* data = out.ptr<float>();  // 84行 x num_boxes列 の表(行ごとに並んでいる)

    std::vector<cv::Rect> boxes;
    std::vector<float> scores;
    for (int i = 0; i < num_boxes; ++i) {
        // 「人」の自信は、5行目(4 + クラス番号)
        const float conf = data[(4 + kPersonClassId) * num_boxes + i];
        if (conf < confidence_threshold_) continue;

        const float cx = data[0 * num_boxes + i];
        const float cy = data[1 * num_boxes + i];
        const float w = data[2 * num_boxes + i];
        const float h = data[3 * num_boxes + i];

        // 台紙上の座標 → 元の映像の座標に戻す(余白を引いて、縮小率で割る)
        const float x1 = (cx - w / 2.0f - static_cast<float>(pad_x)) / scale;
        const float y1 = (cy - h / 2.0f - static_cast<float>(pad_y)) / scale;
        const float x2 = (cx + w / 2.0f - static_cast<float>(pad_x)) / scale;
        const float y2 = (cy + h / 2.0f - static_cast<float>(pad_y)) / scale;

        const int left = std::clamp(static_cast<int>(std::round(x1)), 0, frame.cols - 1);
        const int top = std::clamp(static_cast<int>(std::round(y1)), 0, frame.rows - 1);
        const int right = std::clamp(static_cast<int>(std::round(x2)), 0, frame.cols);
        const int bottom = std::clamp(static_cast<int>(std::round(y2)), 0, frame.rows);
        if (right - left <= 0 || bottom - top <= 0) continue;

        boxes.emplace_back(left, top, right - left, bottom - top);
        scores.push_back(conf);
    }

    // 4. 同じ人に重なって出た複数の枠を、1つにまとめる(NMS)
    std::vector<int> keep;
    cv::dnn::NMSBoxes(boxes, scores, confidence_threshold_, nms_threshold_, keep);
    for (const int idx : keep) {
        result.push_back({boxes[idx], scores[idx], kPersonClassId});
    }
    return result;
}

}  // namespace cg
