#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace cg {

// 設定の camera.source の読み分け。OpenCVを使わないので、テストしやすい。

// "0" や "1" のような数字だけの文字列は、カメラ番号として扱う
inline bool is_camera_index(const std::string& s) {
    return !s.empty() && std::all_of(s.begin(), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// "name:Camo" なら "Camo"。名前の指定でなければ、空
inline std::string camera_name(const std::string& source) {
    const std::string prefix = "name:";
    return source.compare(0, prefix.size(), prefix) == 0 ? source.substr(prefix.size()) : std::string();
}

// カメラ番号・名前・URLのどれでもなければ、動画ファイルのパスとして扱う
inline bool is_video_file(const std::string& source) {
    return !source.empty() && !is_camera_index(source) && source.compare(0, 5, "name:") != 0 &&
           source.find("://") == std::string::npos;
}

// 動画ファイルを、元の速さで読むための待ち時間を決める。
// カメラと違い、動画ファイルは待たずに次々と読めてしまい、滞留時間(実時間)と合わなくなるため。
class FramePacer {
public:
    explicit FramePacer(double fps) : interval_ms_(1000.0 / (fps >= 1.0 && fps <= 240.0 ? fps : 30.0)) {}

    // 1枚読むたびに呼ぶ。次の1枚を読むまでに待つミリ秒を返す
    double wait_ms(double now_ms) {
        next_ms_ = started_ ? next_ms_ + interval_ms_ : now_ms + interval_ms_;
        started_ = true;
        if (next_ms_ < now_ms) next_ms_ = now_ms;  // 大きく遅れたら、取り戻そうと早送りせず、そこから続ける
        return next_ms_ - now_ms;
    }

private:
    double interval_ms_;  // 動画の速さが分からないときは、30fpsとみなす
    double next_ms_ = 0.0;
    bool started_ = false;
};

// 名前が完全に一致する、最初のカメラの番号。なければ -1
inline int find_camera(const std::vector<std::string>& names, const std::string& name) {
    const auto it = std::find(names.begin(), names.end(), name);
    return it == names.end() ? -1 : static_cast<int>(it - names.begin());
}

}  // namespace cg
