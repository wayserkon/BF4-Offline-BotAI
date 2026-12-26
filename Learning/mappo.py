"""Shared masked PPO for asynchronous infantry pairs in local BF4 trials.

The central critic gets pre-decision team context, never future observations.
One update consumes one frozen behaviour policy. Only the local actor ships.
"""
import argparse
from dataclasses import dataclass
import hashlib
from pathlib import Path
import re
from network import np,softmax
from rollouts import check


@dataclass
class Batch:
    a:np.ndarray
    r:np.ndarray
    state:np.ndarray
    successor:np.ndarray
    paired:int
    weight:np.ndarray
    long:np.ndarray


def batch(a,r,horizon=None):
    check(a,r)
    from horizon import extra
    later=np.zeros(len(a)) if horizon is None else extra(horizon)
    if len(later)!=len(a):raise ValueError('Outcome count mismatch')
    key={(int(f),int(i)):k for k,(f,i) in enumerate(a[:,:2])}
    if len(key)!=len(a) or np.any(np.diff(a[:,0])<0):
        raise ValueError('Expected unique, time-sorted decisions')
    nxt=np.full(len(a),-1,int)
    shared=np.zeros((len(a),15))
    active={}
    paired=0
    for k,row in enumerate(a):
        f,i,b,t=map(int,row[:4])
        # An episode is a continuous assignment in one map and one life.
        j=key.get((f+24,i))
        if (j is not None and (a[j,2:4]==row[2:4]).all() and not r[k,7:].any()):
            nxt[k]=j
        # Only observations and actions already available before this step.
        mates=[v for (team,bot),v in active.items()
               if team==t and bot!=i and 0<f-a[v,0]<24]
        prev=active.get((t,b))
        shared[k,0]=min(1,row[26]/100)
        if prev in mates:
            paired+=1
            shared[k,1]=1
            shared[k,2+int(a[prev,6])]=1
            shared[k,5:9]=a[prev,[11,12,13,17]]
        if mates:
            shared[k,9]=len(mates)/30
            shared[k,10:13]=np.bincount(a[mates,6].astype(int),minlength=3)/len(mates)
            shared[k,13:15]=a[mates][:,[12,13]].mean(0)
        active[t,i]=k
    # Give both sides equal influence within a match, regardless of how
    # often each team had a valid opportunity to approach together.
    counts=np.bincount(a[:,3].astype(int),minlength=3)
    weight=1/counts[a[:,3].astype(int)]
    return Batch(a,r,np.column_stack([a[:,10:26],a[:,4],shared]),nxt,paired,weight/weight.sum(),later)


def load(paths,kind='train'):
    out=[]
    sources=set()
    modules=set()
    for path in paths:
        with np.load(path,allow_pickle=False) as data:
            digest=str(data['source'])
            if str(data['kind'])!=kind or digest in sources:
                raise ValueError('Wrong trial role or duplicate match')
            sources.add(digest)
            modules.add(str(data['module']))
            out.append(batch(data['a'],data['r'],data.get('horizon')))
    if not out or len(modules)!=1:
        raise ValueError('One behaviour build per batch')
    return out


def rewards(a,r):
    # Reward shared forward movement and mutual contact without exposing
    # a straggler. No kill target, per-action label, weapon or aim bonus.
    progress=np.clip(r[:,:2]/2.35,-1,1)
    gap0=a[:,22]*16
    gap=r[:,2]
    hp=r[:,3:5].sum(1)
    lost=r[:,7:9].sum(1)
    both=r[:,5]*r[:,6]
    cohesion=np.clip((np.maximum(0,gap0-7)-np.maximum(0,gap-7))/2.35,-1,1)
    crowded=np.maximum(0,1.35-gap)/1.35
    # If a partner is holding the angle, advancing under cover is useful too.
    cover=np.maximum(r[:,5]*progress[:,1],r[:,6]*progress[:,0]).clip(0,1)
    return (.40*progress.mean(1)+.26*progress.min(1)+.31*cohesion-.13*crowded
            +.27*cover+.14*both+.075*r[:,5:7].max(1)-1.25*hp-.5*lost)


def advantage(reward,nxt,value,gamma=.96,lam=.91):
    out=np.zeros(len(reward))
    for k in range(len(out)-1,-1,-1):
        j=nxt[k]
        out[k]=reward[k]-value[k]
        if j>=0:
            if j<=k or j>=len(out):raise ValueError('Invalid successor')
            out[k]+=gamma*(value[j]+lam*out[j])
    return out


def joint(batches):
    offsets=np.cumsum([0]+[len(b.a) for b in batches[:-1]])
    links=np.concatenate([np.where(b.successor>=0,b.successor+offset,-1)
                          for b,offset in zip(batches,offsets)])
    return Batch(*(np.vstack([getattr(b,key) for b in batches]) for key in ('a','r','state')),
                 links,sum(b.paired for b in batches),np.concatenate([b.weight for b in batches])/len(batches),
                 np.concatenate([b.long for b in batches]))


def critic(b):
    # Fixed nonlinear basis + fitted regularized central value function.
    # Monte Carlo returns are calculated within an assignment only.
    reward=rewards(b.a,b.r)+b.long
    returns=advantage(reward,b.successor,np.zeros(len(reward)),lam=1)
    s=b.state
    z=(s-s.mean(0))/np.maximum(.15,s.std(0))
    proj=np.random.default_rng(1801).normal(0,.22,(s.shape[1],48))
    phi=np.column_stack([np.ones(len(s)),z,np.tanh(z@proj)])
    design=phi.T*(b.weight*len(phi))
    w=np.linalg.solve(design@phi+16*np.eye(phi.shape[1]),design@returns)
    value=phi@w
    adv=advantage(reward,b.successor,value)
    adv-=b.weight@adv
    return adv/max(1e-6,np.sqrt(b.weight@(adv**2))),float(b.weight@((returns-value)**2))


def pace_params():
    path=Path(__file__).resolve().parents[1]/'BotPolicy'/'pace_weights.h'
    w=np.array(re.findall(r'(-?\d\.\d+e[+-]\d+)f',path.read_text(encoding='ascii')),dtype=float)
    if w.shape!=(387,):raise ValueError('Unexpected v1.5 network')
    return w


def features(a):
    return np.column_stack([a[:,10:26],np.ones(len(a))])


def logits(a,w):
    x=features(a)
    p=pace_params()
    q=np.maximum(0,x[:,:12]@p[:288].reshape(12,24)+p[288:312])@p[312:384].reshape(24,3)+p[384:]
    z=np.maximum(-2,3*(q-q.max(1,keepdims=True)))
    mask=a[:,4]==1
    z[mask & (q.argmax(1)==0),1]=0
    z[mask,0]=-1e9
    return z+np.clip(x@w,-2,2)


def divergence(p,q):
    return np.sum(p*np.log(np.maximum(p,1e-12)/np.maximum(q,1e-12)),axis=1).mean()


def policy_update(b,start):
    a=b.a
    x=features(a)
    old=a[:,7:10]
    if np.max(abs(softmax(logits(a,start))-old))>.002:
        raise ValueError('Probabilities do not match frozen behaviour model')
    adv,mse=critic(b)
    act=a[:,6].astype(int)
    ids=np.arange(len(a))
    oldlog=np.where(old>0,np.log(np.maximum(old,1e-12)),-1e9)
    # Centered features for the optimizer, converted back before export.
    transform=np.eye(17)
    transform[-1,:16]=-x[:,:16].mean(0)
    z=x@transform
    delta=np.zeros_like(start)
    m=np.zeros_like(start)
    v=np.zeros_like(start)
    accepted=start.copy()
    best=0.
    for step in range(1,31):
        p=softmax(oldlog+z@delta)
        ratio=p[ids,act]/old[ids,act]
        live=np.where(adv>0,ratio<1.18,ratio>.82)
        score=np.eye(3)[act]-p
        g=z.T@(score*(adv*ratio*live*b.weight)[:,None])-.002*delta
        m=.9*m+.1*g
        v=.999*v+.001*g*g
        delta+=.017*(m/(1-.9**step))/(np.sqrt(v/(1-.999**step))+1e-8)
        w=start+transform@delta
        if np.max(abs(x@w))>1.5:break
        p=softmax(oldlog+x@(w-start))
        if divergence(old,p)>.018:break
        ratio=p[ids,act]/old[ids,act]
        objective=b.weight@np.minimum(adv*ratio,adv*ratio.clip(.82,1.18))
        if objective>best:
            best=objective
            accepted=w.copy()
    if best<=0:raise ValueError('No valid update within trust region')
    new=softmax(oldlog+x@(accepted-start))
    print('critic mse',round(mse,6),'surrogate',round(best,6),
          'KL',round(divergence(old,new),6),'greedy mix',np.bincount(new.argmax(1),minlength=3),
          'changes',np.count_nonzero(new.argmax(1)!=a[:,5]))
    return accepted


def read_actor(path):
    path=Path(path)
    if path.suffix=='.h':
        # Parse the saved numbers only. Never include arbitrary input in a build.
        raw=path.read_text(encoding='ascii')
        w=np.asarray(re.findall(r'(-?\d\.\d+e[+-]\d+)f',raw),dtype=float).reshape(17,3)
    else:
        w=np.load(path,allow_pickle=False)
    if w.shape!=(17,3) or not np.isfinite(w).all() or abs(w).max()>3:
        raise ValueError('Invalid actor')
    return w


def export(w,dest):
    if w.shape!=(17,3) or not np.isfinite(w).all() or abs(w).max()>3:
        raise ValueError('Invalid actor')
    rows=[','.join('%.9ef'%v for v in row)+',' for row in w]
    dest.write_text('/* Shared residual trained by Learning/mappo.py */\n'
        'static const float bf_residual[51]={\n'+'\n'.join(rows)+'\n};\n',encoding='ascii')


def describe(b):
    print('decisions',len(b.a),'agents',len(np.unique(b.a[:,1])),'teams',np.bincount(b.a[:,3].astype(int))[1:],
          'links',sum(b.successor>=0),'teammate policies',b.paired,
          'pair return/step',round(rewards(b.a,b.r).mean(),5),'long bonus/step',round(b.long.mean(),5),
          'moves',np.bincount(b.a[:,6].astype(int),minlength=3),
          'outcomes',b.r.mean(0).round(3))


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('folder',type=Path)
    p.add_argument('--start',type=Path)
    p.add_argument('--output',type=Path)
    args=p.parse_args()
    kind='train' if args.output else 'eval'
    paths=sorted(args.folder.glob(kind+'-*.npz'))
    batches=load(paths,kind)
    for path,b in zip(paths,batches):
        print(path.name,hashlib.sha256(path.read_bytes()).hexdigest()[:12])
        describe(b)
    if args.output:
        b=joint(batches)
        if (len(b.a)<300 or not b.paired or not (b.successor>=0).any() or
            any(min(np.count_nonzero(v.a[:,3]==t) for t in (1,2))<25 for v in batches)):
            raise ValueError('Need multi-agent sequences')
        start=read_actor(args.start) if args.start else np.zeros((17,3))
        w=policy_update(b,start)
        export(w,args.output)
        np.save(args.output.with_suffix('.npy'),w,allow_pickle=False)
