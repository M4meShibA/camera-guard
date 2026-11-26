#include "storage/event_store.hpp"

#include <filesystem>
#include <stdexcept>

#include <spdlog/spdlog.h>
#include <sqlite3.h>

#include "common/time_util.hpp"

namespace cg {
namespace {

// テーブルの定義。管理画面(dashboard/db.py)は、この列名を前提に読む
constexpr const char* kSchema = R"SQL(
CREATE TABLE IF NOT EXISTS events (
    id            INTEGER PRIMARY KEY AUTOINCREMENT,
    occurred_at   TEXT    NOT NULL,            -- 発生時刻(パソコンの時刻) 'YYYY-MM-DD HH:MM:SS'
    kind          TEXT    NOT NULL,            -- started / stopped / intrusion / camera_lost / camera_restored
    dwell_seconds REAL,                        -- 侵入のとき、エリア内にいた秒数
    snapshot_path TEXT,                        -- 保存した画像のパス
    notified      INTEGER NOT NULL DEFAULT 0,  -- 通知を依頼したか(1/0)
    detail        TEXT
);
CREATE INDEX IF NOT EXISTS idx_events_time ON events(occurred_at);
)SQL";

}  // namespace

EventStore::EventStore(const std::string& db_path) {
    try {
        const std::filesystem::path p(db_path);
        if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
    } catch (const std::filesystem::filesystem_error& e) {
        throw std::runtime_error("データベースのフォルダを作れません: " + db_path);
    }

    const int flags = SQLITE_OPEN_READWRITE | SQLITE_OPEN_CREATE | SQLITE_OPEN_FULLMUTEX;
    if (sqlite3_open_v2(db_path.c_str(), &db_, flags, nullptr) != SQLITE_OK) {
        const std::string reason = (db_ != nullptr) ? sqlite3_errmsg(db_) : "メモリ不足";
        if (db_ != nullptr) {
            sqlite3_close(db_);
            db_ = nullptr;
        }
        throw std::runtime_error("データベースを開けません: " + db_path + " (" + reason + ")");
    }

    sqlite3_busy_timeout(db_, 3000);  // 管理画面が読んでいて混み合っても、最大3秒待つ
    exec("PRAGMA journal_mode=WAL;");  // 書き込み中でも、読み取りが止まらない方式
    exec("PRAGMA synchronous=NORMAL;");
    if (!exec(kSchema)) {
        sqlite3_close(db_);
        db_ = nullptr;
        throw std::runtime_error("データベースのテーブルを作れません: " + db_path);
    }
}

EventStore::~EventStore() {
    if (db_ != nullptr) sqlite3_close(db_);
}

bool EventStore::exec(const char* sql) {
    char* error = nullptr;
    const int rc = sqlite3_exec(db_, sql, nullptr, nullptr, &error);
    if (rc != SQLITE_OK) {
        spdlog::warn("SQLiteの実行に失敗しました: {}", error != nullptr ? error : "不明");
        sqlite3_free(error);
        return false;
    }
    return true;
}

bool EventStore::insert(const Event& event, std::time_t when) {
    std::lock_guard<std::mutex> lock(mutex_);

    constexpr const char* sql =
        "INSERT INTO events (occurred_at, kind, dwell_seconds, snapshot_path, notified, detail) "
        "VALUES (?1, ?2, ?3, ?4, ?5, ?6);";
    sqlite3_stmt* stmt = nullptr;
    if (sqlite3_prepare_v2(db_, sql, -1, &stmt, nullptr) != SQLITE_OK) {
        spdlog::warn("履歴の記録を準備できません: {}", sqlite3_errmsg(db_));
        return false;
    }

    const std::string when_text = format_time(when, "%Y-%m-%d %H:%M:%S");
    // 値は、SQLの文に直接つなげず、「?」の場所に渡す(SQLインジェクション対策)
    sqlite3_bind_text(stmt, 1, when_text.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_text(stmt, 2, event.kind.c_str(), -1, SQLITE_TRANSIENT);
    sqlite3_bind_double(stmt, 3, event.dwell_seconds);
    if (event.snapshot_path.empty()) {
        sqlite3_bind_null(stmt, 4);
    } else {
        sqlite3_bind_text(stmt, 4, event.snapshot_path.c_str(), -1, SQLITE_TRANSIENT);
    }
    sqlite3_bind_int(stmt, 5, event.notified ? 1 : 0);
    if (event.detail.empty()) {
        sqlite3_bind_null(stmt, 6);
    } else {
        sqlite3_bind_text(stmt, 6, event.detail.c_str(), -1, SQLITE_TRANSIENT);
    }

    const int rc = sqlite3_step(stmt);
    sqlite3_finalize(stmt);
    if (rc != SQLITE_DONE) {
        spdlog::warn("履歴を記録できませんでした: {}", sqlite3_errmsg(db_));
        return false;
    }
    return true;
}

}  // namespace cg
