#include "tracker/iou_tracker.hpp"

#include <algorithm>
#include <cstddef>

namespace cg {

double iou(const TrackBox& a, const TrackBox& b) {
    const double left = std::max(a.x, b.x);
    const double top = std::max(a.y, b.y);
    const double right = std::min(a.x + a.w, b.x + b.w);
    const double bottom = std::min(a.y + a.h, b.y + b.h);
    const double inter_w = right - left;
    const double inter_h = bottom - top;
    if (inter_w <= 0.0 || inter_h <= 0.0) return 0.0;  // 重なっていない
    const double inter = inter_w * inter_h;
    const double uni = a.w * a.h + b.w * b.h - inter;
    return uni > 0.0 ? inter / uni : 0.0;
}

IouTracker::IouTracker(double iou_threshold, double max_age_seconds)
    : iou_threshold_(iou_threshold), max_age_seconds_(max_age_seconds) {}

void IouTracker::reset() {
    tracks_.clear();
    assignment_.clear();
}

std::vector<int> IouTracker::alive_ids() const {
    std::vector<int> ids;
    ids.reserve(tracks_.size());
    for (const Track& t : tracks_) ids.push_back(t.id);
    return ids;
}

const std::vector<Track>& IouTracker::update(const std::vector<TrackBox>& detections, double now_seconds) {
    // 1. すべての組み合わせの重なり具合を調べる(しきい値以上のものだけ残す)
    struct Pair {
        double score;
        std::size_t det;
        std::size_t track;
    };
    std::vector<Pair> pairs;
    for (std::size_t d = 0; d < detections.size(); ++d) {
        for (std::size_t t = 0; t < tracks_.size(); ++t) {
            const double score = iou(detections[d], tracks_[t].box);
            if (score >= iou_threshold_ && score > 0.0) pairs.push_back({score, d, t});
        }
    }
    // 2. 重なりが大きい順に、結びつける(同点のときは、番号が小さい人・先の検出を優先して、結果を一定にする)
    std::sort(pairs.begin(), pairs.end(), [&](const Pair& a, const Pair& b) {
        if (a.score != b.score) return a.score > b.score;
        if (tracks_[a.track].id != tracks_[b.track].id) return tracks_[a.track].id < tracks_[b.track].id;
        return a.det < b.det;
    });

    assignment_.assign(detections.size(), -1);
    std::vector<bool> track_used(tracks_.size(), false);
    for (const Pair& p : pairs) {
        if (assignment_[p.det] != -1 || track_used[p.track]) continue;  // どちらかが、すでに結びついている
        assignment_[p.det] = tracks_[p.track].id;
        track_used[p.track] = true;
        tracks_[p.track].box = detections[p.det];
        tracks_[p.track].last_seen = now_seconds;
    }

    // 3. 今回も見えず、長く見えていない人を、追跡から外す
    //    (結びつける前に外すと、検出の間隔が max_age_seconds より長いPCで、毎回新しい人になってしまう)
    tracks_.erase(std::remove_if(tracks_.begin(), tracks_.end(),
                                 [&](const Track& t) { return now_seconds - t.last_seen > max_age_seconds_; }),
                  tracks_.end());

    // 4. 結びつかなかった検出は、新しい人として、番号を付ける
    for (std::size_t d = 0; d < detections.size(); ++d) {
        if (assignment_[d] != -1) continue;
        Track t;
        t.id = next_id_++;
        t.box = detections[d];
        t.first_seen = now_seconds;
        t.last_seen = now_seconds;
        assignment_[d] = t.id;
        tracks_.push_back(t);
    }
    return tracks_;
}

}  // namespace cg
