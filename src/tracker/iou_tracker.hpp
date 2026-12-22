#pragma once
#include <vector>

namespace cg {

// 検出された1つの枠(左上の座標と、幅・高さ)
struct TrackBox {
    double x = 0.0;
    double y = 0.0;
    double w = 0.0;
    double h = 0.0;
};

// 2つの枠の重なり具合(IoU = 重なった面積 / 合わせた面積。0.0〜1.0)
double iou(const TrackBox& a, const TrackBox& b);

// 追跡中の1人
struct Track {
    int id = 0;            // この人に付けた番号(消えるまで、変わらない)
    TrackBox box;          // 最後に見えたときの枠
    double first_seen = 0.0;
    double last_seen = 0.0;
};

// 「枠の重なり具合」で、前回の人と今回の人を結びつけて、人ごとに番号(ID)を付け続ける、簡単なトラッカー。
//
//   1. 今回の検出と、追跡中の人の、すべての組み合わせの重なり具合を調べる
//   2. 重なりが大きい組み合わせから順に、結びつける(しきい値 iou_threshold 以上のものだけ)
//   3. 今回も見えず、長く見えていない人(max_age_seconds より前)を、追跡から外す
//   4. 結びつかなかった検出は、新しい人として、新しい番号を付ける
//
// 時間は、呼び出し側が now_seconds で渡す(テストしやすくするため)。
class IouTracker {
public:
    IouTracker(double iou_threshold, double max_age_seconds);

    // 検出結果を反映する。戻り値は、いま追跡中の全員(今回見えた人と、少し前に見えた人)。
    const std::vector<Track>& update(const std::vector<TrackBox>& detections, double now_seconds);

    // 直近の update に渡した検出それぞれに付いた、番号(detections と同じ順)
    const std::vector<int>& last_assignment() const { return assignment_; }

    const std::vector<Track>& tracks() const { return tracks_; }
    std::vector<int> alive_ids() const;

    void reset();  // 全員の追跡をやめる(映像が切れたあとなど)。番号は、続きから振る

private:
    double iou_threshold_;
    double max_age_seconds_;
    int next_id_ = 1;
    std::vector<Track> tracks_;
    std::vector<int> assignment_;
};

}  // namespace cg
