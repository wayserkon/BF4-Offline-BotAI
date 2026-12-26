"""Spatial self-play. The policy is shared across points, players, teams and maps."""
from network import np,softmax
from pathlib import Path
import argparse,json

N,H,K=16,24,12
SIZE=N*H+H+H
def init():
    rng=np.random.default_rng(7541)
    return np.r_[rng.normal(0,.32,N*H),np.zeros(H),rng.normal(0,.06,H)].astype('f')

def predict(x,w):
    h=np.tanh(x@w[:N*H].reshape(N,H)+w[N*H:-H])
    return softmax(h@w[-H:]),h

def gradient(x,w,a,adv,entropy=.018):
    p,h=predict(x,w)
    log=np.log(np.maximum(p,1e-8))
    dz=(np.eye(x.shape[1],dtype='f')[a]-p)*adv[:,None]-entropy*p*(log-(log*p).sum(1,keepdims=True))
    dt=((1-h*h)*dz[:,:,None]*w[-H:]).reshape(-1,H)
    return np.concatenate([(x.reshape(-1,N).T@dt).ravel(),dt.sum(0),h.reshape(-1,H).T@dz.ravel()])/len(x)

def episode(w,foe,seed,batch=160):
    rng=np.random.default_rng(seed)
    def rand(*s):return rng.random((batch,)+s,dtype='f')
    def norm(x):return np.sqrt(np.sum(x*x,-1))
    side=np.array([1,1,1,-1,-1,-1],'f')
    pos=(rand(6,2)-.5)*28
    pos[:,:,0]-=side*(10+rand(6)*23)
    flags=(rand(2,2)-.5)*40
    hp=.5+.5*rand(6)
    height=rand(6)*3
    control=2*rand(2)-1
    exposure=rand(6)
    teammate=np.array([1,2,0,4,5,3])
    enemy=np.array([[3,4,5]]*3+[[0,1,2]]*3)
    ii=np.arange(batch)[:,None];jj=np.arange(6)[None,:]
    memory=[];events=[]
    for t in range(6):
        # A random reachable neighbourhood, including the current node.
        angle=rand(6,K)*6.283185
        cost=np.sqrt(rand(6,K))*19
        cost[:,:,0]=0
        q=pos[:,:,None,:]+np.stack([np.cos(angle),np.sin(angle)],-1)*cost[:,:,:,None]*(.65+.35*rand(6,K,1))
        rise=(rand(6,K)-.5)*np.minimum(9,cost*.6)*(rand(6,K)<.24)
        openness=rand(6,K);openness[:,:,0]=exposure
        d=norm(pos[:,:,None,:]-flags[:,None,:,:])
        closest=d.argmin(2);other=1-closest
        current=d[ii,jj,closest]
        dest=norm(q-flags[ii,closest][:,:,None,:])
        second=norm(q-flags[ii,other][:,:,None,:])
        allies=pos[:,teammate]
        gap=norm(allies-pos)
        vis=norm(pos[:,:,None,:]-pos[:,enemy])
        target=enemy[jj,vis.argmin(2)]
        seen=(vis.min(2)<38)&(rand(6)<.72)&(hp[ii,target]>0)
        report=pos[ii,target]+(rand(6,2)-.5)*7
        pressure=norm(pos-report)
        count=((d<13)&(hp[:,:,None]>0)).reshape(batch,2,3,2).sum(2)
        near=count[ii,(jj//3),closest]
        x=np.zeros((batch,6,K,N),'f')
        x[:,:,:,0]=(current[:,:,None]-dest)/20
        x[:,:,:,1]=(d[ii,jj,other][:,:,None]-second)/20
        x[:,:,:,2]=np.minimum(dest/48,1)
        x[:,:,:,3]=np.minimum(second/70,1)
        x[:,:,:,4]=rise/7;x[:,:,:,5]=np.minimum(cost/22,1)
        x[:,:,:,6]=openness
        x[:,:,:,7]=np.minimum(norm(q-allies[:,:,None,:])/28,1)
        x[:,:,:,8]=(pressure[:,:,None]-norm(q-report[:,:,None,:]))/20*seen[:,:,None]
        for j,v in enumerate([hp,control[ii,closest]*side,control[ii,other]*side,
                              near/3,seen,np.minimum(pressure/40,1)*seen,np.minimum(gap/28,1)],9):
            x[:,:,:,j]=v[:,:,None]
        x=np.clip(x,-1,1)
        a=np.zeros((batch,6),int)
        dice=rand(6)
        for s,weights in enumerate([w,foe]):
            sl=slice(3*s,3*s+3)
            prob,_=predict(x[:,sl].reshape(-1,K,N),weights)
            a[:,sl]=np.minimum(K-1,(prob.cumsum(1)<dice[:,sl].reshape(-1,1)).sum(1).reshape(batch,3))
        live=hp>0
        memory.append((x[:,:3],a[:,:3],live[:,:3]))
        travel=cost[ii,jj,a]
        pos=np.where(live[:,:,None],q[ii,jj,a],pos)
        height+=rise[ii,jj,a]
        exposure=openness[ii,jj,a]
        distance=norm(pos[:,:,None,:]-pos[:,enemy])
        distance+=100*(hp[:,enemy]<=0)
        target=enemy[jj,distance.argmin(2)]
        angle_bonus=np.clip((height-height[ii,target])/10,-.3,.3)
        chance=np.clip(1-distance.min(2)/43,0,1)*(.55+.45*exposure[ii,target])
        contact=live&(rand(6)<chance)
        dealt=contact*(.16+.25*rand(6))*(1+angle_bonus)*(1-.016*travel)
        taken=np.zeros_like(hp)
        np.add.at(taken,(ii,target),dealt)
        hp=np.maximum(0,hp-taken)
        d2=norm(pos[:,:,None,:]-flags[:,None,:,:])
        occupying=((d2<12)&(hp[:,:,None]>0)).reshape(batch,2,3,2).sum(2)
        next_control=np.clip(control+.22*(occupying[:,0]-occupying[:,1]),-1,1)
        # Reward comes from game outcomes. No target coordinates, tactics or action bonuses.
        team=(next_control-control).sum(1)+.15*next_control.sum(1)
        individual=.27*dealt-.28*taken+.075*contact-.14*(live&(hp<=0))
        events.append((team[:,None]+individual[:,:3]+.24*individual[:,:3].sum(1,keepdims=True),
                       next_control.sum(1),contact[:,:3].sum(1),hp[:,:3].sum(1)))
        control=next_control
    ret=0;rows=[]
    for (x,a,live),event in zip(memory[::-1],events[::-1]):
        ret=event[0]+.91*ret
        rows.append((x[live],a[live],ret[live]))
    values=np.array([e[1:] for e in events])
    return tuple(np.concatenate(t) for t in zip(*rows)),values.mean((0,2))

def train(folder,rounds=160):
    from arena import write,busy
    folder.mkdir(parents=True,exist_ok=True)
    path=folder/'spatial.npz'
    if path.exists():
        with np.load(path,allow_pickle=False) as ck:
            w,m,v,old=[ck[k] for k in ['w','m','v','old']]
            start,total=int(ck['round']),int(ck['samples'])
    else:
        w=init();m=w*0;v=w*0;old=w.copy();start=total=0
    def status(t,tag):
        write(folder/'status.json',dict(status=tag,rounds=t,updates=t,samples=total,target=start+rounds))
    def save(step):
        tmp=path.with_suffix('.tmp')
        with tmp.open('wb') as f:np.savez(f,w=w,m=m,v=v,old=old,round=step,samples=total)
        tmp.replace(path)
    status(start,'running')
    for t in range(start+1,start+rounds+1):
        if (folder/'pause').exists() or (t%32==1 and busy()):
            if t>start:save(t-1)
            status(t-1,'paused')
            return
        (x,a,r),_=episode(w,old if t%3 else w,7102+t)
        adv=(r-r.mean())/max(.01,r.std())
        g=gradient(x,w,a,adv.astype('f'))
        m=.9*m+.1*g;v=.999*v+.001*g*g
        w+=.006*(m/(1-.9**t))/(np.sqrt(v/(1-.999**t))+1e-6)
        total+=len(r)
        if t%16==0:old=w.copy()
        if t%8==0 or t==start+rounds:
            save(t);status(t,'running')
    result=dict(rounds=t,samples=total)
    for name,agent in [('start',init()),('trained',w)]:
        result[name]=np.mean([episode(agent,init(),987632+i,256)[1] for i in range(6)],0).tolist()
    (folder/'spatial.json').write_text(json.dumps(result,indent=2))
    status(t,'completed')
    print(result)

def export(path,folder):
    with np.load(path,allow_pickle=False) as ck:w=ck['w']
    if w.shape!=(SIZE,) or not np.isfinite(w).all() or abs(w).max()>8:raise ValueError('weights')
    (folder/'spatial_weights.h').write_text('static const float sp_w[432]={\n'+
         '\n'.join(','.join('%.9ef'%v for v in w[j:j+8])+',' for j in range(0,SIZE,8))+'\n};\n')

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('folder',type=Path)
    p.add_argument('--rounds',type=int,default=160)
    p.add_argument('--export',type=Path)
    a=p.parse_args()
    if a.export:export(a.export,a.folder)
    elif 1<=a.rounds<=10000:
        import msvcrt
        a.folder.mkdir(parents=True,exist_ok=True)
        with (a.folder/'trainer.lock').open('a+b') as handle:
            msvcrt.locking(handle.fileno(),msvcrt.LK_NBLCK,1)
            train(a.folder,a.rounds)
    else:p.error('rounds out of range')
