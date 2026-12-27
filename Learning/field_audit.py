"""Score frozen steering estimates on later Series runs without exporting logs."""
import argparse
import csv
import re
from pathlib import Path
import numpy as np
from train_field_returns import predict
from train_navigation import corner_weights


def parameters(folder):
    data=(folder/'field_returns.h').read_text(encoding='ascii')
    weights=[]
    for name,shape in zip('abcd',[(9,16),(16,),(16,1),(1,)]):
        raw=re.search(r'bpf_corner_'+name+r'\[\d+\]=\{([^}]+)\}',data)
        weights.append(np.fromstring(raw[1].replace('f',''),sep=',').reshape(shape))
    old=(folder/'navigation_weights.h').read_text(encoding='ascii')
    return corner_weights(old),weights


def gap_counts(text):
    """Match landing observations to the last takeoff by this slot in this round."""
    pending={}
    counts=dict(gap_attempts=0, observed=0, supported=0, previews=0,
                deep_attempts=0, deep_observed=0, deep_supported=0)
    for m in re.finditer(r'routes: (gap|landing) b=(\d+)([^\r\n]*)',text):
        fields=dict(re.findall(r'\b(\w+)=([01])\b',m[3]))
        if m[1]=='gap':
            pending[m[2]]=fields.get('deep')=='1'
            counts['gap_attempts']+=1
            counts['previews']+=fields.get('preview')=='1'
            counts['deep_attempts']+=pending[m[2]]
        elif m[2] in pending and 'supported' in fields:
            ok=fields['supported']=='1'
            counts['observed']+=1
            counts['supported']+=ok
            if pending.pop(m[2]):
                counts['deep_observed']+=1
                counts['deep_supported']+=ok
    return counts


def repeat_turns(text):
    """Count consecutive slot replans within 12 s, including midnight rollover."""
    last={}
    count=0
    for h,m,s,slot in re.findall(r'(\d+):(\d+):(\d+) motion: replan b=(\d+)',text):
        now=int(h)*3600+int(m)*60+int(s)
        if slot in last and (now-last[slot])%86400<=12:count+=1
        last[slot]=now
    return count


def wall_counts(text):
    """Track physical starts and returns separately from grid replans."""
    last={}
    repeats=starts=returns=0
    for h,m,s,event,slot,x,y,z,ok in re.findall(
            r'(\d+):(\d+):(\d+) wallpass: (start|end) b=(\d+) '
            r'(?:at=(-?\d+\.\d+),(-?\d+\.\d+),(-?\d+\.\d+)|reached=([01]))',text):
        now=int(h)*3600+int(m)*60+int(s)
        if event=='end':
            if slot in last and ok=='1':
                last[slot]=(*last[slot][:4],now)
            continue
        if not x:continue
        x,y,z=map(float,(x,y,z))
        if slot in last:
            t,a,b,c,end=last[slot]
            if abs(y-b)<1.5 and (x-a)**2+(z-c)**2<=16:
                repeats+=(now-t)%86400<=12
                returns+=end is not None and (now-end)%86400<=12
        last[slot]=now,x,y,z,None
        starts+=1
    checks=re.findall(r'wallpass: immobile b=(\d+) found=([01]) aim=\d+ wait=(\d+)',text)
    return dict(immobile_checks=len(checks),immobile_bots=len({slot for slot,_,_ in checks}),
                immobile_options=sum(int(ok) for _,ok,_ in checks),
                longest_immobile_frames=max((int(wait) for _,_,wait in checks),default=0),
                wall_starts=starts,wall_repeats_12s=repeats,
                wall_returns_12s=returns,
                wall_reached=len(re.findall(r'wallpass: end b=\d+ reached=1',text)),
                wall_aborted=len(re.findall(r'wallpass: end b=\d+ reached=0',text)),
                wall_searches=text.count('wallpass: search '),
                wall_solutions=len(re.findall(r'wallpass: search b=\d+ found=1',text)))


def steering_counts(text):
    """Compare the planned world-space lateral component with actual travel."""
    same=opposite=short=0
    for raw in re.findall(r'egress: axes ([^\r\n]+)',text):
        try:
            fx,fz,sx,sz,dx,dz=map(float,raw.split())
        except ValueError:
            continue
        if not np.isfinite(fx+fz+sx+sz+dx+dz) or dx*dx+dz*dz>6.25:continue
        norm=sx*sx+sz*sz
        if norm<.65**2:continue
        projection=(sx*dx+sz*dz)/norm**.5
        if projection>.1:same+=1
        elif projection<-.1:opposite+=1
        else:short+=1
    return dict(side_aligned=same,side_opposed=opposite,side_unclear=short)


def activity(text):
    """Keep attempts, independent object sightings and later outcomes distinct."""
    ends=re.findall(r'egress: end b=\d+ reached=([01]) advance=([\d.]+) dy=(-?[\d.]+)',text)
    used=re.findall(r'beacon: review b=\d+ before=(\d+) left=(-?\d+) used=(\d)',text)
    return dict(beacon_attempts=text.count('beacon: attempt '),
                beacon_observed=sum(int(b)>=0 for a,b,c in used),
                beacon_consumed=sum(0<=int(b)<int(a) and c=='1' for a,b,c in used),
                cache_attempts=text.count('field: cache '),
                ammo_seen=text.count('packs: an ammo box at '),
                medical_seen=text.count('packs: a medkit at '),
                local_matches=text.count('supply: nearby '),
                orbit_replans=text.count('motion: replan '),
                repeated_replans_12s=repeat_turns(text),
                anticipations=text.count('corner: anticipate '),
                forced_sides=text.count('still stuck after a jump'),
                lane_keep=text.count('lanes: choice=1 '),
                lane_divert=text.count('lanes: choice=2 '),
                lane_empty=len(re.findall(r'lanes: choice=2 [^\n]*empty=1 ',text)),
                lane_push=text.count('lanes: choice=3 '),
                openings=text.count('opening: active=1 '),
                two_turns=len(re.findall(r'egress: bend b=\d+ turns=2',text)),
                **steering_counts(text),
                **wall_counts(text),
                exit_starts=text.count('egress: start '),exit_ends=len(ends),
                exit_arrivals=sum(ok=='1' for ok,dist,dy in ends),
                exit_climbs=sum(float(dy)>=2.6 for ok,dist,dy in ends),
                exit_net_8m=sum(float(dist)>=8 for ok,dist,dy in ends))


def pursuit_counts(text):
    from train_pursuit import records,checkpoints
    runs=records(text)
    checked=checkpoints(text)
    out={'pursuit_samples':len(runs),'pursuit_checks':len(checked),
         'pursuit_cancelled':int((checked[:,0]==0).sum())}
    for key,subset in [('radar',runs[:,2]==1),('steps',runs[:,2]==2),('gun',runs[:,2]==3),
                       ('sight',runs[:,2]==4),('wounded',runs[:,20]>0)]:
        r=runs[subset]
        out[key+'_choices']=len(r)
        out[key+'_pursued']=int(r[:,3].sum())
        out[key+'_steered']=int((r[:,4]>0).sum())
    return out


def audit(text,models):
    rows=[]
    for line in text.splitlines():
        _,sep,data=line.partition('corner: sample ')
        if not sep:continue
        try:row=list(map(float,data.split()))
        except ValueError:continue
        if len(row)==10 and 0<=row[0]<=1 and row[1]==1 and all(abs(x)<=1 for x in row):
            rows.append(row)
    result={'samples':len(rows)}
    if rows:
        linear,net=models
        samples=np.array(rows)
        x,y=samples[:,1:],samples[:,0]
        for name,pred in [('ridge',x@linear),('network',predict(net,x))]:
            result[name+'_mse']=round(float(np.mean((pred-y)**2)),6)
    pairs=re.findall(r'formation: pair b=\d+ peer=\d+ join=1 priorSplit=1 from=([\d.]+) to=([\d.]+) move=([\d.]+)',text)
    result['rejoin']=len(pairs)
    result['closer_at_move']=sum(float(c)<float(a) for a,b,c in pairs)
    result['closer_later']=sum(float(b)<float(a) for a,b,c in pairs)
    result.update(gap_counts(text))
    result.update(activity(text))
    result.update(pursuit_counts(text))
    result['arrivals']=text.count('routes: arrival ')
    result['entrants']=len(set(re.findall(r'routes: enter b=(\d+)',text)))
    result['passed']=len(set(re.findall(r'routes: passage b=(\d+)',text)))
    result['bypasses']=text.count('routes: bypass ')
    probes=re.findall(r'routes: clearance b=\d+ side=(-?[\d.]+)',text)
    result['clearance_moves']=len(probes)
    result['side_moves']=sum(s not in ('0','0.00','-0.00') for s in probes)
    result['sidestep_events']=text.count('still stuck after a jump')
    result['trapped_events']=text.count('is trapped at')
    result['failed_routes']=text.count('route FAILED')
    for prefix in ('jobs: submitted=', 'planner: limit='):
        reports=[line for line in text.splitlines() if prefix in line]
        if reports:
            result.update({k:int(v) for k,v in re.findall(r'(\w+)=(\d+)',reports[-1])})
    return result


def read_rounds(log,summary):
    with log.open('rb') as stream, summary.open(encoding='utf-8-sig',newline='') as report:
        for row in csv.DictReader(report):
            start,end=int(row['offset']),int(row['end'])
            if not 0<=start<end<=log.stat().st_size:
                raise ValueError('Log range unavailable')
            stream.seek(start)
            text=stream.read(end-start).decode('utf8',errors='replace')
            if 'jobs: ready ' in text and 'jobs: ready '+row['map']+'_' not in text:
                raise ValueError('Trial map mismatch')
            yield row['map'],text


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('log',type=Path)
    cli.add_argument('summary',type=Path)
    cli.add_argument('--weights',type=Path,default=Path(__file__).resolve().parents[1]/'BotPolicy')
    args=cli.parse_args()
    models=parameters(args.weights)
    for level,lines in read_rounds(args.log,args.summary):
        print(level,audit(lines,models))
