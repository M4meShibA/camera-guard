"""resources.csv(monitor_resources.py が記録)から、グラフと要約を作る。

使い方:
    python tools/plot_resources.py logs/resources.csv
    python tools/plot_resources.py logs/resources.csv --out-dir docs     # READMEに載せる用に、docs/ に出す

出力: <out-dir>/resources.png(グラフ)と <out-dir>/resources_summary.md(READMEに貼れる表)

「記録の空白」について:
    記録ツールを止めたり、PCがスリープしたりして、記録が途切れた時間は、データがない。
    その時間を、線でつないで「動き続けていた」ように見せないために、空白として扱う。
    「記録した時間」は、実際にデータがある時間だけを数える(最初〜最後の期間とは、別に表示する)。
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
from matplotlib.patches import Patch  # noqa: E402

WARMUP_MINUTES = 10  # 起動直後は、メモリが増えるのが普通なので、傾向の判定から除く
MIN_GAP_SECONDS = 30.0  # 記録の間隔が、これ未満の差は、空白とみなさない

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


def gap_threshold_seconds(rows: list) -> float:
    """記録の間隔(中央値)の3倍を超えて、次の記録が来なかったら、「記録の空白」とみなす。"""
    deltas = [(b["time"] - a["time"]).total_seconds() for a, b in zip(rows, rows[1:])]
    deltas = [d for d in deltas if d > 0]
    if not deltas:
        return MIN_GAP_SECONDS
    return max(3.0 * statistics.median(deltas), MIN_GAP_SECONDS)


def find_gaps(rows: list) -> list:
    """記録の空白を、(開始の行番号, 終了の行番号)の一覧で返す。"""
    threshold = gap_threshold_seconds(rows)
    return [(i - 1, i) for i in range(1, len(rows))
            if (rows[i]["time"] - rows[i - 1]["time"]).total_seconds() > threshold]


def _segments(rows: list, gaps: list):
    """同じPIDが、途切れず連続して動いていた区間に分ける。(区間の一覧, 再起動の回数)を返す。
    区切るのは、PIDが変わったとき(=再起動)と、記録の空白があったとき(=再起動とは数えない)。"""
    gap_after = {a for a, _ in gaps}  # この行の直後に、空白がある
    segments, current, current_pid, restarts = [], [], None, 0
    for i, r in enumerate(rows):
        if r["running"] and r["pid"] is not None:
            if current and r["pid"] != current_pid:
                segments.append(current)
                current = []
                restarts += 1  # 空白をまたがずに、PIDが変わった = 再起動
            current.append(r)
            current_pid = r["pid"]
        if i in gap_after and current:
            segments.append(current)
            current = []
            current_pid = None  # 空白のあとのPIDの違いは、再起動とは数えない
    if current:
        segments.append(current)
    return segments, restarts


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
    threshold = gap_threshold_seconds(rows)
    gaps = find_gaps(rows)
    gap_seconds = sum((rows[b]["time"] - rows[a]["time"]).total_seconds() for a, b in gaps)
    span_h = (rows[-1]["time"] - t0).total_seconds() / 3600
    recorded_h = max(0.0, (span_h * 3600 - gap_seconds)) / 3600

    running = [r for r in rows if r["running"] and r["rss"] is not None]
    segments, restarts = _segments(rows, gaps)
    s = {
        "empty": False,
        "start": t0,
        "end": rows[-1]["time"],
        "span_hours": span_h,
        "recorded_hours": recorded_h,
        "gap_count": len(gaps),
        "gap_hours": gap_seconds / 3600,
        "gap_threshold_seconds": threshold,
        "samples": len(rows),
        "running_samples": len(running),
        "not_running_samples": len(rows) - len(running),
        "restarts": restarts,
        "segments": len(segments),
    }
    if not running or not segments:
        return s

    s["rss_max"] = max(r["rss"] for r in running)
    cpus = [r["cpu"] for r in running if r["cpu"] is not None]
    s["cpu_mean"] = statistics.mean(cpus) if cpus else None
    s["cpu_max"] = max(cpus, default=None)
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
        # ハンドル数も、メモリと同じ見方にする(最初と最後の1点ずつは、起動直後・終了直前の動きに引っ張られるため)
        hs_steady = [r["handles"] for r in steady if r["handles"] is not None]
        if len(hs_steady) >= 6:
            kh = max(1, len(hs_steady) // 10)
            s["handles_early"] = statistics.median(hs_steady[:kh])
            s["handles_late"] = statistics.median(hs_steady[-kh:])
            s["handles_max"] = max(hs_steady)
    else:
        s["verdict"] = "not_enough"
    return s


def _fmt(v, digits=1, unit=""):
    return "-" if v is None else f"{v:.{digits}f}{unit}"


def summary_markdown(s: dict) -> str:
    if s.get("empty"):
        return "記録がありません。\n"
    lines = ["| 項目 | 結果 |", "|---|---|"]
    lines.append(f"| 記録した時間(データがある時間) | {s['recorded_hours']:.1f} 時間 |")
    lines.append(f"| 期間(最初〜最後) | {s['span_hours']:.1f} 時間({s['start']:%Y-%m-%d %H:%M} 〜 {s['end']:%Y-%m-%d %H:%M}) |")
    if s["gap_count"]:
        lines.append(f"| 記録の空白(ツールやPCが止まっていた時間) | {s['gap_count']} 回、合計 {s['gap_hours']:.1f} 時間 |")
    lines.append(f"| 再起動の回数(記録が続いている間に、PIDが変わった回数) | {s['restarts']} 回 |")
    lines.append(f"| 動いていなかった記録 | {s['not_running_samples']} / {s['samples']} 件 |")
    if "rss_max" in s:
        lines.append(f"| メモリ(最大) | {s['rss_max']:.0f} MB |")
        lines.append(f"| 最長の連続稼働(記録が途切れなかった区間) | {s['longest_hours']:.1f} 時間(PID {s['longest_pid']}) |")
        if s["verdict"] != "not_enough":
            lines.append(f"| メモリの傾向(起動{WARMUP_MINUTES}分後〜、最長区間) | 前半 {s['rss_early']:.0f} MB → 後半 {s['rss_late']:.0f} MB"
                         f"({s['rss_growth_pct']:+.1f}%、{s['rss_slope_mb_per_h']:+.2f} MB/時間) |")
        lines.append(f"| CPU使用率(全体に対する%) | 平均 {_fmt(s['cpu_mean'])}% / 最大 {_fmt(s['cpu_max'])}% |")
        lines.append(f"| スレッド数 | {_fmt(s['threads_min'], 0)} 〜 {_fmt(s['threads_max'], 0)} |")
        if s.get("handles_early") is not None:
            lines.append(f"| ハンドル数(起動{WARMUP_MINUTES}分後〜、前半 → 後半、最大) | {s['handles_early']:.0f} → {s['handles_late']:.0f}(最大 {s['handles_max']:.0f}) |")
        elif s["handles_first"] is not None:
            lines.append(f"| ハンドル数(最初 → 最後) | {s['handles_first']:.0f} → {s['handles_last']:.0f} |")
    return "\n".join(lines) + "\n"


def verdict_text(s: dict) -> str:
    v = s.get("verdict")
    note = ""
    if s.get("gap_count"):
        note = (f"\n注意: 記録の空白が{s['gap_count']}回(合計{s['gap_hours']:.1f}時間)あります。"
                f"「{s['span_hours']:.1f}時間動かした」ではなく、「{s['recorded_hours']:.1f}時間分の記録がある」と書いてください。")
    if v == "stable":
        return "メモリは、ほぼ増えていません(安定している目安)。" + note
    if v == "growing":
        return "メモリが、増える傾向があります。もっと長く動かして、増え続けるか確認してください(メモリリークの疑い)。" + note
    if v == "not_enough":
        return "傾向を判定するには、連続して動いた記録が、まだ足りません。" + note
    return "動いている記録がありません。" + note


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
    gaps = find_gaps(rows)
    gap_after = {a for a, _ in gaps}
    nan = float("nan")

    def series(key):
        """動いていた行の値を、時間順に返す。記録の空白や、動いていなかった行をはさむところは、線を切る(nanを入れる)。"""
        xs, ys = [], []
        for i, r in enumerate(rows):
            if not r["running"] or r[key] is None:
                continue
            broken = i > 0 and (not rows[i - 1]["running"] or (i - 1) in gap_after)
            if broken and xs:
                xs.append(hours[i])
                ys.append(nan)
            xs.append(hours[i])
            ys.append(r[key])
        return xs, ys

    fig, axes = plt.subplots(4, 1, figsize=(10, 10), sharex=True)
    ax_mem, ax_cpu, ax_thr, ax_hnd = axes

    x, y = series("rss")
    ax_mem.plot(x, y, label=T("使用メモリ(ワーキングセット)", "Working set"), color="#1f77b4")
    x, y = series("private")
    if any(v == v for v in y):  # nan以外の値がある
        ax_mem.plot(x, y, label=T("プライベートメモリ", "Private bytes"), color="#ff7f0e", alpha=0.8)
    ax_mem.set_ylabel("MB")
    ax_mem.set_ylim(bottom=0)  # 縦軸を0から始める(小さな揺れを、大きな変化に見せないため。増加の傾向は、要約の数字で見る)
    ax_mem.set_title(T("メモリ使用量", "Memory"))

    x, y = series("cpu")
    ax_cpu.plot(x, y, color="#2ca02c")
    ax_cpu.set_ylabel("%")
    ax_cpu.set_ylim(bottom=0)
    ax_cpu.set_title(T("CPU使用率(全体に対する%)", "CPU usage (% of all cores)"))

    x, y = series("threads")
    ax_thr.plot(x, y, color="#9467bd")
    ax_thr.set_title(T("スレッド数", "Threads"))

    x, y = series("handles")
    if any(v == v for v in y):
        ax_hnd.plot(x, y, color="#8c564b")
    else:
        ax_hnd.text(0.5, 0.5, T("(この環境では、記録なし)", "(not available)"), transform=ax_hnd.transAxes, ha="center")
    ax_hnd.set_title(T("ハンドル数(増え続けていたら、リークの疑い)", "Handles (steady growth suggests a leak)"))
    ax_hnd.set_xlabel(T("経過時間(時間)", "Elapsed (hours)"))

    # 再起動(記録が続いている間に、PIDが変わった時点)に、赤い縦線を引く
    prev_pid = None
    for i, r in enumerate(rows):
        if not r["running"] or r["pid"] is None:
            continue
        if prev_pid is not None and r["pid"] != prev_pid:
            for ax in axes:
                ax.axvline(hours[i], color="red", linestyle="--", alpha=0.6)
        prev_pid = r["pid"]
        if i in gap_after:
            prev_pid = None  # 空白のあとのPIDの違いは、再起動とは数えない

    # 動いていなかった区間は灰色、記録の空白(データがない区間)は、斜線のオレンジにする
    for i, r in enumerate(rows):
        if not r["running"]:
            lo = hours[i - 1] if i > 0 else hours[i]
            hi = hours[i + 1] if i + 1 < len(rows) else hours[i]
            for ax in axes:
                ax.axvspan(lo, hi, color="gray", alpha=0.25)
    for a, b in gaps:
        for ax in axes:
            ax.axvspan(hours[a], hours[b], facecolor="#ffcc66", alpha=0.25, hatch="//", edgecolor="#e69500")

    handles, labels = ax_mem.get_legend_handles_labels()
    if gaps:
        handles.append(Patch(facecolor="#ffcc66", alpha=0.4, hatch="//", edgecolor="#e69500"))
        labels.append(T("記録なし(ツールやPCが止まっていた)", "No data (monitor/PC stopped)"))
    ax_mem.legend(handles, labels, loc="lower right")

    for ax in axes:
        ax.grid(True, alpha=0.3)
    fig.suptitle(T("camera_guard 長時間稼働テスト", "camera_guard long-run test")
                 + "  (" + T(f"記録 {s['recorded_hours']:.1f} h / 期間 {s['span_hours']:.1f} h, 再起動 {s['restarts']} 回)",
                           f"recorded {s['recorded_hours']:.1f} h / span {s['span_hours']:.1f} h, {s['restarts']} restarts)")
                 + "\n" + T("赤い点線: 再起動 / 灰色: 動いていなかった時間 / 斜線: 記録なし",
                            "red dashed: restart / gray: not running / hatched: no data"))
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
