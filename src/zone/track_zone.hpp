#pragma once
#include <map>
#include <vector>

#include "zone/zone.hpp"  // IntrusionDetector::State を使う

namespace cg {

// 「人ごとに」エリア内にいる時間を数えて、侵入を判定する。
//
// 従来の IntrusionDetector は、「エリア内に、誰かいる」という状態の時間を数えていた。
// そのため、Aさんが1秒、続けてBさんが1秒、エリアを横切ると、「2秒、誰かいた」として、侵入と誤判定していた。
// こちらは、人(トラックID)ごとに時間を数えるので、誰も2秒いなければ、侵入にならない。
class PerTrackIntrusion {
public:
    using State = IntrusionDetector::State;

    struct Observation {
        int track_id;
        bool in_zone;  // その人の足元が、エリア内にあるか
    };
    struct Person {
        int track_id;
        double dwell_seconds;  // その人が、エリア内にいる時間
        bool intruding;        // dwell_seconds が、侵入の基準に達したか
    };
    struct Update {
        State state;                         // エリア全体の状態(誰もいない / いる / 侵入)
        std::vector<int> newly_intruding;    // 今回、基準に達した人(1人につき、1回だけ)
        std::vector<Person> people_in_zone;  // いまエリア内にいる人
        double max_dwell_seconds = 0.0;      // いちばん長くいる人の時間
    };

    PerTrackIntrusion(double dwell_seconds, double release_seconds);

    // observed: 今回の検出で見えた人。alive_ids: トラッカーが、いま追跡中の全員(消えた人の記録を捨てるため)。
    Update update(const std::vector<Observation>& observed, const std::vector<int>& alive_ids, double now_seconds);

    void reset() { entries_.clear(); }

private:
    struct Entry {
        bool in_zone = false;
        double in_zone_since = 0.0;  // エリア内に入った時刻
        double last_in_zone = 0.0;   // エリア内で、最後に見た時刻
        bool intruded = false;       // 侵入の基準に達したか(通知を1回だけにするため)
    };

    double dwell_seconds_;
    double release_seconds_;
    std::map<int, Entry> entries_;  // トラックID → 記録
};

}  // namespace cg
