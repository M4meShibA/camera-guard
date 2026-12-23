"""db.py のテスト。 実行: python dashboard/test_db.py  (Streamlit不要)"""
import json
import os
import sqlite3
import sys
import tempfile
from datetime import datetime
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import db  # noqa: E402

failed = 0


def check(cond: bool, label: str) -> None:
    global failed
    if not cond:
        print(f"FAILED: {label}")
        failed += 1


# C++側(event_store.cpp)と同じ表を作る
SCHEMA = """CREATE TABLE events (id INTEGER PRIMARY KEY AUTOINCREMENT, occurred_at TEXT NOT NULL,
kind TEXT NOT NULL, dwell_seconds REAL, snapshot_path TEXT, notified INTEGER NOT NULL DEFAULT 0, detail TEXT);"""

with tempfile.TemporaryDirectory() as tmp:
    path = str(Path(tmp) / "t.db")

    # DBがまだないとき: 空の結果を返し、空のファイルを勝手に作らない
    check(db.fetch_events(path) == [], "missing db -> []")
    check(db.count_events(path, "intrusion") == 0, "missing db -> 0")
    check(db.camera_status(path) == "unknown", "missing db -> unknown")
    check(not Path(path).exists(), "must not create a db file")

    conn = sqlite3.connect(path)
    conn.executescript(SCHEMA)
    rows = [
        ("2026-11-25 23:00:00", "started", 0, None, 0),
        ("2026-11-25 23:30:00", "intrusion", 2.5, "snapshots/old.jpg", 1),
        ("2026-11-26 09:00:00", "intrusion", 3.1, "snapshots/a.jpg", 1),
        ("2026-11-26 10:00:00", "intrusion", 2.2, None, 0),
        ("2026-11-26 11:00:00", "camera_lost", 0, None, 0),
    ]
    conn.executemany("INSERT INTO events (occurred_at, kind, dwell_seconds, snapshot_path, notified) VALUES (?,?,?,?,?)", rows)
    conn.commit()
    conn.close()

    ev = db.fetch_events(path)
    check(len(ev) == 5, "5 events")
    check(ev[0]["kind"] == "camera_lost", "newest first")
    check(len(db.fetch_events(path, limit=2)) == 2, "limit")
    check(all(e["kind"] == "intrusion" for e in db.fetch_events(path, kind="intrusion")), "kind filter")
    check(db.count_events(path, "intrusion") == 3, "total intrusions")
    check(db.count_today(path, now=datetime(2026, 11, 26, 12, 0, 0)) == 2, "today's intrusions")
    check(db.count_today(path, now=datetime(2026, 11, 27, 12, 0, 0)) == 0, "next day -> 0")
    check(db.camera_status(path) == "lost", "camera lost")

    conn = sqlite3.connect(path)
    conn.execute("INSERT INTO events (occurred_at, kind) VALUES ('2026-11-26 11:05:00', 'camera_restored')")
    conn.commit()
    conn.close()
    check(db.camera_status(path) == "ok", "camera restored")

    # 起動しただけ・停止したあとは、「つながっている」と表示しない
    for kind, expected in (("stopped", "stopped"), ("started", "unknown"), ("camera_connected", "ok"),
                           ("detector_failed", "ok")):
        conn = sqlite3.connect(path)
        conn.execute("INSERT INTO events (occurred_at, kind) VALUES ('2026-11-26 11:10:00', ?)", (kind,))
        conn.commit()
        conn.close()
        check(db.camera_status(path) == expected, f"after {kind} -> {expected}")

        # 停止の記録がないまま合図が止まったら、「応答なし」。正常に停止したあとは「停止」のまま
        check(db.camera_status(path, alive=False) == ("stopped" if kind == "stopped" else "no_response"),
              f"after {kind}, heartbeat stopped")

    # 生存の合図: 新しければ生きている。古い・ファイルがないときは、生きていない
    beat = Path(tmp) / "beat.txt"
    check(not db.is_alive(beat), "missing heartbeat")
    beat.write_text("1")
    os.utime(beat, (1000, 1000))
    check(db.is_alive(beat, now=1059), "fresh heartbeat")
    check(not db.is_alive(beat, now=1060), "stale heartbeat")

    # 合図の場所: 設定に従う。設定がない・壊れているときは、既定の場所
    root = Path(tmp)
    default = root / "data" / "heartbeat.txt"
    check(db.heartbeat_path(root) == default, "no config -> default")
    (root / "config").mkdir()
    config = root / "config" / "config.json"
    for text, expected in (("{broken", default), ("{}", default), ("[]", default),
                           (json.dumps({"watchdog": {"heartbeat_path": "run/beat.txt"}}), root / "run" / "beat.txt"),
                           (json.dumps({"watchdog": {"heartbeat_path": str(beat)}}), beat)):
        config.write_text(text, encoding="utf-8")
        check(db.heartbeat_path(root) == expected, f"heartbeat path: {text}")

    # 読み取り専用であること: 書き込もうとすると失敗する
    conn = db._connect(path)
    try:
        conn.execute("DELETE FROM events")
        check(False, "query_only must block writes")
    except sqlite3.OperationalError:
        pass
    conn.close()
    check(len(db.fetch_events(path)) == 10, "nothing deleted")

print("ALL TESTS PASSED" if failed == 0 else f"{failed} FAILED")
sys.exit(0 if failed == 0 else 1)
