#pragma once
// テスト用の、偽のOpenCV。映像取得(reconnecting_capture.cpp)を、本物のOpenCVとカメラなしで動かすため、
// 使っている部分だけを、同じ名前で用意する。
#include <cstddef>
#include <exception>
#include <vector>

namespace cv {

class Exception : public std::exception {};

struct Size {
    Size(int w, int h) : width(w), height(h) {}
    int width;
    int height;
};

// グレー画像だけを扱う
class Mat {
public:
    Mat() = default;
    Mat(int count, unsigned char value) : pixels_(static_cast<std::size_t>(count), value), data(pixels_.data()) {}
    Mat(const Mat& other) : pixels_(other.pixels_), data(pixels_.data()) {}
    Mat& operator=(const Mat& other) {
        pixels_ = other.pixels_;
        data = pixels_.data();
        return *this;
    }

    bool empty() const { return pixels_.empty(); }
    std::size_t total() const { return pixels_.size(); }
    int channels() const { return 1; }
    void copyTo(Mat& out) const { out = *this; }
    void release() { *this = Mat(); }

private:
    std::vector<unsigned char> pixels_;

public:
    unsigned char* data = nullptr;
};

}  // namespace cv
