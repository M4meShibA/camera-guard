#include <cstdio>
#include <ctime>
#include <filesystem>
#include <string>
#include <vector>

#include <sqlite3.h>

#include "storage/event_store.hpp"

// 外部ライブラリなしの簡単なテスト(第11週で GoogleTest に切り替える予定)
static int g_failed = 0;
#define CHECK(cond)                                                          \
    do {                                                                     \
        if (!(cond)) {                                                       \
            std::printf("FAILED: %s (line %d)\n", #cond, __LINE__);          \
            ++g_failed;                                                      \
        }                                                                    \
    } while (0)

struct Row {
    std::string occurred_at, kind, snapshot;
    int notified = 0;
    bool snapshot_is_null = false;
};

// 別の接続でDBを開いて、全行を読み戻す
static std::vector<Row> read_all(const std::string& path) {
    std::vector<Row> rows;
    sqlite3* db = nullptr;
    if (sqlite3_open_v2(path.c_str(), &db, SQLITE_OPEN_READWRITE, nullptr) != SQLITE_OK) return rows;
    sqlite3_stmt* stmt = nullptr;
    const char* sql = "SELECT occurred_at, kind, snapshot_path, notified FROM events ORDER BY id;";
    if (sqlite3_prepare_v2(db, sql, -1, &stmt, nullptr) == SQLITE_OK) {
        while (sqlite3_step(stmt) == SQLITE_ROW) {
            Row r;
            r.occurred_at = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 0));
            r.kind = reinterpret_cast<const char*>(sqlite3_column_text(stmt, 1));
            const unsigned char* snap = sqlite3_column_text(stmt, 2);
            r.snapshot_is_null = (snap == nullptr);
            if (snap != nullptr) r.snapshot = reinterpret_cast<const char*>(snap);
            r.notified = sqlite3_column_int(stmt, 3);
            rows.push_back(r);
        }
    }
    sqlite3_finalize(stmt);
    sqlite3_close(db);
    return rows;
}

static void remove_db(const std::string& path) {
    std::filesystem::remove(path);
    std::filesystem::remove(path + "-wal");
    std::filesystem::remove(path + "-shm");
}

int main(int argc, char** argv) {
    const std::string path = (argc > 1) ? argv[1] : "event_store_test.db";
    remove_db(path);

    // 2026-11-26 12:34:56(ローカル時刻)
    std::tm tm_value{};
    tm_value.tm_year = 2026 - 1900;
    tm_value.tm_mon = 10;
    tm_value.tm_mday = 26;
    tm_value.tm_hour = 12;
    tm_value.tm_min = 34;
    tm_value.tm_sec = 56;
    tm_value.tm_isdst = -1;
    const std::time_t t = std::mktime(&tm_value);

    {
        cg::EventStore store(path);

        cg::Event a;
        a.kind = "intrusion";
        a.dwell_seconds = 2.4;
        a.snapshot_path = "snapshots/a.jpg";
        a.notified = true;
        CHECK(store.insert(a, t));

        cg::Event b;
        b.kind = "camera_lost";  // 画像なし・通知なし
        CHECK(store.insert(b, t + 10));

        cg::Event c;
        c.kind = "note'; DROP TABLE events; --";  // SQLインジェクションの試し(ただの文字として保存される)
        CHECK(store.insert(c, t + 20));
    }

    auto rows = read_all(path);
    CHECK(rows.size() == 3);
    if (rows.size() == 3) {
        CHECK(rows[0].kind == "intrusion");
        CHECK(rows[0].occurred_at == "2026-11-26 12:34:56");
        CHECK(rows[0].snapshot == "snapshots/a.jpg");
        CHECK(rows[0].notified == 1);
        CHECK(rows[1].kind == "camera_lost");
        CHECK(rows[1].snapshot_is_null);  // 空の文字は、NULLで保存される
        CHECK(rows[1].notified == 0);
        CHECK(rows[1].occurred_at == "2026-11-26 12:35:06");
        CHECK(rows[2].kind == "note'; DROP TABLE events; --");
    }

    {
        // もう一度開いても、履歴は消えず、続きに追記される
        cg::EventStore store(path);
        cg::Event d;
        d.kind = "started";
        CHECK(store.insert(d, t + 30));
    }
    CHECK(read_all(path).size() == 4);

    // 開けない場所(親がファイル)を指定したら、例外になる
    bool threw = false;
    try {
        cg::EventStore bad(path + "/sub/x.db");
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);

    remove_db(path);
    if (g_failed == 0) std::printf("ALL TESTS PASSED\n");
    return g_failed == 0 ? 0 : 1;
}
