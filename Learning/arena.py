"""Local MAPPO curriculum. CUDA arenas + policy optimizer, CPU centralized critic."""
from network import np,softmax
from arena_maps import maps,random_maps,TRAIN,HELD
from cuda_train import GPU,P,I,F,check,ct
from pathlib import Path
import argparse,json,os,hashlib,time,subprocess
from datetime import datetime

SIZE=903
ACTIONS=['hold','push','left','right','smoke','up','down']
VERSION=3

def inputs(x):
    return np.concatenate([x[...,:16],x[...,28:32]],axis=-1)

def mirror(w):
    # Reflection swaps both lateral choices, neighbours and paired units.
    cols=[0,1,3,2,4,5,6]
    units=np.arange(32)^1
    rows=list(range(10))+[11,10,12,13,15,14,16,17,18,19]
    return np.concatenate((w[:640].reshape(20,32)[rows][:,units].ravel(),
        w[640:672][units],w[672:896].reshape(32,7)[units][:,cols].ravel(),w[896:][cols]))

def sym(w):
    return .5*(w+mirror(w))

def write(path,obj):
    tmp=path.with_suffix(path.suffix+'.tmp')
    tmp.write_text(json.dumps(obj,ensure_ascii=False,allow_nan=False,indent=2),encoding='utf8')
    os.replace(tmp,path)

def policy(x,w):
    h=np.tanh(inputs(x)@w[:640].reshape(20,32)+w[640:672])
    logits=h@w[672:896].reshape(32,7)+w[896:]
    valid=(x[:,16,None].astype(int)&(1<<np.arange(7)))!=0
    return softmax(np.where(valid,logits,-1e9))

def advantage(data):
    # Only the first squad contributes gradients. The opponent is frozen.
    obs=data[:,:,:3]
    x=obs.reshape(-1,32)
    live=x[:,20]>0
    # Team information available before taking the action.
    team=inputs(data).reshape(*data.shape[:2],2,3,20).mean(3)
    context=np.repeat(team.reshape(-1,40),3,axis=0)
    phi=np.column_stack([np.ones(len(x)),inputs(x),context,inputs(x)*context[:,:20]])
    def back(values,lam):
        g=np.zeros_like(obs[:,:,:,19]);carry=0;later=0
        for t in range(obs.shape[1]-1,-1,-1):
            r=obs[:,t]
            v=values[:,t]
            # A casualty still shares the squad's later returns, but never
            # contributes decisions or a value prediction after death.
            carry=r[:,:,19]-v+.93*(1-r[:,:,24])*(later+lam*carry)
            g[:,t]=carry;later=v
        return g.ravel()
    ret=back(np.zeros_like(obs[:,:,:,19]),1)
    z=phi[live]
    w=np.linalg.solve(z.T@z+2*np.eye(z.shape[1]),z.T@ret[live])
    baseline=(phi@w).reshape(obs.shape[:3])*obs[:,:,:,20]
    a=back(baseline,.91)[live]
    return x[live],(a-a.mean())/max(.01,a.std()),w

def initial():
    rng=np.random.default_rng(151)
    w=np.zeros(SIZE,'f')
    w[:640]=rng.normal(0,.22,640);w[672:896]=rng.normal(0,.06,224)
    return sym(w)

def validate(x,w):
    if (not len(x) or not np.isfinite(x).all() or np.any(inputs(x)<0) or np.any(inputs(x)>1)
        or (x[:,17]<0).any() or (x[:,17]>6).any() or (x[:,18]<=0).any() or (x[:,18]>1).any()
        or (x[:,16:18]!=np.floor(x[:,16:18])).any() or (x[:,16]<1).any() or (x[:,16]>127).any()):
        raise ValueError('invalid decision')
    if not np.all((x[:,16].astype(int)>>x[:,17].astype(int))&1):
        raise ValueError('unavailable action')
    p=policy(x,w)
    if np.max(abs(p[np.arange(len(x)),x[:,17].astype(int)]-x[:,18]))>2e-5:
        raise ValueError('CUDA and CPU probabilities differ')
    return p

class Arena(GPU):
    def __init__(self,batch):
        super().__init__('arena.cu')
        self.run=P();self.n=1;self.batch=batch
        check(self.d.cuModuleGetFunction,ct.byref(self.run),self.module,b'arena')
        self.o=self.store('out',np.zeros((batch,8,6,32),'f'))
        self.g=self.store('grad',np.zeros((batch*24,71),'f'))
        self.rows=np.zeros((batch*24,32),'f');self.adv=np.zeros(batch*24,'f')

    def play(self,key,terrain,w,foe,seed,mode=0):
        self.launch(self.run,(self.batch+127)//128,self.store('w',w),self.store('foe',foe),
                    self.store(key,terrain),self.o,I(self.batch),I(len(terrain)),I(seed),I(mode))
        return self.read('out')

    def update(self,state,x,adv,rate,epochs=4):
        w,m,v=(self.store(k,state[k]) for k in ('w','m','v'))
        self.rows[:len(x)]=x;self.adv[:len(x)]=adv
        r=self.store('row',self.rows);a=self.store('adv',self.adv)
        p=validate(x,state['w'])
        for j in range(epochs):
            t=int(state['updates'])+1
            self.launch(self.grad,(len(x)+127)//128,w,r,a,self.g,I(len(x)))
            self.launch(self.adam,SIZE,w,m,v,r,self.g,I(len(x)),F(rate),F(1-.9**t),F(1-.999**t))
            candidate=self.read('w')
            q=policy(x,candidate)
            kl=(p*np.log(np.maximum(p,1e-9)/np.maximum(q,1e-9))).sum(1).mean()
            if not np.isfinite(kl) or kl>.018:break
            state.update(w=candidate,m=self.read('m'),v=self.read('v'),updates=t)
        if state.get('symmetric',False):
            for k in ('w','m','v'):state[k]=sym(state[k])
            q=policy(x,state['w'])
            kl=(p*np.log(np.maximum(p,1e-9)/np.maximum(q,1e-9))).sum(1).mean()
        return float(kl)

def scores(data):
    o=data[:,:,:3];x=o.reshape(-1,32);x=x[x[:,20]>0]
    return dict(reward=float(o[:,:,:,19].sum()/len(o)),
                losses=float(o[:,:,:,23].sum()/len(o)),
                contact=float(o[:,:,:,22].sum()/len(o)),
                control=float(o[:,:,:,25].max(2).mean()),
                mix=(np.bincount(x[:,17].astype(int),minlength=7)/len(x)).round(4).tolist())

def evaluate(g,state,terrain,key,seed):
    return {name:scores(g.play(key,terrain,state['w'],initial(),seed,mode))
            for mode,name in enumerate(('greedy','push','rule','candidate'),1)}

def save(path,state):
    tmp=path.with_suffix('.new')
    with tmp.open('wb') as f:np.savez(f,**state)
    os.replace(tmp,path)

def restore(path,signature):
    if not path.exists():
        return dict(w=initial(),m=np.zeros(SIZE,'f'),v=np.zeros(SIZE,'f'),
                    pool=np.tile(initial(),(6,1)),updates=0,round=0,samples=0,signature=signature,symmetric=True)
    with np.load(path,allow_pickle=False) as data:s={k:data[k] for k in data.files}
    if str(s['signature'])!=signature:raise ValueError('build, maps or batch changed; use a new folder')
    for k in ('samples','round','updates'):s[k]=int(s[k])
    if any(s[k].shape!=shape or not np.isfinite(s[k]).all() for k,shape in
           [('w',(SIZE,)),('m',(SIZE,)),('v',(SIZE,)),('pool',(6,SIZE))]):
        raise ValueError('invalid checkpoint')
    return s

def export(path,w):
    if w.shape!=(SIZE,) or not np.isfinite(w).all() or np.max(abs(w))>10:raise ValueError('weights')
    tmp=path.with_suffix('.new')
    tmp.write_text('static const float v2_weights[903]={\n'+
       '\n'.join(','.join('%.9ef'%v for v in w[j:j+8])+',' for j in range(0,SIZE,8))+'\n};\n',encoding='ascii')
    os.replace(tmp,path)

def busy():
    out=subprocess.check_output(['tasklist','/fo','csv','/nh'],creationflags=0x08000000).lower()
    return any(b'"'+name+b'.exe"' in out for name in (b'bf4',b'bf4_x86',b'bf4_no_drm',b'bf4_server_final',b'bf4tacticseval'))

def train(a):
    folder=a.folder;folder.mkdir(exist_ok=True,parents=True)
    sim=random_maps();real=maps(a.server,TRAIN)
    signature=hashlib.sha256(Path(__file__).with_name('arena.cu').read_bytes()+real.tobytes()+
                             str((VERSION,a.seed,a.batch)).encode()).hexdigest()
    path=folder/'checkpoint.npz';state=restore(path,signature)
    g=Arena(a.batch);start=time.monotonic();probe=0
    try:
        target=state['round']+a.rounds
        def status(tag,**fields):
            record=dict(time=datetime.now().isoformat(timespec='seconds'),status=tag,
                 rounds=state['round'],samples=state['samples'],updates=state['updates'],target=target,
                 elapsed=round(time.monotonic()-start,2),**fields)
            write(folder/'status.json',record)
            print(json.dumps(record),flush=True)
        status('running')
        while state['round']<target:
            t=state['round']
            if (folder/'pause').exists() or (time.monotonic()>=probe and busy()):
                save(path,state);status('paused');return
            if time.monotonic()>=probe:probe=time.monotonic()+3
            rng=np.random.default_rng([a.seed,t])
            rand=t<16 or t%5==0
            opp=state['pool'][rng.integers(6)] if t%3 else state['w']
            data=g.play('random' if rand else 'train',sim if rand else real,state['w'],opp,rng.integers(1,2**31))
            x,adv,critic=advantage(data)
            kl=g.update(state,x,adv,.002 if t<80 else .00075)
            state.update(samples=state['samples']+len(x),round=t+1,critic=critic)
            if (t+1)%8==0:state['pool'][(t//8)%6]=state['w']
            if (t+1)%8==0 or t+1==target:
                save(path,state)
                status('running',kl=kl,training=scores(data))
                with (folder/'history.jsonl').open('a',encoding='utf8') as f:
                    f.write((folder/'status.json').read_text(encoding='utf8').replace('\n','')+'\n')
        result={m:evaluate(g,state,maps(a.server,[m]),m,99101+i) for i,m in enumerate(HELD)}
        write(folder/'evaluation.json',result)
        export(folder/'arena_weights.h',state['w'])
        status('completed',evaluation=result)
    finally:g.close()

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('server',type=Path);p.add_argument('folder',type=Path)
    p.add_argument('--rounds',type=int,default=128);p.add_argument('--seed',type=int,default=2601)
    p.add_argument('--batch',type=int,default=1024)
    a=p.parse_args()
    if not 1<=a.rounds<=100000 or not 64<=a.batch<=4096:p.error('rounds or batch out of range')
    import msvcrt
    a.folder.mkdir(parents=True,exist_ok=True)
    with (a.folder/'trainer.lock').open('a+b') as handle:
        msvcrt.locking(handle.fileno(),msvcrt.LK_NBLCK,1)
        train(a)
