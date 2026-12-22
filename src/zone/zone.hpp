#pragma once
#include <vector>

#include "common/config.hpp"  // cg::Point

namespace cg {

// 点が、多角形の内側にあるか(レイキャスティング法)。
// 点から右へ線を伸ばして、多角形の辺と交わる回数が「奇数なら内側、偶数なら外側」。
// 座標は、画面の幅・高さを1.0としたとき(0.0〜1.0)の値を使う。
bool point_in_polygon(const std::vector<Point>& polygon, const Point& p);

// 人の枠(ピクセル)から、足元(下辺の中央)の位置を、画面の幅・高さを1.0とした座標で返す。
// 足が画面の下に切れている人は、下辺がちょうど1.0になる。そのままだと、エリアを下端まで広げても
// 「線の上 = 外側」と判定されるので、ほんの少しだけ画面の内側に寄せる。
Point foot_point(double box_x, double box_y, double box_w, double box_h, double frame_w, double frame_h);

// 「エリア内に人が、一定時間いたら、侵入」を判定する状態機械。
//
//   Idle(誰もいない) --人が入った--> Present(いる。時間を数える)
//   Present --dwell秒たった--> Intruding(侵入。このとき1回だけ intrusion_started)
//   Present/Intruding --人が見えない状態が release秒続いた--> Idle
//
// 時間は、呼び出し側が now_seconds で渡す(テストしやすくするため)。
class IntrusionDetector {
public:
    enum class State { Idle, Present, Intruding };

    struct Update {
        State state;
        bool intrusion_started;  // 侵入と判定された、まさにその瞬間だけ true
        double dwell_seconds;    // いま、エリア内にいる時間(Idleのときは0)
    };

    IntrusionDetector(double dwell_seconds, double release_seconds);

    // 検出結果を反映する。person_in_zone: いまエリア内に、人が1人以上いるか
    Update update(bool person_in_zone, double now_seconds);

private:
    double dwell_seconds_;
    double release_seconds_;
    State state_ = State::Idle;
    double present_since_ = 0.0;  // エリア内に入った時刻
    double last_seen_ = 0.0;      // エリア内で、最後に人を見た時刻
};

}  // namespace cg
