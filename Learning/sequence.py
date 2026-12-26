"""Offline Double DQN for approaching a reported threat with a teammate.

The sidekick and enemy are stochastic simulator actors. No player data, no
teacher actions. Evaluation runs the full loop with paired random draws.
"""
import argparse
from network import Net, Path, np

STEPS, WIDTH, HISTORY = 20, 8, 4
SPEED=np.array([.38,1.34,2.35])   # metres per 24 server frames


class Approach:
    def __init__(self, n, seed):
        self.rng=r=np.random.default_rng(seed)
        self.n=n
        self.dist=r.uniform(9,27,n)
        self.gap=r.uniform(-10,9,n)  # signed teammate lead
        self.hp=r.uniform(.46,1,n)
        self.speed=r.uniform(.2,1,n)
        self.start=np.where(r.random(n)<.42,r.integers(-4,6,n),100)
        self.end=self.start+r.integers(6,19,n)
        self.danger=r.uniform(.08,1,n)
        self.ally=r.uniform(.12,2.45,n)
        self.turn=r.integers(2,13,n)
        self.cover=r.random(n)<.24
        self.t=0
        self.total=np.zeros(n)
        self.done=np.zeros(n,dtype=bool)
        self.history=np.tile(self.observe(),(1,HISTORY))

    def observe(self):
        # The precise onset, effectiveness, enemy danger and ally speed are hidden.
        self.smoke=(self.start<=self.t)&(self.t<self.end)
        pending=(self.start>self.t)&(self.start-self.t<=5)
        noise=self.rng.normal(0,.135,self.n)
        return np.column_stack([.5+self.gap/32,self.speed,self.hp,
            self.danger+noise,self.dist/36,self.cover,pending,self.smoke]).clip(0,1)

    def step(self,act):
        r,n=self.rng,self.n
        live=~self.done
        travel=SPEED[act]*r.uniform(.8,1.08,n)
        partner=np.where(self.cover,.3,self.ally)*r.uniform(.75,1.15,n)
        lead=self.gap+partner-travel
        close=np.clip(1-np.abs(lead)/10,0,1)
        # Exposure crossing a defended opening. A runner is quicker to cross
        # but cannot immediately return fire. Near cover helps when slowing.
        exposed=np.clip((19-self.dist+travel)/9,.08,1)
        spotted=self.danger*exposed*(1-.78*self.smoke)*(1-.52*self.cover)*(1-.34*close)
        hit=r.random(n)<spotted*np.array([.19,.34,.76])[act]
        damage=np.minimum(self.hp,hit*r.uniform(.24,.65,n))*live
        self.hp-=damage
        self.dist-=travel*live
        self.gap=lead
        self.speed=travel/2.35
        self.t+=1
        self.ally=np.where(self.turn==self.t,r.uniform(.1,2.55,n),self.ally)
        self.cover=r.random(n)<np.where(self.cover,.7,.12)
        self.danger=np.clip(self.danger+r.normal(0,.095,n),.04,1)
        lost=self.hp<=0
        crossed=(self.dist<=2)&~lost
        # Reward actual progress with a nearby partner, survival and arriving
        # together. Neither a preferred action nor a timetable is supplied.
        reward=live*(travel*(.36+.53*close)-.29-5*damage-5*lost+
                     crossed*(3.5+4*close)-.06*np.maximum(np.abs(lead)-9,0))
        self.done|=lost|crossed|(self.t>=STEPS)
        self.total+=reward
        self.history=np.column_stack([self.history[:,WIDTH:],self.observe()])
        return reward


def model(seed,frames):
    r=np.random.default_rng(seed)
    m=Net()
    m.w=[r.normal(0,.24,(WIDTH if frames==1 else 12,24)),np.full(24,.12),r.normal(0,.15,(24,3)),np.zeros(3)]
    m.m=[np.zeros_like(w) for w in m.w]
    m.v=[np.zeros_like(w) for w in m.w]
    return m


def motion(x):
    if x.shape[1]==WIDTH:return x
    # Previous three intervals. Estimate the teammate's advance from the
    # changing relative displacement plus our own measured distance.
    speed=(np.diff(x[:,::WIDTH],axis=1)*(32/2.35)+x[:,9::WIDTH]).clip(-1,1)
    return np.column_stack([x[:,-WIDTH:],speed.mean(1),x[:,3::8].mean(1),
                            x[:,6::8].mean(1),x[:,5::8].mean(1)])


def evaluate(m,seed,n=4096,blind=False,limit=False,totals=False):
    s=Approach(n,seed)
    counts=np.zeros(3,int)
    slow=np.zeros(n,int)
    changes=0
    for _ in range(STEPS):
        if isinstance(m,int):
            a=np.full(n,m)
        else:
            x=s.history[:,-WIDTH:] if len(m.w[0])==WIDTH else s.history
            snapshot=np.tile(x[:,-WIDTH:],(1,x.shape[1]//WIDTH))
            a=m.forward(motion(snapshot if blind else x)).argmax(1)
            changes+=((a!=m.forward(motion(snapshot)).argmax(1))&~s.done).sum()
        if limit:
            a[(a==0)&(slow>=2)]=1
            slow=np.where(a==0,slow+1,0)
        counts+=np.bincount(a[~s.done],minlength=3)
        s.step(a)
    if totals:return s.total
    return np.array([s.total.mean(),(s.hp>0).mean(),((s.dist<=2)&(s.hp>0)).mean(),
                     changes/counts.sum(),*counts/counts.sum()])


def train(frames):
    rng=np.random.default_rng(8841)
    agent=model(432,frames)
    target=model(432,frames)
    width=WIDTH*frames
    size=65536
    inputs=len(agent.w[0])
    replay=np.zeros((size,inputs*2+3))
    best,top=None,-np.inf
    filled=steps=0
    for episode in range(800):
        s=Approach(128,episode)
        for _ in range(STEPS):
            x=motion(s.history[:,-width:])
            a=agent.forward(x).argmax(1)
            a=np.where(rng.random(s.n)<max(.085,.93-episode/590),rng.integers(3,size=s.n),a)
            live=~s.done
            reward=s.step(a)
            rows=np.column_stack([x,a,reward,~s.done,motion(s.history[:,-width:])])[live]
            replay[(filled+np.arange(len(rows)))%size]=rows
            filled+=len(rows)
            if filled<2048:continue
            batch=replay[rng.integers(min(filled,size),size=256)]
            moves=batch[:,inputs].astype(int)
            future=batch[:,-inputs:]
            idx=np.arange(len(moves))
            choice=agent.forward(future).argmax(1)
            y=batch[:,inputs+1]+.90*batch[:,inputs+2]*target.forward(future)[idx,choice]
            q=agent.forward(batch[:,:inputs])
            grad=np.zeros_like(q)
            grad[idx,moves]=np.clip(q[idx,moves]-y,-1,1)
            agent.update(grad,.002 if episode<560 else .00075)
            steps+=1
            if steps%100==0:target.w=[w.copy() for w in agent.w]
        if (episode+1)%25==0:
            perf=evaluate(agent,30971,1536)
            if perf[0]>top:
                best=[w.copy() for w in agent.w]
                top=perf[0]
    agent.w=best
    print('history',frames,'transitions',filled,'updates',steps,'validation',round(top,4),flush=True)
    return agent


def weights(m):
    w=np.concatenate([a.flatten() for a in m.w]).astype(np.float32)
    if w.shape!=(387,) or not np.isfinite(w).all() or np.max(abs(w))>32:
        raise ValueError('Invalid policy')
    return w


def export(m,dest):
    w=weights(m)
    lines=[','.join('%.9ef'%v for v in w[j:j+8])+',' for j in range(0,len(w),8)]
    dest.write_text('/* Learning/sequence.py, four observations, oldest first */\n'
        'static const float bf_pace_weights[387]={\n'+'\n'.join(lines)+'\n};\n',encoding='ascii')


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('dest',type=Path)
    args=p.parse_args()
    snapshot=train(1)
    policy=train(4)
    print('screening: reward, survival, arrival alive, history sensitivity, slow/ready/run')
    scores=[]
    for name,m in [('run',2),('ready',1),('snapshot',snapshot),('ablated',policy),('sequence',policy)]:
        stats=np.array([evaluate(m,s,blind=name=='ablated') for s in (8913,8914,8915,8916)])
        scores.append(stats.mean(0))
        print(name,stats.mean(0).round(5),stats[:,0].round(4))
    if (scores[-1][0]<=max(v[0] for v in scores[:-1]) or scores[-1][3]<.01 or
        scores[-1][-3:].min()<.01):
        raise ValueError("No reliable temporal advantage or policy collapsed")
    # Paired audit on fresh scenarios with the runtime slow-step limit.
    def audit(m,blind=False):
        return np.concatenate([evaluate(m,s,blind=blind,limit=True,totals=True)
                               for s in range(76190,76206)])
    score=audit(policy)
    for name,baseline in [('snapshot',audit(snapshot)),('ablated',audit(policy,True))]:
        diff=score-baseline
        print('audit',len(diff),'episodes, reward',score.mean(),'versus',name,baseline.mean(),
              'delta',diff.mean(),'+/-',1.96*diff.std(ddof=1)/np.sqrt(len(diff)))
    export(policy,args.dest)
