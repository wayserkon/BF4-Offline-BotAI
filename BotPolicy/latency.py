"""Measure first trigger commands from a local BotMod log, without collecting names."""
import argparse
from collections import deque
from pathlib import Path
import re
from statistics import median

trigger = re.compile(rb"policy: trigger .*?range=([\d.]+) return=(\d) error=\d delay_ms=(\d+)(?: gate_ms=(\d+))?")

def sessions(path, limit):
    recent = deque(maxlen=limit)
    with path.open("rb") as f:
        for line in f:
            if b"core: loaded generation" in line:
                recent.append((line[:8].decode("ascii", "replace"), []))
            elif recent and b"policy: trigger" in line:
                match = trigger.search(line)
                if match:
                    metres, ret, elapsed, gate = match.groups()
                    recent[-1][1].append((float(metres), int(ret), int(elapsed), int(gate or 0)))
    return recent

def summarize(samples):
    for label, low, high in [("all",0,1000),("<15m",0,15),("15-30m",15,30),(">=30m",30,1000)]:
        rows = [r for r in samples if low <= r[0] < high]
        if not rows:
            continue
        ms = sorted(r[2] for r in rows)
        gates = [r[3] for r in rows if r[3]]
        print("%7s  n=%3d  median=%6.1fms  p90=%4dms  >=1s=%3d  return=%3d  gate=%s" %
              (label,len(rows),median(ms),ms[(9*len(ms)-1)//10],sum(v>=1000 for v in ms),
               sum(r[1] for r in rows),str(median(gates)) if gates else "-"))

if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    parser.add_argument("--last",type=int,default=1)
    args = parser.parse_args()
    for start, samples in sessions(args.log,args.last):
        print("Session", start)
        summarize(samples)
