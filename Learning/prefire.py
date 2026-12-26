"""GPU adversarial imitation of four prefire timing choices. No live process."""
from network import Net, np, rng, softmax, Path
from league import forward, flat
from cuda_train import GPU
import argparse


def scenarios(n, random):
    # Model likely time until a peek, with wrong reports and decoys.
    # No target coordinates, opponent identity or actual visibility labels.
    trust=random.choice([.96,.79,.72,.61,.38],n)
    age=random.uniform(.055,1,n)
    dist=random.uniform(.112,.998,n)
    smoke=(random.random(n)<.19).astype(float)
    repeat=random.choice([0,.45,.9,1],n,p=[.55,.24,.14,.07])*(trust==.96)
    mag=random.uniform(.23,1,n)
    push=random.choice([.15,.65,1],n)
    pin=random.choice([.1,.7,1],n,p=[.64,.12,.24])
    x=np.column_stack([trust,age,dist,smoke,repeat,mag,push,pin])
    confidence=np.clip(trust*(1-.74*age)+.25*repeat-.13*smoke-.10*dist+.13*push,0,1)
    eta=.27+.22*dist-.16*push-.12*repeat-.22*age+.045*smoke
    soon=np.exp(-((eta-.10)/.15)**2)
    later=np.exp(-((eta-.265)/.15)**2)
    # Hold, brief burst, delayed burst, suppress for teammates.
    utility=np.column_stack([
        .35*(1-confidence)+.18*(1-mag),
        confidence*(.32+.68*soon)-.20-.16*(1-mag),
        confidence*(.31+.69*later)-.20-.16*(1-mag),
        confidence*(.29+.87*pin+.27*smoke+.20*push)-.24-.45*(1-mag)])
    teacher=softmax(8*utility)
    # The discriminator sees a distribution. The policy also learns from
    # realized simulated peeks which need not follow the demonstration.
    event=random.random(n)<confidence
    when=eta+random.normal(0,.08+.05*smoke)
    hit=np.column_stack([np.zeros(n),abs(when-.10)<.105,abs(when-.265)<.105,abs(when-.17)<.18])
    reward=utility+.24*hit*event[:,None]-.09*np.array([0,1,1,2])*(~event[:,None])
    return x,teacher,reward


def train(folder,rounds=6):
    folder.mkdir(exist_ok=False)
    n=24
    raw=np.array([[flat(Net()),flat(Net())] for _ in range(n)])
    params=rng.uniform([.18,.025,.25],[.55,.115,.72],(n,3))
    gpu=GPU()
    try:
        gpu.initialize(raw,params,8)
        valid,_,u=scenarios(32768,np.random.default_rng(501))
        best=-np.inf
        for r in range(rounds):
            for j in range(32):
                x,t,y=scenarios(16384,rng)
                gpu.train(np.hstack([x,t,y]),.002 if r<3 else .0007)
            for policy in gpu.read('w')[:,0]:
                pick=forward(policy,valid).argmax(1)
                counts=np.bincount(pick,minlength=4)/len(pick)
                score=u[np.arange(len(pick)),pick].mean()
                if .25<counts[0]<.82 and counts.min()>.02 and score>best:
                    best=score
                    np.save(folder/'policy.npy',policy,allow_pickle=False)
            print(r+1,'steps',gpu.step,'validation',round(best,5),'last mix',counts.round(3),flush=True)
        if not np.isfinite(best):
            raise ValueError('All candidates failed diversity screening')
    finally:
        gpu.close()


def export(folder,dest):
    w=np.load(folder/'policy.npy',allow_pickle=False)
    if w.shape!=(212,) or not np.isfinite(w).all() or np.max(abs(w))>32:
        raise ValueError('Invalid weights')
    x,_,u=scenarios(131072,np.random.default_rng(1715))
    a=forward(w,x).argmax(1)
    score=u[np.arange(len(a)),a].mean()
    hold=u[:,0].mean()
    counts=np.bincount(a,minlength=4)
    probes=np.array([[.38,.86,.85,0,0,.25,.15,.1],[.96,.15,.21,0,.9,1,1,.1],
                     [.96,.14,.52,0,0,.9,.65,.1],[.96,.22,.27,1,.9,1,1,1]])
    choices=forward(w,probes).argmax(1)
    print('held out',score,'hold',hold,'counts',counts,'scenarios',choices)
    if score<=hold or counts.min()<1300 or choices[0] or not choices[1] or choices[3]!=3:
        raise ValueError("Rejected by tactical checks")
    rows=[','.join('%.9ef'%v for v in w[j:j+8])+',' for j in range(0,len(w),8)]
    dest.write_text('/* Learning/prefire.py, synthetic situations */\nstatic const float bf_weights[212]={\n'
                    +'\n'.join(rows)+'\n};\n',encoding='ascii')


if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('folder',type=Path)
    parser.add_argument('dest',type=Path)
    args=parser.parse_args()
    train(args.folder)
    export(args.folder,args.dest)
