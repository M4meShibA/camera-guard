#pragma once
#include <ctime>
#include <mutex>
#include <string>

struct sqlite3;  // SQLiteの型(前方宣言)

namespace cg {

// 履歴に残す出来事1件
struct Event {
    std::string kind;           // started / stopped / intrusion / camera_lost / camera_restored
    double dwell_seconds = 0.0;  // 侵入のとき、エリア内にいた秒数
    std::string snapshot_path;  // 保存した画像のパス(なければ空)
    bool notified = false;      // 通知を依頼したか(連発防止で見送ったときは false)
    std::string detail;         // 補足(自由な文)
};

// 出来事を、SQLiteのファイルに記録する。
// 書き込むのはこのクラスだけで、管理画面(Python)は、読み取りだけを行う。
class EventStore {
public:
    // 開けない・テーブルを作れないときは、std::runtime_error を投げる
    explicit EventStore(const std::string& db_path);
    ~EventStore();

    EventStore(const EventStore&) = delete;
    EventStore& operator=(const EventStore&) = delete;

    // 1件記録する。失敗してもプログラムは止めず、false を返す(監視を、記録の不具合で止めないため)
    bool insert(const Event& event, std::time_t when);

private:
    bool exec(const char* sql);

    sqlite3* db_ = nullptr;
    std::mutex mutex_;
};

}  // namespace cg
