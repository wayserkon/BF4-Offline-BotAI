"""Score frozen steering estimates on later Series runs without exporting logs."""
import argparse
import csv
import re
from pathlib import Path
import numpy as np
from train_field_returns import predict


def parameters(folder):
    data=(folder/'field_returns.h').read_text(encoding='ascii')
    weights=[]
    for name,shape in zip('abcd',[(9,16),(16,),(16,1),(1,)]):
        raw=re.search(r'bpf_corner_'+name+r'\[\d+\]=\{([^}]+)\}',data)
        weights.append(np.fromstring(raw[1].replace('f',''),sep=',').reshape(shape))
    old=(folder/'navigation_weights.h').read_text(encoding='ascii')
    linear=np.fromstring(re.findall(r'\.weights=\{([^}]+)\}',old)[2],sep=',')
    return linear,weights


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
