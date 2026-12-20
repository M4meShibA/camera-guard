#include "zone/track_zone.hpp"

#include <algorithm>
#include <set>

namespace cg {

PerTrackIntrusion::PerTrackIntrusion(double dwell_seconds, double release_seconds)
    : dwell_seconds_(dwell_seconds), release_seconds_(release_seconds) {}

PerTrackIntrusion::Update PerTrackIntrusion::update(const std::vector<Observation>& observed,
                                                    const std::vector<int>& alive_ids, double now_seconds) {
    // 1. 追跡から外れた人の記録を、捨てる
    const std::set<int> alive(alive_ids.begin(), alive_ids.end());
    for (auto it = entries_.begin(); it != entries_.end();) {
        it = alive.count(it->first) ? std::next(it) : entries_.erase(it);
    }

    // 2. 今回、エリア内に見えた人の記録を、更新する
    std::set<int> seen_in_zone;
    for (const Observation& o : observed) {
        Entry& e = entries_[o.track_id];
        if (!o.in_zone) continue;
        seen_in_zone.insert(o.track_id);
        e.last_in_zone = now_seconds;
        if (!e.in_zone) {  // エリアに入った
            e.in_zone = true;
            e.in_zone_since = now_seconds;
            e.intruded = false;
        }
    }

    Update result;
    result.state = State::Idle;
    for (auto& [id, e] : entries_) {
        if (!e.in_zone) continue;

        // 3. エリア内で見えなくなって release_seconds たったら、「エリアを出た」とみなす
        //    (検出が一瞬途切れただけで、時間をリセットしないため)
        if (!seen_in_zone.count(id) && now_seconds - e.last_in_zone >= release_seconds_) {
            e.in_zone = false;
            e.intruded = false;
            continue;
        }

        // 4. その人の滞留時間が、基準に達したら、侵入(1人につき1回だけ)
        const double dwell = now_seconds - e.in_zone_since;
        if (!e.intruded && seen_in_zone.count(id) && dwell >= dwell_seconds_) {
            e.intruded = true;
            result.newly_intruding.push_back(id);
        }
        result.people_in_zone.push_back({id, dwell, e.intruded});
        result.max_dwell_seconds = std::max(result.max_dwell_seconds, dwell);
        if (e.intruded) {
            result.state = State::Intruding;
        } else if (result.state == State::Idle) {
            result.state = State::Present;
        }
    }
    return result;
}

}  // namespace cg
