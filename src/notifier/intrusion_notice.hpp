#pragma once
#include <string>
#include <utility>

#include "notifier/cooldown.hpp"
#include "notifier/notification_worker.hpp"

namespace cg {

// 侵入の通知を依頼する。依頼したら true(通知が無効のとき、連発防止で見送ったときは false)。
// image_path が空(画像を保存できなかった)でも、文字だけで通知する。
inline bool notify_intrusion(NotificationWorker* worker, Cooldown& cooldown, double now_seconds,
                             const std::string& time_text, int people, const std::string& image_path) {
    if (worker == nullptr || !cooldown.try_acquire(now_seconds)) return false;
    Notification n;
    n.message = "【侵入検知】エリア内に人を検知しました\n時刻: " + time_text +
                "\nエリア内の人数: " + std::to_string(people) + "人";
    if (image_path.empty()) n.message += "\n(画像は保存できませんでした)";
    n.image_path = image_path;
    worker->enqueue(std::move(n));
    return true;
}

}  // namespace cg
