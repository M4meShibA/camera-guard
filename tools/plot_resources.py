"""resources.csv(monitor_resources.py が記録)から、グラフと要約を作る。

使い方:
    python tools/plot_resources.py logs/resources.csv
    python tools/plot_resources.py logs/resources.csv --out-dir docs     # READMEに載せる用に、docs/ に出す

出力: <out-dir>/resources.png(グラフ)と <out-dir>/resources_summary.md(READMEに貼れる表)
"""
import argparse
import csv
import statistics
from datetime import datetime
from pathlib import Path
from typing import Optional

import matplotlib

matplotlib.use("Agg")  # 画面なしで、画像ファイルだけを作る
import matplotlib.pyplot as plt  # noqa: E402
from matplotlib import font_manager  # noqa: E402

WARMUP_MINUTES = 10  # 起動直後は、メモリが増えるのが普通なので、傾向の判定から除く

_JP_FONT_CANDIDATES = ["Yu Gothic", "Meiryo", "MS Gothic", "IPAexGothic", "IPAGothic",
                       "Noto Sans CJK JP", "Noto Sans CJK HK", "Noto Sans CJK SC"]


def _pick_japanese_font() -> Optional[str]:
    available = {f.name for f in font_manager.fontManager.ttflist}
    for name in _JP_FONT_CANDIDATES:
        if name in available:
            return name
    return None


def _num(value: str) -> Optional[float]:
    return float(value) if value not in ("", None) else None


def load(csv_path: str) -> list:
    """CSVを読んで、行ごとの辞書にする。"""
    rows = []
    with open(csv_path, newline="", encoding="utf-8") as f:
        for r in csv.DictReader(f):
            rows.append({
                "time": datetime.fromisoformat(r["timestamp"]),
                "pid": int(r["pid"]) if r["pid"] else None,
                "running": r["running"] == "1",
                "cpu": _num(r["cpu_percent"]),
                "rss": _num(r["rss_mb"]),
                "private": _num(r["private_mb"]),
                "threads": _num(r["threads"]),
                "handles": _num(r["handles"]),
            })
    return rows


def _segments(rows: list) -> list:
    """同じPIDが、連続して動いていた区間(=再起動で区切る)に分ける。"""
    segments, current, current_pid = [], [], None
    for r in rows:
        if not r["running"] or r["pid"] is None:
            continue
        if r["pid"] != current_pid and current:
            segments.append(current)
            current = []
        current.append(r)
        current_pid = r["pid"]
    if current:
        segments.append(current)
    return segments


def _slope_per_hour(points: list) -> float:
    """最小二乗法で、(時間[h], 値)の傾き(値/時間)を求める。"""
    n = len(points)
    if n < 2:
        return 0.0
    xs = [p[0] for p in points]
    ys = [p[1] for p in points]
    mx, my = sum(xs) / n, sum(ys) / n
    denom = sum((x - mx) ** 2 for x in xs)
    if denom == 0:
        return 0.0
    return sum((x - mx) * (y - my) for x, y in points) / denom


def summarize(rows: list) -> dict:
    """要約の数字を作る。"""
    if not rows:
        return {"empty": True}
    t0 = rows[0]["time"]
    duration_h = (rows[-1]["time"] - t0).total_seconds() / 3600
    running = [r for r in rows if r["running"] and r["rss"] is not None]
    segments = _segments(rows)
    s = {
        "empty": False,
        "start": t0,
        "end": rows[-1]["time"],
        "duration_h": duration_h,
        "samples": len(rows),
        "running_samples": len(running),
        "not_running_samples": len(rows) - len(running),
        "restarts": max(0, len(segments) - 1),
        "segments": len(segments),
    }
    if not running:
        return s

    s["rss_max"] = max(r["rss"] for r in running)
    s["cpu_mean"] = statistics.mean(r["cpu"] for r in running if r["cpu"] is not None) \
        if any(r["cpu"] is not None for r in running) else None
    s["cpu_max"] = max((r["cpu"] for r in running if r["cpu"] is not None), default=None)
    s["threads_min"] = min((r["threads"] for r in running if r["threads"] is not None), default=None)
    s["threads_max"] = max((r["threads"] for r in running if r["threads"] is not None), default=None)
    hs = [r["handles"] for r in running if r["handles"] is not None]
    s["handles_first"] = hs[0] if hs else None
    s["handles_last"] = hs[-1] if hs else None

    # 最も長く、連続して動いた区間で、メモリの傾向を見る
    longest = max(segments, key=lambda seg: (seg[-1]["time"] - seg[0]["time"]))
    seg_start = longest[0]["time"]
    s["longest_pid"] = longest[0]["pid"]
    s["longest_hours"] = (longest[-1]["time"] - seg_start).total_seconds() / 3600
    steady = [r for r in longest if (r["time"] - seg_start).total_seconds() / 60 >= WARMUP_MINUTES]
    s["trend_samples"] = len(steady)
    if len(steady) >= 6:
        pts = [((r["time"] - seg_start).total_seconds() / 3600, r["rss"]) for r in steady]
        k = max(1, len(steady) // 10)
        early = statistics.median(r["rss"] for r in steady[:k])
        late = statistics.median(r["rss"] for r in steady[-k:])
        s["rss_early"] = early
        s["rss_late"] = late
        s["rss_slope_mb_per_h"] = _slope_per_hour(pts)
        growth_pct = (late - early) / early * 100 if early else 0.0
        s["rss_growth_pct"] = growth_pct
        # 目安: 増加が5%未満で、傾きが2MB/時間未満なら「安定」。それ以外は「増加傾向あり」
        stable = growth_pct < 5.0 and s["rss_slope_mb_per_h"] < 2.0
        s["verdict"] = "stable" if stable else "growing"
    else:
        s["verdict"] = "not_enough"
    return s


def _fmt(v, digits=1, unit=""):
    return "-" if v is None else f"{v:.{digits}f}{unit}"


def summary_markdown(s: dict) -> str:
    if s.get("empty"):
        return "記録がありません。\n"
    lines = ["| 項目 | 結果 |", "|---|---|"]
    lines.append(f"| 記録した時間 | {s['duration_h']:.1f} 時間({s['start']:%Y-%m-%d %H:%M} 〜 {s['end']:%Y-%m-%d %H:%M}) |")
    lines.append(f"| 再起動の回数 | {s['restarts']} 回 |")
    lines.append(f"| 動いていなかった記録 | {s['not_running_samples']} / {s['samples']} 件 |")
    if "rss_max" in s:
        lines.append(f"| メモリ(最大) | {s['rss_max']:.0f} MB |")
        lines.append(f"| 最長の連続稼働 | {s['longest_hours']:.1f} 時間(PID {s['longest_pid']}) |")
        if s["verdict"] != "not_enough":
            lines.append(f"| メモリの傾向(起動{WARMUP_MINUTES}分後〜、最長区間) | 前半 {s['rss_early']:.0f} MB → 後半 {s['rss_late']:.0f} MB"
                         f"(+{s['rss_growth_pct']:.1f}%、{s['rss_slope_mb_per_h']:+.2f} MB/時間) |")
        lines.append(f"| CPU使用率(全体に対する%) | 平均 {_fmt(s['cpu_mean'])}% / 最大 {_fmt(s['cpu_max'])}% |")
        lines.append(f"| スレッド数 | {_fmt(s['threads_min'], 0)} 〜 {_fmt(s['threads_max'], 0)} |")
        if s["handles_first"] is not None:
            lines.append(f"| ハンドル数(最初 → 最後) | {s['handles_first']:.0f} → {s['handles_last']:.0f} |")
    return "\n".join(lines) + "\n"


def verdict_text(s: dict) -> str:
    v = s.get("verdict")
    if v == "stable":
        return "メモリは、ほぼ増えていません(安定している目安)。"
    if v == "growing":
        return "メモリが、増える傾向があります。もっと長く動かして、増え続けるか確認してください(メモリリークの疑い)。"
    if v == "not_enough":
        return "傾向を判定するには、連続して動いた記録が、まだ足りません。"
    return "動いている記録がありません。"


def make_report(csv_path: str, png_path: str, md_path: Optional[str] = None) -> dict:
    """グラフ(PNG)と、要約(Markdown)を作る。要約の辞書を返す。"""
    rows = load(csv_path)
    s = summarize(rows)
    if md_path:
        Path(md_path).write_text(summary_markdown(s), encoding="utf-8")
    if s.get("empty"):
        return s

    jp = _pick_japanese_font()
    if jp:
        plt.rcParams["font.family"] = jp
    plt.rcParams["axes.unicode_minus"] = False

    def T(japanese: str, english: str) -> str:  # 日本語フォントがなければ、英語の表示にする
        return japanese if jp else english

    t0 = rows[0]["time"]
    hours = [(r["time"] - t0).total_seconds() / 3600 for r in rows]
    run_idx = [i for i, r in enumerate(rows) if r["running"]]

    def series(key):
        return [hours[i] for i in run_idx if rows[i][key] is not None], \
               [rows[i][key] for i in run_idx if rows[i][key] is not None]

    fig, axes = plt.subplots(4, 1, figsize=(10, 10), sharex=True)
    ax_mem, ax_cpu, ax_thr, ax_hnd = axes

    x, y = series("rss")
    ax_mem.plot(x, y, label=T("使用メモリ(ワーキングセット)", "Working set"), color="#1f77b4")
    x, y = series("private")
    if y:
        ax_mem.plot(x, y, label=T("プライベートメモリ", "Private bytes"), color="#ff7f0e", alpha=0.8)
    ax_mem.set_ylabel("MB")
    ax_mem.set_ylim(bottom=0)  # 縦軸を0から始める(小さな揺れを、大きな変化に見せないため。増加の傾向は、要約の数字で見る)
    ax_mem.set_title(T("メモリ使用量", "Memory"))
    ax_mem.legend(loc="lower right")

    x, y = series("cpu")
    ax_cpu.plot(x, y, color="#2ca02c")
    ax_cpu.set_ylabel("%")
    ax_cpu.set_ylim(bottom=0)
    ax_cpu.set_title(T("CPU使用率(全体に対する%)", "CPU usage (% of all cores)"))

    x, y = series("threads")
    ax_thr.plot(x, y, color="#9467bd")
    ax_thr.set_title(T("スレッド数", "Threads"))

    x, y = series("handles")
    if y:
        ax_hnd.plot(x, y, color="#8c564b")
    else:
        ax_hnd.text(0.5, 0.5, T("(この環境では、記録なし)", "(not available)"), transform=ax_hnd.transAxes, ha="center")
    ax_hnd.set_title(T("ハンドル数(増え続けていたら、リークの疑い)", "Handles (steady growth suggests a leak)"))
    ax_hnd.set_xlabel(T("経過時間(時間)", "Elapsed (hours)"))

    # 再起動(PIDが変わった時点)に、縦線を引く。動いていなかった区間は、灰色にする
    prev_pid = None
    for i in run_idx:
        pid = rows[i]["pid"]
        if prev_pid is not None and pid != prev_pid:
            for ax in axes:
                ax.axvline(hours[i], color="red", linestyle="--", alpha=0.6)
        prev_pid = pid
    for i, r in enumerate(rows):
        if not r["running"]:
            lo = hours[i - 1] if i > 0 else hours[i]
            hi = hours[i + 1] if i + 1 < len(rows) else hours[i]
            for ax in axes:
                ax.axvspan(lo, hi, color="gray", alpha=0.25)

    for ax in axes:
        ax.grid(True, alpha=0.3)
    fig.suptitle(T("camera_guard 長時間稼働テスト", "camera_guard long-run test")
                 + f"  ({s['duration_h']:.1f} h, " + T(f"再起動 {s['restarts']} 回)", f"{s['restarts']} restarts)")
                 + "\n" + T("赤い点線: 再起動 / 灰色: 動いていなかった時間", "red dashed: restart / gray: not running"))
    fig.tight_layout()
    fig.savefig(png_path, dpi=120)
    plt.close(fig)
    return s


def main() -> None:
    parser = argparse.ArgumentParser(description="resources.csv から、グラフと要約を作る")
    parser.add_argument("csv", help="monitor_resources.py が作ったCSV")
    parser.add_argument("--out-dir", default=None, help="出力先(省略すると、CSVと同じフォルダ)")
    args = parser.parse_args()

    out_dir = Path(args.out_dir) if args.out_dir else Path(args.csv).resolve().parent
    out_dir.mkdir(parents=True, exist_ok=True)
    s = make_report(args.csv, str(out_dir / "resources.png"), str(out_dir / "resources_summary.md"))
    if s.get("empty"):
        print("記録がありません。")
        return
    print(summary_markdown(s))
    print(verdict_text(s))
    print(f"グラフ: {out_dir / 'resources.png'}")
    print(f"要約:   {out_dir / 'resources_summary.md'}")


if __name__ == "__main__":
    main()
