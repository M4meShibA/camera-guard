#pragma once
#include <ctime>
#include <string>

namespace cg {

// dir の中の侵入時の画像のうち、撮影から keep_days 日より古いものを消す。消した枚数を返す。
// keep_days が0以下なら、何も消さない。
//
// 安全のため、このプログラムが付けた名前(intrusion_年月日_時分秒.jpg)のファイルだけを消す。
// 他の名前のファイル、フォルダ、リンク、サブフォルダの中には、触らない。撮影日時は、ファイル名から読む。
// 失敗しても例外は投げない(監視を、片付けの不具合で止めないため)。
int delete_old_snapshots(const std::string& dir, int keep_days, std::time_t now);

}  // namespace cg
