"""Offline diagnostic for six-second engagement outcomes. No live input."""
from bisect import bisect_right
from collections import deque
from pathlib import Path
import sys,csv,re
from horizon import scoreboard,np
from field15 import segment


def rosterkey(name):
    k=2166136261
    for ch in name:k=((k^ch)*16777619)&0xffffffff
    return k


def millis(line):
    return sum(int(x)*w for x,w in zip(line[:8].split(b':'),(3600000,60000,1000)))


def samples(data,scores):
    names={int(i):rosterkey(n) for i,n in re.findall(rb"addp: bot (\d+) '(\[BOT\] [^']+)' = engine pseudo",data)}
    lines=data.splitlines()
    offsets=[int(s.split()[5])-millis(s)-500 for s in lines if b' coopD ' in s]
    if not offsets:return []
    offset=np.median(offsets)
    # The scoreboard can post a death after the soldier's down window.
    # Use disappearance time from the rescue tracker for the survival label.
    downs={}
    for s in lines:
        hit=re.search(rb'revive: (\[BOT\] .+?) is down at ',s)
        if hit:downs.setdefault(rosterkey(hit[1]),[]).append(millis(s))
    clocks={k:[s[0] for s in a] for k,a in scores.items()}
    fights=deque()
    last={};duel={};hits={}
    rows=[]
    for line in lines:
        if b'policy: ' not in line:continue
        if b'policy: dodge bot=' in line:
            hits[int(line.split(b'bot=')[1].split()[0])]=millis(line)
        if b'policy: duel bot=' in line:
            fields=dict(re.findall(rb'(\w+)=(\d+)',line))
            duel[int(fields[b'bot'])]=(millis(line),int(fields[b'support']),int(fields[b'lane']))
        if b'policy: trigger bot=' not in line:continue
        key=dict(re.findall(rb'(\w+)=([-\d.]+)',line))
        i=int(key[b'bot']);j=int(key[b'opponent'])
        if j<0 or i not in names or j not in names or names[i] not in scores:continue
        time=millis(line)
        while fights and time-fights[0][0]>5000:fights.popleft()
        previous=[(a,b) for t,a,b in fights if t<time]
        fights.append((time,i,j))
        if time-last.get(i,-10000)<7000:continue
        k=names[i];ticks=clocks[k]
        idx=bisect_right(ticks,time+offset)-1
        end=bisect_right(ticks,time+offset+6000)-1
        if idx<0 or end<=idx or abs(ticks[end]-ticks[idx]-6000)>1500:continue
        start,finish=scores[k][idx],scores[k][end]
        if finish[2]<start[2] or finish[3]<start[3]:continue
        last[i]=time
        dt,local,lane=duel.get(i,(-20000,0,0))
        known=time-dt<=2500
        x=[min(float(key[b'range']),80)/80,
           min(4,len(set(a for a,b in previous if b==i)))/4,
           min(4,len(set(a for a,b in previous if b==j and a!=i)))/4,
           sum(a==i and b==j for a,b in previous)/4,
           float(time-hits.get(i,-10000)<=3000),float(known),min(6,local)/6 if known else 0,
           min(4,lane)/4 if known else 0,*[int(key[b'kit'])==v for v in range(4)]]
        live=not any(time<=stamp<=time+6000 for stamp in downs.get(k,()))
        opponent_down=any(time<=stamp<=time+6000 for stamp in downs.get(names[j],()))
        rows.append((x,int(live and opponent_down),int(not live),int(live and finish[2]>start[2])))
    return rows


def matches(log,folder):
    with (folder/'summary.csv').open(encoding='utf-8-sig') as src:
        for i,row in enumerate(csv.DictReader(src),1):
            file=folder/f"{i}-{row['map']}.scores"
            yield row['map'],samples(segment(log,row),scoreboard(file))


def fit(rows):
    x=np.array([r[0] for r in rows])
    y=np.array([r[1:] for r in rows])
    x=np.column_stack([np.ones(len(rows)),x])
    w=np.zeros((x.shape[1],y.shape[1]))
    for j in range(y.shape[1]):
        reg=np.eye(len(w))*3;reg[0,0]=0
        for _ in range(15):
            p=1/(1+np.exp(-x@w[:,j]))
            h=x.T@(x*(p*(1-p))[:,None])+reg
            w[:,j]-=np.linalg.solve(h,x.T@(p-y[:,j])+reg@w[:,j])
    return w,y.mean(0)


def evaluate(rows,w,prior):
    x=np.column_stack([np.ones(len(rows)),np.array([r[0] for r in rows])])
    y=np.array([r[1:] for r in rows])
    p=1/(1+np.exp(-x@w))
    print('n',len(rows),'outcomes',y.sum(0),'Brier',np.mean((p-y)**2,0).round(5),
          'constant',np.mean((prior-y)**2,0).round(5))
    for key,ix in zip(('lower','middle','upper'),np.array_split(np.argsort(p[:,0]-p[:,1]),3)):
        print(key,len(ix),'observed',y[ix].mean(0).round(3),'estimates',p[ix].mean(0).round(3))


if __name__=='__main__':
    log,root=map(Path,sys.argv[1:3])
    train=[r for f in ('learn1','learn2') for _,v in matches(log,root/f/'matches') for r in v]
    valid=[r for f in sys.argv[3:] for _,v in matches(log,root/f/'matches') for r in v]
    w,prior=fit(train)
    print('training',len(train),'baseline',prior.round(4))
    evaluate(valid,w,prior)
