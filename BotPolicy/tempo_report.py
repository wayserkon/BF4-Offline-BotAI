"""Aggregate opening and participation metrics. No player names in output."""
import argparse
from collections import deque
import csv
from pathlib import Path
import re
from statistics import median
import sys

def clock(line):
    h,m,s = map(int,line[:8].split(b':'))
    return 3600*h + 60*m + s

class Contacts:
    """Distinct opponents in the busiest rolling ten logged seconds."""
    def __init__(self):
        self.latest = {}
        self.peak = 0
        self.last = None
        self.gaps = []

    def see(self,second,opponent):
        self.latest[opponent] = second
        self.peak = max(self.peak,sum(0 <= second-t < 10 for t in self.latest.values()))
        if self.last is not None and second>self.last:
            self.gaps.append(second-self.last)
        self.last = second

class Round:
    def __init__(self,line):
        self.start = clock(line)
        self.fields = dict(start=line[:8].decode(),duration_s=0,first_body_s=None,
                           first_shot_s=None,spawns=0,refused=0,stuck=0,trapped=0,
                           shooters=0,first_bursts=0,close_median_ms=None,
                           max_burst_gap_s=None,empty_pickups=0,
                           player_hit_events=None,player_last_hits=None,
                           incoming_s=None,multi_incoming_s=None,peak_attackers=None,
                           player_peak_10s=None,player_median_gap_s=None,
                           bots_in_contact=None,bots_3plus_10s=None,bot_peak_10s=None,
                           down=0,noncombat=0,rescue_runs=0,at_body=0,unsafe=0,
                           released=None,same_body_returns=None,near_redeploys=None)
        self.player=Contacts()
        self.bots={}
        self.active = set()
        self.delays = []
        self.last_burst = None
        self.incoming = {}
        self.hits = self.last_hits = 0
        self.dispatch_log = self.moving_draw = False

    def update(self,line):
        if not re.match(rb'\d\d:\d\d:\d\d ',line):
            return
        f=self.fields
        elapsed=(clock(line)-self.start)%86400
        f['duration_s']=elapsed
        if b' -> requestSpawn ' in line:
            if re.search(rb'requestSpawn 1, soldier 0*[1-9a-fA-F]',line):
                if f['first_body_s'] is None:
                    f['first_body_s']=elapsed
                f['spawns']+=1
            elif b'requestSpawn 0,' in line:
                f['refused']+=1
        elif b'policy: trigger bot=' in line:
            match=re.search(rb'bot=(\d+).*?range=([\d.]+).*?delay_ms=(\d+)',line)
            if match:
                if f['first_shot_s'] is None:
                    f['first_shot_s']=elapsed
                if self.last_burst is not None:
                    f['max_burst_gap_s']=max(f['max_burst_gap_s'] or 0,elapsed-self.last_burst)
                self.last_burst=elapsed
                slot=int(match[1])
                self.active.add(slot)
                if b'vs_player=1' in line:
                    self.incoming.setdefault(elapsed,set()).add(slot)
                    self.player.see(elapsed,slot)
                target=re.search(rb' opponent=(-?\d+)',line)
                if target:
                    other=int(target[1])
                    self.bots.setdefault(slot,Contacts()).see(elapsed,other)
                    if other>=0:
                        self.bots.setdefault(other,Contacts()).see(elapsed,slot)
                    self.has_release_log()
                f['first_bursts']+=1
                if float(match[2])<15:
                    self.delays.append(int(match[3]))
        elif (hit:=re.search(rb'policy: player hit bot=(\d+)',line)):
            self.hits+=1
            self.player.see(elapsed,int(hit[1]))
        elif b'policy: player last_hit bot=' in line:
            self.last_hits+=1
        elif b'policy: noncombat removal ' in line:
            f['noncombat']+=1
        elif b'policy: rescue_dispatch ' in line:
            self.dispatch_log=True
            f['rescue_runs']+=1
        elif b'policy: defib_draw ' in line and b'distance=' in line:
            self.moving_draw=True
        elif b'policy: defib_release ' in line:
            self.has_release_log()
            # A moving draw can be several metres away. Count only
            # arrivals confirmed by the final reach check at release.
            if self.moving_draw:
                f['at_body']+=1
            f['released']+=1
        elif b'policy: after_defib ' in line:
            self.has_release_log()
            if b'deployed=1 near=1' in line:
                f['near_redeploys']+=1
            elif b'deployed=0 near=1 same=1' in line:
                frames=re.search(rb'elapsed=(\d+)',line)
                if frames and int(frames[1])<=60:
                    f['same_body_returns']+=1
        elif b' revive: ' in line:
            if b' is down at ' in line:
                f['down']+=1
            elif b' runs to revive ' in line and not self.dispatch_log:
                f['rescue_runs']+=1
            elif b'body, defib out' in line:
                f['at_body']+=1
            elif b' stops (unsafe' in line or b' stops (a close threat' in line:
                f['unsafe']+=1
        elif b'policy: empty taxi bot=' in line or b'nobody got in, another group' in line:
            f['empty_pickups']+=1
        elif b'still stuck after a jump' in line:
            f['stuck']+=1
        elif b'is trapped at' in line:
            f['trapped']+=1

    def has_release_log(self):
        if self.fields['released'] is None:
            self.fields.update(released=0,same_body_returns=0,near_redeploys=0)

    def report(self):
        self.fields['shooters']=len(self.active)
        if self.delays:
            self.fields['close_median_ms']=median(self.delays)
        # Omit player columns when there is no evidence of a human.
        if self.incoming or self.hits or self.last_hits:
            counts=[len(slots) for slots in self.incoming.values()]
            self.fields.update(player_hit_events=self.hits,player_last_hits=self.last_hits,
                               incoming_s=len(counts),multi_incoming_s=sum(n>=2 for n in counts),
                               peak_attackers=max(counts,default=0),player_peak_10s=self.player.peak,
                               player_median_gap_s=median(self.player.gaps) if self.player.gaps else None)
        if self.bots:
            peaks=[c.peak for c in self.bots.values()]
            self.fields.update(bots_in_contact=len(peaks),bots_3plus_10s=sum(n>=3 for n in peaks),
                               bot_peak_10s=max(peaks))
        return self.fields

def read_lines(path,offset):
    if offset>path.stat().st_size:
        with path.with_suffix('.old.log').open('rb') as old:
            old.seek(offset)
            yield from old
        offset=0
    with path.open('rb') as log:
        log.seek(offset)
        yield from log

def report(path,limit,seconds=None,offset=0):
    rounds=deque(maxlen=limit)
    active=None
    for line in read_lines(path,offset):
        if b'loader started (BF4' in line:
            active=None
        elif b'core: loaded generation' in line and re.match(rb'\d\d:\d\d:\d\d ',line):
            active=Round(line)
            rounds.append(active)
        elif active is not None and (not seconds or not re.match(rb'\d\d:\d\d:\d\d ',line)
                                     or (clock(line)-active.start)%86400<=seconds):
            active.update(line)
    if rounds:
        out=csv.DictWriter(sys.stdout,rounds[0].fields.keys(),lineterminator='\n')
        out.writeheader()
        out.writerows(r.report() for r in rounds)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('log',type=Path)
    parser.add_argument('--last',type=int,default=5)
    parser.add_argument('--seconds',type=int,help="Limit each round to this many seconds from load")
    parser.add_argument('--offset',type=int,default=0,help="Log size in bytes before the trial")
    args=parser.parse_args()
    report(args.log,args.last,args.seconds,args.offset)
