"""Adversarial imitation on trajectories from a matched pair of local games.
The generator is the stochastic spatial policy, not an image generator.
Only trial-side decisions contribute policy gradients. No enemy features at inference."""
import csv,json,argparse,hashlib
from field15 import segment
from spatial import np,Path,predict,gradient,K,N,SIZE
from spatial_real import extract
from arena import write

def parse(folder,log):
    side=int((folder/'module/original-side.txt').read_text())
    with (folder/'matches/summary.csv').open(encoding='utf-8-sig') as f:row,=csv.DictReader(f)
    if side not in [1,2] or row['bots']!='64' or row['player_hit_events'] not in ('','0'):
        raise ValueError('not a private duel')
    with (folder/'matches'/('1-'+row['map']+'.csv')).open(encoding='utf-8-sig') as f:
        final=list(csv.DictReader(f))[-1]
    if (final['n1'],final['n2'])!=('32','32') or any(final[k]!=row[k] for k in ('map','sec','k1','k2','mode')):
        raise ValueError('unbalanced or incomplete match')
    with np.load(folder/'spatial.npz',allow_pickle=False) as snapshot:
        w=snapshot['w']
    cache=folder/'duel.npz'
    if cache.exists():
        with np.load(cache,allow_pickle=False) as ck:
            if not np.array_equal(w,ck['w']):raise ValueError('archived snapshot changed')
            x,info,keys,y,ref=[ck[k] for k in ('x','info','keys','y','ref')]
    else:
        block=segment(log,row)
        x,info,r,_=extract(block,w)
        keys=[];trajectories={};expert=[]
        for line in block.splitlines():
            if line[9:13]==b'spR ':
                fields=line[9:].split()
                if int(fields[-2])==0:keys.append(tuple(map(int,fields[1:3])))
            if line[9:14]!=b'duel ':continue
            f,i,team,original,*values=line[14:].split()
            key=int(f),int(i)
            v=np.array(values,'f')
            if (len(v)!=8 or not np.isfinite(v).all() or team not in (b'1',b'2')
                or original not in (b'0',b'1') or (int(team)==side)!=bool(int(original))):
                raise ValueError('corrupt trajectory')
            if int(original):expert.append(v)
            elif key in trajectories:raise ValueError('duplicate')
            else:trajectories[key]=v
        if sorted(keys)!=sorted(trajectories) or len(keys)!=len(x) or np.any(info[:,0]!=3-side):
            raise ValueError('side or record mismatch')
        keys=np.array(sorted(keys));y=np.stack([trajectories[tuple(k)] for k in keys])
        ref=np.stack(expert)
        np.testing.assert_allclose(y[:,4:6],r[:,2:4])
        np.savez_compressed(cache,x=x,info=info,keys=keys,y=y,ref=ref,w=w)
    def metrics(data):
        return dict(n=len(data),distance=float(data[:,0].mean()),stalled=float((data[:,0]<1).mean()),
                    contact=float(data[:,4].mean()),lost=float(data[:,5].mean()),flag=float(data[:,7].mean()))
    result=dict(map=row['map'],seconds=int(row['sec']),start=row['start'],side=3-side,
         policy=hashlib.sha256(w.tobytes()).hexdigest(),
         kills=int(row['k'+str(3-side)]),opponent=int(row['k'+str(side)]),
         player=metrics(y),reference=metrics(ref))
    write(folder/'opponent.json',result)
    return w,x,info,keys,y,ref,result

def represent(y):
    # No team, bot, map or chosen action ID. Distinguish executed transitions only.
    z=y[:,:7].copy()
    z[:,:4]/=np.array([22,22,22,5])
    z[:,3]=abs(z[:,3])
    return np.clip(z,-1,1)

def discriminate(player,ref,seed,old=None):
    rng=np.random.default_rng(seed)
    a,b=represent(player),represent(ref)
    scale=np.maximum(.15,np.vstack([a,b]).std(0))
    center=np.vstack([a,b]).mean(0)
    if old is None:
        u=rng.normal(0,.25,(8,16))
        v=rng.normal(0,.1,17)
    else:
        u,v,center,scale=[old[k].copy() for k in ['u','v','center','scale']]
    def cols(x):return np.column_stack([(x-center)/scale,np.ones(len(x))])
    def score(x):
        h=np.tanh(x@u);s=h@v[:-1]+v[-1]
        return h,1/(1+np.exp(-s))
    xs=cols(np.vstack([a,b]))
    for _ in range(80):
        idx=np.r_[rng.integers(0,len(a),128),len(a)+rng.integers(0,len(b),128)]
        x=xs[idx];h,p=score(x)
        error=((idx>=len(a))-p)/256
        du=x.T@(error[:,None]*v[:-1]*(1-h*h))
        dv=np.r_[h.T@error,error.sum()]
        u+=.08*(du-.003*u);v+=.08*(dv-.003*v)
    _,prob=score(xs)
    return dict(u=u,v=v,center=center,scale=scale),prob[:len(a)],prob[len(a):]

def update(w,x,info,adv):
    a=info[:,1].astype(int)
    rows=np.arange(len(a))
    p,_=predict(x,w)
    new=w.copy();kl=0
    for _ in range(12):
        q,_=predict(x,new)
        ratio=q[rows,a]/p[rows,a]
        valid=np.where(adv>0,ratio<1.18,ratio>.82)
        g=gradient(x,new,a,adv*valid*ratio,.006)
        proposal=new+.046*g/max(np.linalg.norm(g),.005)
        candidate,_=predict(x,proposal)
        delta=float((p*np.log(np.maximum(p,1e-8)/np.maximum(candidate,1e-8))).sum(1).mean())
        if not np.isfinite(delta) or delta>.014:break
        new=proposal;kl=delta
    final,_=predict(x,new)
    return new,dict(kl=kl,changed=int(sum(final.argmax(1)!=p.argmax(1))))

def train(log,folders,dest):
    data=[parse(folder,log) for folder in folders]
    w=data[0][0]
    if any(not np.array_equal(t[0],w) for t in data):raise ValueError('mixed generators')
    metrics=[t[-1] for t in data]
    if sorted(m['side'] for m in metrics)!=[1,2] or len({(m['map'],m['seconds']) for m in metrics})!=1:
        raise ValueError('need a mirrored pair')
    x,info,y,ref=[np.vstack([t[k] for t in data]) for k in [1,2,4,5]]
    # Do not train the imitation reward to reproduce dead ends in the reference.
    # Keep all windows in the separate, unfiltered evaluation.
    demos=ref[((ref[:,0]>=1)|(ref[:,4]>0))&(ref[:,5]==0)]
    if min(min(len(t[4]),len(t[5])) for t in data)<50 or len(demos)<80:
        # Completed matches are still useful for evaluation. Never generate
        # a checkpoint or let the next iteration use this undersized batch.
        report=dict(updated=False,reason='insufficient movement samples',matches=metrics,
                    player=len(y),reference=len(ref),eligible_demos=len(demos))
        dest.mkdir(parents=True,exist_ok=False)
        write(dest/'result.json',report)
        print(json.dumps(report))
        return
    with np.load(folders[0]/'spatial.npz',allow_pickle=False) as old:
        disc,p,q=discriminate(y,demos,981+len(y),old if 'u' in old else None)
    rewards=-np.log(np.maximum(1-p,.05))
    advantages=[];offset=0
    for _,_,_,keys,z,_,m in data:
        imitate=rewards[offset:offset+len(z)];offset+=len(z)
        # A small adversarial component, plus actual outcomes. Link only contiguous windows.
        a=.22*(imitate-imitate.mean())/max(.08,imitate.std())+.60*z[:,7]+.32*z[:,4]-.60*z[:,5]-.38*z[:,6]
        a-=.18*((z[:,0]<1)&(z[:,4]==0)&(z[:,7]<=0))
        carry={}
        for j in range(len(a)-1,-1,-1):
            f,i=keys[j]
            if not z[j,5] and i in carry and 360<=carry[i][0]-f<=435:a[j]+=.48*carry[i][1]
            carry[i]=f,a[j]
        advantages.append((a-a.mean())/max(.12,a.std())*(len(x)/2/len(a)))
    new,report=update(w,x,info,np.concatenate(advantages).astype('f'))
    report.update(updated=True,player=len(p),reference=len(ref),eligible_demos=len(q),p=float(p.mean()),q=float(q.mean()),matches=metrics)
    dest.mkdir(parents=True,exist_ok=False)
    np.savez(dest/'generator.npz',w=new,**disc)
    write(dest/'result.json',report)
    print(json.dumps(report))

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('log',type=Path);p.add_argument('dest',type=Path);p.add_argument('games',type=Path,nargs=2)
    args=p.parse_args()
    train(args.log,args.games,args.dest)
