"""イベント履歴(SQLite)を、読み取りだけで扱う。

書き込みは、C++の本体(src/storage/event_store.cpp)だけが行う。
ここは、その表を読んで、管理画面(app.py)に渡す部分。Streamlitに依存しないので、単体でテストできる。
"""
import sqlite3
from datetime import datetime
from pathlib import Path
from typing import Optional

# 出来事の種類 → 画面に出す日本語
KIND_LABELS = {
    "started": "起動",
    "stopped": "停止",
    "intrusion": "侵入を検知",
    "camera_connected": "カメラに接続",
    "camera_lost": "カメラが切断",
    "camera_restored": "カメラが復帰",
    "detector_failed": "AIの検出が故障",
    "detector_restored": "AIの検出が復帰",
}


def _connect(db_path: str) -> Optional[sqlite3.Connection]:
    """読み取り専用の気持ちで開く。ファイルがなければ None(空のファイルを作ってしまわないため)。"""
    path = Path(db_path)
    if not path.is_file():
        return None
    conn = sqlite3.connect(str(path), timeout=3)
    conn.row_factory = sqlite3.Row
    conn.execute("PRAGMA query_only = ON")  # 間違って書き込まないようにする
    return conn


def fetch_events(db_path: str, limit: int = 100, kind: Optional[str] = None) -> list:
    """新しい順に、出来事を返す。DBがまだなければ、空のリスト。"""
    conn = _connect(db_path)
    if conn is None:
        return []
    try:
        sql = ("SELECT id, occurred_at, kind, dwell_seconds, snapshot_path, notified, detail "
               "FROM events")
        params: list = []
        if kind:
            sql += " WHERE kind = ?"
            params.append(kind)
        sql += " ORDER BY id DESC LIMIT ?"
        params.append(int(limit))
        return [dict(row) for row in conn.execute(sql, params)]
    finally:
        conn.close()


def count_events(db_path: str, kind: str, since: Optional[str] = None) -> int:
    """kind の件数。since('YYYY-MM-DD HH:MM:SS')を渡すと、その時刻以降だけ数える。"""
    conn = _connect(db_path)
    if conn is None:
        return 0
    try:
        sql = "SELECT COUNT(*) FROM events WHERE kind = ?"
        params: list = [kind]
        if since:
            sql += " AND occurred_at >= ?"
            params.append(since)
        return int(conn.execute(sql, params).fetchone()[0])
    finally:
        conn.close()


def count_today(db_path: str, kind: str = "intrusion", now: Optional[datetime] = None) -> int:
    """今日(0時以降)の件数。"""
    now = now or datetime.now()
    since = now.strftime("%Y-%m-%d 00:00:00")
    return count_events(db_path, kind, since)


def camera_status(db_path: str) -> str:
    """直近のカメラの状態: 'ok' / 'lost'(切断中) / 'stopped'(本体が停止) / 'unknown'(まだ接続の記録がない)。

    'started' は、本体が起動しただけで、カメラにつながったとは限らないので、'ok' にしない。
    """
    conn = _connect(db_path)
    if conn is None:
        return "unknown"
    try:
        row = conn.execute(
            "SELECT kind FROM events WHERE kind IN "
            "('started', 'stopped', 'camera_connected', 'camera_lost', 'camera_restored') "
            "ORDER BY id DESC LIMIT 1").fetchone()
    finally:
        conn.close()
    if row is None:
        return "unknown"
    return {"camera_connected": "ok", "camera_restored": "ok",
            "camera_lost": "lost", "stopped": "stopped"}.get(row["kind"], "unknown")
