"""Learn the incremental value of following a cue and of staying in a chase."""
import argparse
import os
from pathlib import Path
import re
os.environ['OPENBLAS_NUM_THREADS']='1'
import numpy as np


def records(text):
    rows=[]
    for raw in re.findall(r'pursuit: sample ([^\r\n]+)',text):
        try:
            row=list(map(float,raw.split()))
        except ValueError:
            continue
        if len(row)!=22 or not np.isfinite(row).all():continue
        at,slot,kind,go,used,p,value,*x=row
        if not 0<=slot<128 or not 0<at or kind not in (1,2,3,4):continue
        if go not in (0,1) or not .09<p<.93 or not -2.1<=value<=1.1:continue
        if x[0]!=1 or sum(x[1:5])!=1 or x[int(kind)]!=1 or (kind!=4 and x[13]):continue
        if max(map(abs,x))>1.01 or used<0 or (not go and used):continue
        rows.append(row)
    return np.array(rows,dtype=float).reshape(-1,22)


def continuation(seed,n):
    """Paired synthetic firefights, time until contact already included in weakness.
    Projected enemy health, friendly health, fire and reinforcements are uncertain."""
    rng=np.random.default_rng(seed)
    weak,hp,backup,fire,eta,stall,aid,pressure,allies,ammo=rng.random((10,n))
    weak*=rng.random(n)<.5
    hp=.12+.88*hp
    x=np.stack([np.ones(n),weak,hp,backup,fire,eta,stall,aid,pressure,allies,ammo],1)
    # Hazard while closing, then competing times to incapacitation.
    travel=.35+3.4*eta+1.4*stall
    intercept=rng.exponential(1/(.025+.15*fire+.11*backup),n)<travel
    enemy=np.clip(1-weak+rng.normal(0,.11,n),.06,1)
    our_dps=rng.lognormal(0,.42,n)*(.68+.50*ammo+.31*allies)
    their_dps=rng.lognormal(0,.42,n)*(.86+.48*backup+.34*fire-.32*pressure)
    win=(enemy/our_dps < hp/their_dps) & ~intercept
    contact=rng.random(n)<np.exp(-travel*(.06+.09*stall))
    value=np.where(contact,np.where(win,1.1,-.74),-.14)-.035*travel
    return x,value


def prior():
    x,y=continuation(715,75000)
    w=np.linalg.solve(x.T@x+12*np.eye(x.shape[1]),x.T@y)
    xv,yv=continuation(5173,15000)
    mse=np.mean((xv@w-yv)**2)
    baseline=np.mean((y.mean()-yv)**2)
    if not mse<baseline or not (w[1]>0 and w[3]<0 and w[4]<0):raise ValueError('Invalid simulation')
    print('simulated continuation MSE',round(mse,4),'constant',round(baseline,4))
    # Aid is already accounted for by estimated HP at contact.
    w[7]=min(w[7],0.)
    return w


def fit(rows,cont):
    # Center the treatment on its logged sampling probability. Keep interrupted
    # orders in the assigned arm, avoiding a bias towards successful chases.
    x=rows[:,7:]
    a=rows[:,3:4]-rows[:,5:6]
    design=np.column_stack((x,x*a))
    ref=np.zeros(30)
    ref[15+13]=cont[1]*.55
    ref[15+6]=cont[2]*.28
    ref[15+7]=cont[10]*.3
    ref[15+5]=cont[5]*.35
    ref[15+10]=-.18
    ref[15+11]=.12
    penalty=np.full(30,12.)
    penalty[:15]=3
    normal=design.T@design+np.diag(penalty)
    theta=np.linalg.solve(normal,design.T@rows[:,6]+penalty*ref)
    # Preserve a positive effect of visible wounds at fixed tactical risk.
    theta[28]=max(.04,theta[28])
    return theta


def checkpoints(text):
    outcomes={(int(r[0]),int(r[1])):r for r in records(text)}
    seen=set()
    rows=[]
    for m in re.finditer(r'pursuit: check b=(\d+) [^\n]*?cancel=([\d.]+) stop=([01]) at=(\d+) state ([^\r\n]+)',text):
        key=int(m[4]),int(m[1])
        if key in seen or key not in outcomes or not outcomes[key][3]:continue
        try:x=[1.]+list(map(float,m[5].split()))
        except ValueError:continue
        if len(x)!=11 or not np.isfinite(x).all() or min(x)<0 or max(x)>1:continue
        if not .01<float(m[2])<.99:continue
        seen.add(key)
        rows.append([1-int(m[3]),1-float(m[2]),outcomes[key][6],*x])
    return np.array(rows,dtype=float).reshape(-1,14)


def adjust(cont,checks):
    if len(checks)<40 or min(sum(checks[:,0]==a) for a in (0,1))<5:return cont
    x=checks[:,3:]
    action=checks[:,0:1]-checks[:,1:2]
    design=np.column_stack((x,x*action))
    ref=np.r_[np.zeros(11),cont]
    penalty=np.r_[np.full(11,4.),np.full(11,32.)]
    w=np.linalg.solve(design.T@design+np.diag(penalty),design.T@checks[:,2]+ref*penalty)[11:]
    w[[1,2,8]]=np.maximum(w[[1,2,8]],.02)
    w[[3,4,5,6,7]]=np.minimum(w[[3,4,5,6,7]],0.)
    print('adapted continuation',len(x),'cancelled',sum(checks[:,0]==0))
    return w


def train(groups,output,checks=()):
    cont=prior()
    groups=[r for r in groups if len(r)]
    if not groups:raise ValueError('No pursuit samples')
    allrows=np.vstack(groups)
    if len(allrows)<60 or min(sum(allrows[:,3]==a) for a in (0,1))<12:
        raise ValueError('Need more randomized pursuit observations')
    if len(groups)>1:
        valid=groups[-1]
        w=fit(np.vstack(groups[:-1]),cont)
        x=valid[:,7:]
        pred=x@w[:15]+(x@w[15:])*(valid[:,3]-valid[:,5])
        print('last round',len(valid),'MSE',round(np.mean((pred-valid[:,6])**2),5),
              'no treatment term',round(np.mean((x@w[:15]-valid[:,6])**2),5))
    for kind in range(1,5):
        r=allrows[allrows[:,2]==kind]
        print('cue',kind,'n',len(r),'chase',sum(r[:,3]>0),'steered',sum(r[:,4]>0),'wounded',sum(r[:,20]>0))
    if len(checks):cont=adjust(cont,checks)
    onset=fit(allrows,cont)[15:]
    if not np.isfinite(onset).all():raise ValueError('Nonfinite weights')
    lines=['/* Generated by Learning/train_pursuit.py */']
    for key,w in [('weights',onset),('continue',cont)]:
        lines.append(f'static const float bpu_{key}[{len(w)}]={{'+','.join(f'{v:.9e}f' for v in w)+'};')
    output.write_text('\n'.join(lines)+'\n',encoding='ascii')


if __name__=='__main__':
    from field_audit import read_rounds
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('log',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('summary',type=Path,nargs='+')
    args=p.parse_args()
    rounds=[text for csv in args.summary for _,text in read_rounds(args.log,csv)]
    train([records(t) for t in rounds],args.output,np.vstack([checkpoints(t) for t in rounds]))
