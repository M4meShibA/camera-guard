#pragma once
#include <string>

namespace cg {

// ログを「画面」と「ファイル(5MB x 3世代で自動ローテーション)」の両方に出す設定をする。
// level: trace/debug/info/warn/error
void init_logger(const std::string& level, const std::string& file_path);

}  // namespace cg
