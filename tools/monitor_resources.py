"""camera_guard.exe の、メモリ・CPU・スレッド数・ハンドル数を、一定間隔でCSVに記録する。

使い方(camera_guard を動かしている間に、別の画面で):
    python tools/monitor_resources.py
    python tools/monitor_resources.py --name camera_guard.exe --interval 60 --out logs/resources.csv

- Ctrl+C で止めると、グラフ(PNG)と要約も作る。実行中も、--plot-every 回ごとにグラフを更新する。
- camera_guard が落ちて、再起動されても、記録を続ける(PIDが変わったら、再起動として数える)。
- 同じCSVに、続けて追記できる。
"""
import argparse
import csv
import os
import signal
import time
from datetime import datetime
from pathlib import Path

import psutil

import plot_resources

HEADER = ["timestamp", "pid", "running", "cpu_percent", "rss_mb", "private_mb", "threads", "handles"]
MB = 1024 * 1024


def find_process(name: str):
    """名前が一致するプロセスのうち、いちばん新しく起動したものを返す(なければ None)。"""
    found = []
    for p in psutil.process_iter(["name", "create_time"]):
        try:
            if (p.info["name"] or "").lower() == name.lower():
                found.append(p)
        except (psutil.NoSuchProcess, psutil.AccessDenied):
            continue
    return max(found, key=lambda p: p.info["create_time"]) if found else None


def sample(proc: psutil.Process, first: bool) -> dict:
    """1回分の数字を取る。first=True のときは、CPUを1秒間だけ測る(2回目以降は、前回からの平均)。"""
    n_cpu = psutil.cpu_count() or 1
    with proc.oneshot():
        cpu = proc.cpu_percent(interval=1.0 if first else None) / n_cpu
        mem = proc.memory_info()
        threads = proc.num_threads()
        try:
            handles = proc.num_handles()  # Windowsだけ
        except (AttributeError, psutil.Error):
            handles = ""
    private = getattr(mem, "private", None)  # Windowsだけ
    return {
        "pid": proc.pid, "running": 1, "cpu_percent": round(cpu, 2),
        "rss_mb": round(mem.rss / MB, 1),
        "private_mb": round(private / MB, 1) if private is not None else "",
        "threads": threads, "handles": handles,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description="camera_guard の資源使用量を、CSVに記録する")
    parser.add_argument("--name", default="camera_guard.exe", help="記録するプロセス名(既定: camera_guard.exe)")
    parser.add_argument("--interval", type=float, default=60.0, help="記録の間隔(秒)(既定: 60)")
    parser.add_argument("--out", default="logs/resources.csv", help="CSVの保存先")
    parser.add_argument("--plot-every", type=int, default=60, help="何回記録するごとに、グラフを更新するか(0で、終了時だけ)")
    args = parser.parse_args()

    out = Path(args.out)
    out.parent.mkdir(parents=True, exist_ok=True)
    new_file = not out.exists() or out.stat().st_size == 0
    png = out.with_name("resources.png")
    md = out.with_name("resources_summary.md")

    stop = {"flag": False}
    signal.signal(signal.SIGINT, lambda *_: stop.update(flag=True))
    signal.signal(signal.SIGTERM, lambda *_: stop.update(flag=True))

    print(f"記録を始めます: {args.name} を {args.interval:g} 秒ごと -> {out}  (止めるには Ctrl+C)")
    proc = None
    count = 0
    with open(out, "a", newline="", encoding="utf-8") as f:
        writer = csv.writer(f)
        if new_file:
            writer.writerow(HEADER)
            f.flush()
        while not stop["flag"]:
            started = time.monotonic()
            now = datetime.now().isoformat(timespec="seconds")
            row = None
            try:
                if proc is None or not proc.is_running():
                    proc = find_process(args.name)
                    first = True
                else:
                    first = False
                if proc is not None:
                    row = sample(proc, first)
            except (psutil.NoSuchProcess, psutil.AccessDenied, psutil.ZombieProcess):
                proc = None
            if row is None:
                row = {"pid": "", "running": 0, "cpu_percent": "", "rss_mb": "", "private_mb": "", "threads": "", "handles": ""}
            writer.writerow([now] + [row[k] for k in HEADER[1:]])
            f.flush()  # 途中で止まっても、ここまでの記録が残るように
            count += 1

            if args.plot_every and count % args.plot_every == 0:
                try:
                    plot_resources.make_report(str(out), str(png), str(md))
                except Exception as e:  # グラフの失敗で、記録を止めない
                    print(f"グラフを作れませんでした: {e}")

            while not stop["flag"] and time.monotonic() - started < args.interval:
                time.sleep(0.5)

    print("\n記録を止めました。グラフを作ります...")
    try:
        s = plot_resources.make_report(str(out), str(png), str(md))
        if not s.get("empty"):
            print(plot_resources.summary_markdown(s))
            print(plot_resources.verdict_text(s))
            print(f"グラフ: {png}\n要約:   {md}")
    except Exception as e:
        print(f"グラフを作れませんでした: {e}")


if __name__ == "__main__":
    os.chdir(Path.cwd())
    main()
