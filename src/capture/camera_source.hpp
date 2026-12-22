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

// 名前が完全に一致する、最初のカメラの番号。なければ -1
inline int find_camera(const std::vector<std::string>& names, const std::string& name) {
    const auto it = std::find(names.begin(), names.end(), name);
    return it == names.end() ? -1 : static_cast<int>(it - names.begin());
}

}  // namespace cg
