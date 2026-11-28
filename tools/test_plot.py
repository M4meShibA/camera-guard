"""plot_resources.py のテスト。 実行: python tools/test_plot.py
合成したCSV(安定・メモリ増加・再起動あり)で、要約の判定が正しいかを確かめる。"""
import csv
import sys
import tempfile
from datetime import datetime, timedelta
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import plot_resources as pr  # noqa: E402

HEADER = ["timestamp", "pid", "running", "cpu_percent", "rss_mb", "private_mb", "threads", "handles"]
failed = 0


def check(cond, label):
    global failed
    if not cond:
        print(f"FAILED: {label}")
        failed += 1


def write_csv(path, hours, rss_fn, restart_at=None, gap=None):
    """1分ごとに hours 時間ぶんの記録を作る。restart_at(分)でPIDを変え、gap(開始分, 終了分)は動いていない扱い。"""
    t0 = datetime(2026, 11, 26, 9, 0, 0)
    pid = 1000
    with open(path, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(HEADER)
        for m in range(int(hours * 60)):
            t = (t0 + timedelta(minutes=m)).isoformat(timespec="seconds")
            if restart_at is not None and m == restart_at:
                pid = 2000
            if gap and gap[0] <= m < gap[1]:
                w.writerow([t, "", 0, "", "", "", "", ""])
                continue
            local = m - (restart_at if restart_at is not None and m >= restart_at else 0)
            w.writerow([t, pid, 1, 12.5, round(rss_fn(local), 1), round(rss_fn(local) + 20, 1), 18, 300])


with tempfile.TemporaryDirectory() as tmp:
    tmp = Path(tmp)

    # 1. 安定: 400MB前後で、ほぼ一定(小さな揺れだけ)
    p = tmp / "stable.csv"
    write_csv(p, 24, lambda m: 400 + (m % 7) * 0.3)
    s = pr.make_report(str(p), str(tmp / "stable.png"), str(tmp / "stable.md"))
    check(s["restarts"] == 0, "stable: no restarts")
    check(s["handles_early"] == 300 and s["handles_late"] == 300 and s["handles_max"] == 300, "stable: handles")
    check(s["verdict"] == "stable", f"stable verdict (got {s.get('verdict')})")
    check((tmp / "stable.png").stat().st_size > 5000, "stable: png created")
    check("再起動の回数" in (tmp / "stable.md").read_text(encoding="utf-8"), "stable: md created")

    # 2. メモリが増え続ける(1時間に10MB)
    p = tmp / "leak.csv"
    write_csv(p, 24, lambda m: 400 + m / 60 * 10)
    s = pr.make_report(str(p), str(tmp / "leak.png"))
    check(s["verdict"] == "growing", f"leak verdict (got {s.get('verdict')})")
    check(8 < s["rss_slope_mb_per_h"] < 12, f"leak slope (got {s['rss_slope_mb_per_h']:.2f})")

    # 3. 途中で1回再起動(12時間目)+ 3分間、動いていない時間
    p = tmp / "restart.csv"
    write_csv(p, 24, lambda m: 400 + (m % 5) * 0.2, restart_at=12 * 60, gap=(12 * 60 - 3, 12 * 60))
    s = pr.make_report(str(p), str(tmp / "restart.png"))
    check(s["restarts"] == 1, f"restart count (got {s['restarts']})")
    check(s["not_running_samples"] == 3, f"not running samples (got {s['not_running_samples']})")
    check(s["verdict"] == "stable", "restart: verdict by longest segment")

    # 4. 記録の空白: 3.4時間の記録 → 17時間の空白(ツールを止めていた)→ 新しいPIDで3.1時間の記録
    #    (実際にあった場面。空白は、再起動とは数えず、「記録した時間」にも入れない)
    p = tmp / "gap.csv"
    t0 = datetime(2026, 11, 26, 19, 58, 0)
    with open(p, "w", newline="", encoding="utf-8") as f:
        w = csv.writer(f)
        w.writerow(HEADER)
        for m in range(int(3.4 * 60)):
            w.writerow([(t0 + timedelta(minutes=m)).isoformat(timespec="seconds"), 1000, 1, 70, 75.0, 59.0, 27, 676])
        start2 = t0 + timedelta(minutes=int(20.3 * 60))
        for m in range(int(3.1 * 60)):
            w.writerow([(start2 + timedelta(minutes=m)).isoformat(timespec="seconds"), 2000, 1, 3, 50.0, 54.0, 28, 680])
    s = pr.make_report(str(p), str(tmp / "gap.png"), str(tmp / "gap.md"))
    check(s["gap_count"] == 1, f"gap count (got {s['gap_count']})")
    check(s["restarts"] == 0, f"gap is not a restart (got {s['restarts']})")
    check(abs(s["recorded_hours"] - 6.5) < 0.1, f"recorded hours (got {s['recorded_hours']:.2f})")
    check(abs(s["span_hours"] - 23.4) < 0.1, f"span hours (got {s['span_hours']:.2f})")
    check(abs(s["gap_hours"] - 16.9) < 0.2, f"gap hours (got {s['gap_hours']:.2f})")
    check(abs(s["longest_hours"] - 3.4) < 0.1, f"longest segment (got {s['longest_hours']:.2f})")
    check("記録の空白" in (tmp / "gap.md").read_text(encoding="utf-8"), "gap row in md")
    check("記録がある」と書いて" in pr.verdict_text(s), "verdict warns about the gap")

    # 5. 短すぎる記録は、判定しない
    p = tmp / "short.csv"
    write_csv(p, 0.1, lambda m: 400)
    s = pr.make_report(str(p), str(tmp / "short.png"))
    check(s["verdict"] == "not_enough", f"short -> not_enough (got {s.get('verdict')})")

    # 6. 空のCSV(見出しだけ)
    p = tmp / "empty.csv"
    p.write_text(",".join(HEADER) + "\n", encoding="utf-8")
    check(pr.make_report(str(p), str(tmp / "empty.png"))["empty"], "empty csv")

print("ALL TESTS PASSED" if failed == 0 else f"{failed} FAILED")
sys.exit(0 if failed == 0 else 1)
