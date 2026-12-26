"""Aggregate the last server run. Never export player names or coordinates."""
from collections import Counter
from pathlib import Path
import argparse
import re

def report(lines):
    counts=Counter()
    for line in lines:
        if "loader started (" in line:
            counts.clear()
        if "policy: " not in line:
            continue
        entry=line.partition("policy: ")[2]
        fields=dict(re.findall(r"(\w+)=(-?[\d.]+)",entry))
        if entry.startswith("contact "):
            counts["sampled"]+=1
            action=int(fields["choice"])
            names=["fire","approach","cover","evade"]
            counts[names[action]]+=1
            if "allowed" in fields:
                mask=int(fields["allowed"])
                for k,name in enumerate(names):
                    if mask&(1<<k):
                        counts["legal_"+name]+=1
            counts["share"]+=fields["share"]=="1"
            counts["multiple"]+=int(fields["enemies"])>1
        elif entry.startswith("trade "):
            counts[["contest","hold","withdraw"][int(fields["action"])]]+=1
        elif entry.startswith("rescue_dispatch "):
            counts["dispatch"]+=1
            counts["player_dispatch"]+=fields["target"]=="-1"
        elif entry.startswith("defib_release "):
            counts["released"]+=1
            counts["player_released"]+=fields["bot"]=="-1"
        elif entry.startswith("after_defib "):
            counts["same_near_return"]+=fields["same"]=="1" and fields["near"]=="1" and fields["deployed"]=="0"
        elif entry.startswith("player_down "):
            counts["down_samples"]+=1
            counts["safe_samples"]+=int(fields["safe"])>0
        elif entry.startswith("squad-fill team="):
            counts["joined"]+=1
        elif entry.startswith("escort_player "):
            counts["escort_changes"]+=1
        elif entry.startswith(("stride jump ","dodge jump ","trigger ")):
            counts[entry.split()[0]]+=1
    return counts

if __name__=="__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log",type=Path)
    args=parser.parse_args()
    with args.log.open(encoding="utf-8",errors="replace") as stream:
        totals=report(stream)
    for group in ("sampled fire approach cover evade share multiple",
                  "legal_approach legal_cover legal_evade",
                  "contest hold withdraw stride dodge trigger",
                  "joined escort_changes down_samples safe_samples",
                  "dispatch player_dispatch released player_released same_near_return"):
        print(" ".join(f"{k}={totals[k]}" for k in group.split()))
