"""Six-second pair outcomes plus bounded, friendly-only kill opportunity credit."""
from collections import defaultdict
import csv
from network import np

# All timestamps use the same local Windows millisecond clock.
def scoreboard(path):
    ticks=defaultdict(list)
    with path.open(encoding='utf-8-sig') as source:
        for row in csv.reader(source):
            t,k,team,kills,deaths=map(int,row)
            if not k or team not in (1,2) or min(kills,deaths)<0:raise ValueError('Score format')
            hist=ticks[k]
            if hist and (hist[-1][0]>=t or hist[-1][1]!=team):
                raise ValueError('Non-monotone or ambiguous bot score')
            hist.append((t,team,kills,deaths))
    return ticks


def events(hist):
    out=[]
    for (a,_,n,d),(b,_,m,e) in zip(hist,hist[1:]):
        if b-a>2400 or m<n or d!=e:
            out=[]
            continue
        if m>n:out.extend([b]*(m-n))
        out=[v for v in out if b-v<=20000]
        if m>n:yield a,b,len(out)


def opportunities(hist):
    # Someone who helped initiate a burst can leave the area before its
    # last kill. Look ahead for the strongest same-life 20s window which
    # still contains this kill. The rollout state never sees these labels.
    for left,right,streak in events(hist):
        peak=streak
        idx=next(j for j,s in enumerate(hist) if s[0]==right)
        prev=hist[idx]
        window=[t for t in hist[:idx+1] if t[0]>=right-20000]
        times=[]
        for a,b in zip(reversed(window[:-1]),reversed(window[1:])):
            if b[3]!=a[3] or b[0]-a[0]>2400 or b[2]<a[2]:break
            times.extend([b[0]]*(b[2]-a[2]))
        for row in hist[idx+1:]:
            if row[0]-right>20000 or row[0]-prev[0]>2400 or row[3]!=prev[3] or row[2]<prev[2]:break
            times.extend([row[0]]*(row[2]-prev[2]))
            peak=max(peak,sum(row[0]-t<=20000 for t in times))
            prev=row
        yield left,right,peak


def delayed(block,a,path):
    scores=scoreboard(path)
    index={(int(row[0]),int(row[1])):j for j,row in enumerate(a)}
    features=np.zeros((len(a),10))
    eligible=defaultdict(list)
    ids=set()
    # Columns: observed, both survival bits, both contacts, forwards,
    # final separation, proxy credit, other teammate credit.
    for line in block.splitlines():
        if b' coopD ' not in line:continue
        cols=line.split(b' coopD ',1)[1].split()
        f,i,start,end,selfkey,buddy,proxy,slot,near,alive,seen,cover=map(int,cols[:12])
        j=index.get((f,i))
        if j is None:continue
        if features[j,0] or not (0<end-start<15000) or alive not in range(4):
            raise ValueError('Duplicate or invalid horizon')
        ids.add((slot,proxy))
        team=int(a[j,3])
        if selfkey==buddy or any(k not in scores or scores[k][0][1]!=team for k in (selfkey,buddy)):
            raise ValueError('Decision bot / scoreboard mismatch')
        features[j,:8]=[1,alive&1,alive>>1,seen,cover,*map(float,cols[12:])]
        if not alive&1:continue
        # Credit the teammate, never an opponent or the shooter itself.
        if near and proxy!=selfkey and scores[proxy][0][1]==team:
            eligible[proxy].append((j,start,end,8))
        # Auxiliary examples: each actual teammate can play the focal role
        # in hindsight. Never credit the same proxy twice.
        if buddy!=proxy and alive&2:
            eligible[buddy].append((j,start,end,9))
    if len(ids)!=1 or not np.isfinite(features).all():
        raise ValueError('Missing or inconsistent proxy record')
    slot,proxy=ids.pop()
    if not scores.get(proxy):raise ValueError('Missing designated proxy')
    count=[0,0];multi=[0,0]
    for key,choices in eligible.items():
        for left,right,streak in opportunities(scores[key]):
            # Only credit changes whose entire scoreboard sampling interval
            # falls inside the decision horizon. Share overlapping credit.
            valid=[(j,c) for j,start,end,c in choices if start<=left and right<=end]
            if not valid:continue
            col=valid[0][1]
            count[col-8]+=1;multi[col-8]+=streak>=2
            bonus=(.06 if streak==1 else .34 if streak==2 else .55)*(1 if col==8 else .35)
            for j,c in valid:features[j,c]+=bonus/len(valid)
    peak=max((streak for _,_,streak in events(scores[proxy])),default=0)
    stats=np.array([slot,scores[proxy][-1][2],scores[proxy][-1][3],peak,*count,*multi])
    print('proxy slot/kills/deaths/peak20, score intervals credited proxy/aux, multi',stats,
          '6s coverage',int(features[:,0].sum()),'/',len(a))
    return features,stats


def extra(x):
    if x.ndim!=2 or x.shape[1]!=10 or not np.isfinite(x).all():raise ValueError('Invalid long rewards')
    ok,alive,mate,seen,cover,gain,ally,gap,focus,aux=x.T
    # A team that still has both soldiers in contact or advancing at 6s
    # gets credit even if the controller already handed off to combat.
    progress=np.clip(np.minimum(gain,ally)/10,-1,1)
    together=(gap>=1)&(gap<=12)
    effort=(.17*progress+.1*together*(seen+cover>0)+.09*seen*cover)*alive*mate
    return ok*(effort-.32*(1-alive)-.22*(1-mate)+np.clip(focus+aux,0,.55))
