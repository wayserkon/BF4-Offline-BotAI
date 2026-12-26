"""Aggregate the last server run. Never export player names or coordinates."""
from collections import Counter
from pathlib import Path
import argparse
import re

def telemetry(lines):
    """Pair events within a single round. Negative indices are anonymous."""
    totals=Counter()
    players=set()
    pairs={}
    for line in lines:
        row=line.rstrip("\r\n").split("\t")
        if row[0]=="RoundHeader":
            players.clear()
            pairs.clear()
        elif row[0]=="PlayerHeader" and len(row)>1 and row[1].isdigit():
            players.add(row[1])
        elif row[0] in ("Revive","Revived") and len(row)>=4:
            if not re.fullmatch(r"-?\d+",row[1]) or not row[2] or not row[3]:
                continue
            event=pairs.setdefault((row[2],row[3]),{})
            event[row[0]]=row[1]
            if len(event)==2 and "counted" not in event:
                event["counted"]=True
                totals["pairs"]+=1
                totals["by_player"]+=event["Revive"] in players
                totals["on_player"]+=event["Revived"] in players
                totals["anonymous_pair"]+=event["Revive"]==event["Revived"]=="-1"
    return totals

def report(lines):
    counts=Counter()
    pending_smoke=set()
    for line in lines:
        if "loader started (" in line:
            counts.clear()
            pending_smoke.clear()
        if "field: kit " in line or "field: release " in line:
            slot=re.search(r"\bb=(\d+)",line)
            if slot:
                pending_smoke.discard(slot[1])
            if "paddles=1" in line:
                counts["paddle_lives"]+=1
                counts["smoke_lives"]+="grenade=M18 " in line
        if "field: counter " in line:
            result=re.search(r"\bb=(\d+) kind=2 mask=(\d+)",line)
            if result and result[1] in pending_smoke:
                counts["smoke_used"]+=bool(int(result[2])&64)
                pending_smoke.remove(result[1])
        if "policy: " not in line:
            continue
        entry=line.partition("policy: ")[2]
        fields=dict(re.findall(r"(\w+)=(-?[\d.]+)",entry))
        if entry.startswith("rescue_smoke_input "):
            pending_smoke.add(fields["medic"])
        if entry.startswith(("contact ","trade ")):
            counts["gap_samples"]+=int(fields.get("gaps",0))>0
        for key in ("rescue_jump","rescue_smoke","rescue_smoke_input","rescue_exit","defib_draw"):
            if entry.startswith(key+" "):
                counts[key]+=1
                if key=="rescue_exit":
                    counts["exit_routes"]+=fields["route"]=="1"
                break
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
            style=int(fields.get("style",0))
            counts["risk_dispatch"]+=bool(style&32)
            counts["gap_dispatch"]+=bool(style&4)
        elif entry.startswith("defib_release "):
            counts["released"]+=1
            counts["player_released"]+=fields["bot"]=="-1"
        elif entry.startswith("defib_input "):
            counts["full_charge_commands"]+=int(fields["charged"])>=60
            counts["within_6s"]+=int(fields["charged"])>0 and int(fields["down_frames"])<360
        elif entry.startswith("body_return "):
            if fields["bot"]!="-1":
                counts["bot_returns"]+=1
                if fields["deployed"]=="1":
                    counts["deploy_returns"]+=1
                elif (fields["near"]=="1" and float(fields["hp"])>0
                      and 5<=int(fields["age"])<=600):
                    counts["near_without_request"]+=1
                    counts["same_without_request"]+=fields["same"]=="1"
                    # Observed identity, position and health are independent
                    # of the tactical controller's paddle commands.
                    if fields["same"]=="1" and fields.get("released") in ("0","1"):
                        key="with_input" if fields["released"]=="1" else "without_input"
                        counts["same_"+key]+=1
                        counts["same_full_hp"]+=float(fields["hp"])>=99.5
        elif entry.startswith("after_defib "):
            counts["redeployed_after_shock"]+=fields["deployed"]=="1"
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
    parser.add_argument("log",type=Path,nargs="?")
    parser.add_argument("--telemetry",type=Path,help="Round file or TelemetryTransactionLog folder")
    args=parser.parse_args()
    if args.telemetry:
        files=([args.telemetry] if args.telemetry.is_file()
               else sorted(args.telemetry.glob("TelemetryTransactionLog*.log")))
        if not files:
            parser.error("No round files found")
        events=Counter()
        for path in files:
            with path.open(encoding="utf-8-sig",errors="replace") as stream:
                events.update(telemetry(stream))
        print("files="+str(len(files)),*(f"{k}={events[k]}" for k in
              ("pairs","by_player","on_player","anonymous_pair")))
    if not args.log:
        if args.telemetry:
            raise SystemExit(0)
        parser.error("Provide a log or --telemetry")
    with args.log.open(encoding="utf-8",errors="replace") as stream:
        totals=report(stream)
    for group in ("sampled fire approach cover evade share multiple",
                  "legal_approach legal_cover legal_evade",
                  "contest hold withdraw stride dodge trigger",
                  "joined escort_changes down_samples safe_samples",
                  "paddle_lives smoke_lives gap_samples gap_dispatch risk_dispatch",
                  "rescue_jump rescue_smoke rescue_smoke_input smoke_used defib_draw within_6s rescue_exit exit_routes",
                  "bot_returns deploy_returns near_without_request same_without_request",
                  "same_with_input same_without_input same_full_hp",
                  "dispatch player_dispatch released player_released full_charge_commands same_near_return redeployed_after_shock"):
        print(" ".join(f"{k}={totals[k]}" for k in group.split()))
