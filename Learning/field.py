"""Measure how often each bot has several opponents, by individual match."""
import argparse
import csv
from collections import Counter, defaultdict
from pathlib import Path
import re
import statistics
import sys

def stamp(line):
    return sum(v*int(o) for v,o in zip((3600,60,1),line[:8].split(b':')))

def analyze(file,match):
    offset=int(match['offset'])
    end=int(match['end'])
    if end<offset:
        with Path(file.name).with_suffix('.old.log').open('rb') as old:
            old.seek(offset)
            file.seek(0)
            data=old.read()+file.read(end)
    else:
        file.seek(offset)
        data=file.read(end-offset)
        if b'core: loaded generation' not in data or data.rsplit(b'core: loaded generation',1)[0][-9:-1]!=match['start'].encode():
            with Path(file.name).with_suffix('.old.log').open('rb') as old:
                old.seek(offset)
                data=old.read(end-offset)
    blocks=data.rsplit(b'core: loaded generation',1)
    if len(blocks)!=2 or blocks[0][-9:-1].decode()!=match['start']:
        raise ValueError('Log segment missing or rotated')
    zero=stamp(blocks[0][-9:])
    # Compare equal elapsed time *after* roster-ready. Always keep
    # seconds with no contact, including delays before first deployment.
    seconds=int(match['sec'])
    shift=int(match['duration_s'])-seconds
    events=defaultdict(set)
    total=Counter()
    stalls=Counter()
    for line in blocks[1].splitlines():
        if not re.match(rb'\d\d:\d\d:\d\d ',line):
            continue
        t=(stamp(line)-zero)%86400-shift
        if not 0<=t<=seconds:
            continue
        if b'policy: trigger bot=' in line:
            event=re.search(rb'bot=(\d+) .*? opponent=(\d+)',line)
            if event:
                a,b=map(int,event.groups())
                if a!=b:
                    events[a,t].add(b)
                    events[b,t].add(a)
        elif b'policy: detour end' in line:
            moved=float(line.split(b'moved=')[1])
            total['cleared']+=moved>=2
            total['finished']+=1
        elif b'policy: detour start' in line:
            total['started']+=1
        elif b'policy: duel bot=' in line:
            move=int(line.split(b'move=')[1].split()[0])
            total[f'action{move}']+=1
        elif b'route FAILED' in line:
            total['failed']+=1
        elif b' is trapped at ' in line:
            coord=re.search(rb'at \(([-.\d]+), ([-.\d]+), ([-.\d]+)\)',line)
            if coord:
                stalls[tuple(round(float(x)/5)*5 for x in coord.groups())]+=1
        elif b' stops (' in line and b'revive: ' in line:
            total['aborted']+=1
            if b'insufficient charge time' in line or b'too late' in line:
                total['late']+=1
            if b'no return after defib' in line:
                total['no_return']+=1
    # Non-overlapping windows prevent one repeated engagement from
    # dominating the entire histogram. Ignore incomplete last window.
    hist=Counter()
    totals=[]
    windows=seconds//10
    bots=int(match.get('bots',60))
    for bot in range(bots):
        by_window=[set() for _ in range(windows)]
        for t in range(windows*10):
            if (bot,t) in events:
                by_window[t//10].update(events[bot,t])
        sizes=list(map(len,by_window))
        hist.update(sizes)
        totals.append(sum(sizes))
    totals.sort()
    samples=sum(hist.values())
    out=dict(map=match['map'],seconds=seconds,
             active_windows_pct=round(100*(1-hist[0]/samples),2),
             multi_pct=round(100*sum(v for k,v in hist.items() if k>=3)/samples,2),
             per_min=round(statistics.mean(totals)*6/windows,2),
             median_per_min=round(statistics.median(totals)*6/windows,2),
             top10_per_min=round(statistics.mean(totals[-max(1,bots//10):])*6/windows,2))
    for key in ('started','finished','cleared','failed','late','no_return','action0','action1','action2','action3'):
        out[key]=total[key]
    out['hotspot']=str(stalls.most_common(1)[0] if stalls else '')
    for key in ('first_shot_s','trapped','rescue_runs','at_body','released','same_body_returns','near_redeploys','bad'):
        out[key]=match[key]
    return out

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('log',type=Path)
    p.add_argument('folders',type=Path,nargs='+')
    p.add_argument('--cache',action='store_true',help='Save aggregate rows in immutable trial folders')
    args=p.parse_args()
    writer=None
    with args.log.open('rb') as file:
        for directory in args.folders:
            cache=directory/'field.csv'
            previous=[]
            if cache.exists():
                with cache.open(encoding='utf-8-sig') as existing:
                    previous=list(csv.DictReader(existing))
            with (directory/'summary.csv').open(encoding='utf-8-sig') as summary:
                for idx,match in enumerate(csv.DictReader(summary)):
                    row=previous[idx] if idx<len(previous) else {'series':directory.name,**analyze(file,match)}
                    if args.cache and idx>=len(previous):
                        with cache.open('a',newline='',encoding='ascii') as output:
                            saved=csv.DictWriter(output,row.keys(),lineterminator='\n')
                            if idx==0:
                                saved.writeheader()
                            saved.writerow(row)
                    if not writer:
                        writer=csv.DictWriter(sys.stdout,row.keys(),lineterminator='\n')
                        writer.writeheader()
                    writer.writerow(row)

if __name__=='__main__':
    main()
