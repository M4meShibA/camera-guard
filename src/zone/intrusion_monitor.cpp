#include "zone/intrusion_monitor.hpp"

#include <algorithm>
#include <cstddef>

namespace cg {

IntrusionMonitor::IntrusionMonitor(bool tracking_enabled, double iou_threshold, double max_age_seconds,
                                   double dwell_seconds, double release_seconds)
    : tracking_enabled_(tracking_enabled),
      tracker_(iou_threshold, max_age_seconds),
      per_track_(dwell_seconds, release_seconds),
      anyone_(dwell_seconds, release_seconds) {}

void IntrusionMonitor::apply(const PerTrackIntrusion::Update& u) {
    status_.state = u.state;
    status_.dwell_seconds = u.max_dwell_seconds;
    status_.people = u.people_in_zone;
    newly_intruding_ = u.newly_intruding;
}

bool IntrusionMonitor::update(const std::vector<Observation>& observations, double now_seconds) {
    if (!tracking_enabled_) {
        const bool anyone = std::any_of(observations.begin(), observations.end(),
                                        [](const Observation& o) { return o.in_zone; });
        const auto u = anyone_.update(anyone, now_seconds);
        status_.state = u.state;
        status_.dwell_seconds = u.dwell_seconds;
        return u.intrusion_started;
    }

    std::vector<TrackBox> boxes;
    boxes.reserve(observations.size());
    for (const Observation& o : observations) boxes.push_back(o.box);
    tracker_.update(boxes, now_seconds);
    track_ids_ = tracker_.last_assignment();

    std::vector<PerTrackIntrusion::Observation> tracked;
    tracked.reserve(observations.size());
    for (std::size_t i = 0; i < observations.size(); ++i) {
        tracked.push_back({track_ids_[i], observations[i].in_zone});
    }
    apply(per_track_.update(tracked, tracker_.alive_ids(), now_seconds));
    return !newly_intruding_.empty();
}

void IntrusionMonitor::video_lost(double now_seconds) {
    if (!tracking_enabled_) {
        update({}, now_seconds);
        return;
    }
    tracker_.reset();
    track_ids_.clear();
    apply(per_track_.update({}, {}, now_seconds));
}

}  // namespace cg
