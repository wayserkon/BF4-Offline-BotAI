"""Local, anonymous squad composition and support summary by completed trial."""
from collections import Counter
from pathlib import Path
from field15 import segment
import argparse,csv,re


def report(block):
    events=Counter()
    kits={}
    ready={}
    switched={}
    counts={}
    waits=[]
    for raw in block.splitlines():
        if b' staff: ' not in raw and b' assist: ' not in raw:continue
        line=raw[9:].decode('ascii')
        event=line.split()[1]
        row={x:int(y) for x,y in re.findall(r'(\w+)=(-?\d+)',line)}
        events[event]+=1
        if 'kind' in row:
            events[event+('_ammo' if row['kind']==1 else '_med')]+=1
            if event=='drop':waits.append(row['wait']/60)
        if event=='change':
            events['to_'+str(row['new'])]+=1
            switched[row['b']]=row['new']
            if row['new']==1 and row['armor']:events['armor_response']+=1
            if row['new']==2 and row['ammo']:events['ammo_response']+=1
        if event!='kit':continue
        key=row['b']
        if key in switched:
            if switched.pop(key)==row['role'] and row['verified']:events['verified_change']+=1
            else:events['failed_change']+=1
        if not row['verified']:events['bad_gear']+=1
        if row['pilot']:
            if row['role']!=1:events['wrong_pilot']+=1
            continue
        side=row['side']
        kits[key]=(side,row['role'])
        ready[key]=row['verified']
        pop=[0]*4
        for team,role in kits.values():
            if team==side:pop[role]+=1
        if sum(pop)==24:
            counts[side]=pop
            med=sum(ready[k] for k,(tm,role) in kits.items() if tm==side and role==0)
            events['defib_min_'+str(side)]=min(med,events.get('defib_min_'+str(side),24))
            events['smallest_role']=min(min(pop),events.get('smallest_role',24))
    return dict(sorted(events.items())),counts,[round(v,2) for v in waits]


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('log',type=Path)
    p.add_argument('folders',nargs='+',type=Path)
    args=p.parse_args()
    for folder in args.folders:
        with (folder/'summary.csv').open(encoding='utf-8-sig') as s:
            for row in csv.DictReader(s):
                print(row['map'],*report(segment(args.log,row)))
