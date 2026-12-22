#pragma once
#include <vector>

#include "tracker/iou_tracker.hpp"
#include "zone/track_zone.hpp"
#include "zone/zone.hpp"

namespace cg {

// 検出結果を受け取って、「追跡 → 滞留時間 → 侵入の判定」までを行う。OpenCVに依存しない。
//
// update は、「新しい検出結果が出たとき」と「検出を休ませている間(空の結果を渡す)」だけ呼ぶ。
// 古い検出結果で何度も呼ぶと、もういない人を「まだ見えている」と数えて、侵入と誤判定してしまう。
class IntrusionMonitor {
public:
    using State = IntrusionDetector::State;

    struct Observation {
        TrackBox box;
        bool in_zone;  // その人の足元が、エリア内にあるか
    };
    struct Status {
        State state = State::Idle;
        double dwell_seconds = 0.0;                     // いちばん長くいる人の時間
        std::vector<PerTrackIntrusion::Person> people;  // エリア内の人ごとの滞留(追跡が有効なとき)
    };

    IntrusionMonitor(bool tracking_enabled, double iou_threshold, double max_age_seconds,
                     double dwell_seconds, double release_seconds);

    // 検出結果を反映する。侵入が始まった瞬間だけ true。
    bool update(const std::vector<Observation>& observations, double now_seconds);

    // 映像が切れたとき。追跡をやり直す
    void video_lost(double now_seconds);

    const Status& status() const { return status_; }                          // 直近の状態
    const std::vector<int>& track_ids() const { return track_ids_; }          // 直近の検出それぞれのID(追跡が無効なら空)
    const std::vector<int>& newly_intruding() const { return newly_intruding_; }  // 直近の update で侵入になった人のID

private:
    void apply(const PerTrackIntrusion::Update& u);

    bool tracking_enabled_;
    IouTracker tracker_;
    PerTrackIntrusion per_track_;
    IntrusionDetector anyone_;  // 追跡が無効のとき: 「エリア内に誰かいる」時間で判定する
    Status status_;
    std::vector<int> track_ids_;
    std::vector<int> newly_intruding_;
};

}  // namespace cg
