r"""Summarises PresentMon captures into a table of FPS numbers.

    python bench\analyze_frames.py            (reads bench\results\*.csv)

Each file is one 60-second capture named <scenario><run>.csv, for example A1.csv, C3.csv. The
scenario letter groups the runs:

    A  SideQuest not running
    B  SideQuest in the tray (player never shown)
    C  overlay showing, video playing, 100% opacity
    D  overlay showing, video playing, 70% opacity (3 x Ctrl+Alt+PageDown from 100%)

Average FPS is frames / time (so long frames count for their length, which a plain mean of
per-frame FPS would hide). "1% low" is the FPS of the 99th-percentile frame time: 1 frame in 100 is
slower than this, which is what you feel as stutter.
"""
import csv
import statistics
import sys
from pathlib import Path

RESULTS = Path(__file__).resolve().parent / "results"
SCENARIOS = {
    "A": "SideQuest not running",
    "B": "SideQuest in the tray",
    "C": "Overlay playing, 100% opacity",
    "D": "Overlay playing, 70% opacity",
}
# PresentMon 2.x writes MsBetweenPresents; FrameTime is the name in its newer metric set.
FRAME_COLUMNS = ("MsBetweenPresents", "FrameTime")


def frame_times(path):
    with path.open(newline="", encoding="utf-8-sig") as f:
        reader = csv.DictReader(f)
        column = next((c for c in FRAME_COLUMNS if c in (reader.fieldnames or [])), None)
        if column is None:
            sys.exit(f"{path.name}: no frame-time column; columns are {reader.fieldnames}")
        times = []
        for row in reader:
            try:
                ms = float(row[column])
            except (TypeError, ValueError):
                continue  # "NA" and the like
            if ms > 0:
                times.append(ms)
    return times


def percentile(values, p):
    ordered = sorted(values)
    index = min(len(ordered) - 1, max(0, round(p / 100 * (len(ordered) - 1))))
    return ordered[index]


def summarise(times):
    total_s = sum(times) / 1000
    return {
        "frames": len(times),
        "seconds": total_s,
        "avg_fps": len(times) / total_s,
        "low1_fps": 1000 / percentile(times, 99),
        "p99_ms": percentile(times, 99),
    }


def main():
    files = sorted(RESULTS.glob("*.csv"))
    if not files:
        sys.exit(f"no captures in {RESULTS}")
    runs = {}
    print("| Run | Frames | Seconds | Avg FPS | 1% low FPS | 99th pct frame time |")
    print("| --- | ---: | ---: | ---: | ---: | ---: |")
    for path in files:
        s = summarise(frame_times(path))
        runs.setdefault(path.stem[0].upper(), []).append(s)
        print(f"| {path.stem} | {s['frames']} | {s['seconds']:.1f} | {s['avg_fps']:.1f} | "
              f"{s['low1_fps']:.1f} | {s['p99_ms']:.2f} ms |")

    print()
    print("| Scenario | Runs | Avg FPS (mean of runs) | 1% low FPS (mean of runs) | Change vs A |")
    print("| --- | ---: | ---: | ---: | ---: |")
    base = statistics.mean(r["avg_fps"] for r in runs["A"]) if "A" in runs else None
    for key in sorted(runs):
        avg = statistics.mean(r["avg_fps"] for r in runs[key])
        low = statistics.mean(r["low1_fps"] for r in runs[key])
        spread = f" ± {statistics.stdev(r['avg_fps'] for r in runs[key]):.1f}" if len(runs[key]) > 1 else ""
        change = f"{(avg - base) / base * 100:+.1f}%" if base else "n/a"
        print(f"| {key}: {SCENARIOS.get(key, '?')} | {len(runs[key])} | {avg:.1f}{spread} | {low:.1f} | {change} |")


if __name__ == "__main__":
    main()
