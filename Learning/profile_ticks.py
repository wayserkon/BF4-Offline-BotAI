"""Extract numeric counters for one local trial. Do not export player events."""
import argparse
import csv
from pathlib import Path
import re

SAMPLE = re.compile(r"^(\d\d:\d\d:\d\d) perf: ([\d.]+) ms a tick \((\d+) bots\) -(.*)")
COST = re.compile(r" (\w+) ([\d.]+)/([\d.]+)")


def ticks(lines):
    for line in lines:
        match = SAMPLE.match(line)
        if not match:
            continue
        time, total, count, costs = match.groups()
        row = {"time": time, "bots": int(count), "measured_ms": float(total)}
        for key, mean, peak in COST.findall(costs):
            row[key+"_mean_ms"] = float(mean)
            row[key+"_max_ms"] = float(peak)
        yield row


def export(log, offset, end, csv_path):
    if not 0 <= offset <= end <= log.stat().st_size:
        raise ValueError("Trial log range unavailable")
    with log.open("rb") as stream:
        stream.seek(offset)
        rows = list(ticks(stream.read(end-offset).decode("utf8", "ignore").splitlines()))
    if not rows:
        print("No full 1800-tick sample recorded")
        return
    keys = dict.fromkeys(key for row in rows for key in row)
    with csv_path.open("w", newline="", encoding="ascii") as stream:
        writer = csv.DictWriter(stream, fieldnames=keys)
        writer.writeheader()
        writer.writerows(rows)
    mean = sum(r["measured_ms"] for r in rows)/len(rows)
    print(f"{len(rows)} samples of 1800 ticks, measured AI cost {mean:.3f} ms/tick")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("log", type=Path)
    parser.add_argument("offset", type=int)
    parser.add_argument("end", type=int)
    parser.add_argument("csv", type=Path)
    args = parser.parse_args()
    export(args.log, args.offset, args.end, args.csv)
