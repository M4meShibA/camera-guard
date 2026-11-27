#pragma once
#include <cstdint>
#include <vector>

namespace cg {

// 「前の画面と比べて、動きがあるか」を調べる。OpenCVに依存しない中心部分(テストしやすいため)。
// 小さくしたグレー画像(1画素 = 0〜255 の明るさ)を、1枚ずつ渡す。
//
// 前の1枚ではなく、「ゆっくり更新する背景」と比べる。
// ゆっくりした動きも拾えて、照明の少しずつの変化には、背景のほうが追いついてくれる。
class MotionAnalyzer {
public:
    // pixel_threshold   : 明るさが、これ以上変わった画素を「変化した」とみなす(1〜255)
    // min_changed_ratio : 変化した画素が、全体のこの割合以上なら「動きあり」(0.0〜1.0)
    // background_alpha  : 背景を、新しい画面に近づける速さ(0.0〜1.0。小さいほどゆっくり)
    MotionAnalyzer(int pixel_threshold, double min_changed_ratio, double background_alpha = 0.02);

    // 画像を1枚渡す。動きがあれば true。最初の1枚(背景がまだない)は、常に false。
    bool update(const std::uint8_t* gray, int width, int height);

    double last_ratio() const { return last_ratio_; }  // 直近の、変化した画素の割合
    void reset();                                      // 背景を捨てる(映像が切れたあとなど)

private:
    int pixel_threshold_;
    double min_changed_ratio_;
    double alpha_;
    int width_ = 0;
    int height_ = 0;
    std::vector<float> background_;
    double last_ratio_ = 0.0;
};

}  // namespace cg
