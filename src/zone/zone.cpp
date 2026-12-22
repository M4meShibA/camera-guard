#include "zone/zone.hpp"

#include <algorithm>

namespace cg {

bool point_in_polygon(const std::vector<Point>& polygon, const Point& p) {
    bool inside = false;
    const std::size_t n = polygon.size();
    if (n < 3) return false;

    // 各辺(j -> i)について、点pから右に伸ばした線が、辺と交わるかを調べる
    for (std::size_t i = 0, j = n - 1; i < n; j = i++) {
        const Point& a = polygon[i];
        const Point& b = polygon[j];
        const bool y_straddles = (a.y > p.y) != (b.y > p.y);  // 辺が、点のy座標をまたぐか
        if (y_straddles) {
            // 辺と、点と同じ高さの線との交点の x 座標
            const double x_cross = (b.x - a.x) * (p.y - a.y) / (b.y - a.y) + a.x;
            if (p.x < x_cross) inside = !inside;  // 交点が点の右側にあれば、1回交わった
        }
    }
    return inside;
}

Point foot_point(double box_x, double box_y, double box_w, double box_h, double frame_w, double frame_h) {
    constexpr double kInsideEdge = 1.0 - 1e-6;
    return {(box_x + box_w / 2.0) / frame_w, std::min((box_y + box_h) / frame_h, kInsideEdge)};
}

IntrusionDetector::IntrusionDetector(double dwell_seconds, double release_seconds)
    : dwell_seconds_(dwell_seconds), release_seconds_(release_seconds) {}

IntrusionDetector::Update IntrusionDetector::update(bool person_in_zone, double now_seconds) {
    bool started = false;

    if (person_in_zone) {
        last_seen_ = now_seconds;
        if (state_ == State::Idle) {
            state_ = State::Present;
            present_since_ = now_seconds;
        }
        if (state_ == State::Present && now_seconds - present_since_ >= dwell_seconds_) {
            state_ = State::Intruding;
            started = true;
        }
    } else if (state_ != State::Idle && now_seconds - last_seen_ >= release_seconds_) {
        // 検出が一瞬途切れただけで解除しないように、release_seconds だけ待ってから解除する
        state_ = State::Idle;
    }

    const double dwell = (state_ == State::Idle) ? 0.0 : (now_seconds - present_since_);
    return Update{state_, started, dwell};
}

}  // namespace cg
