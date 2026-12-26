"""Learn a flag assignment from counterfactual rollouts. Independent of the short-range actor."""
from network import np,softmax
from pathlib import Path
import argparse,json
ROLES=('enter','flank','overwatch','rear','sidepath','guard','support','intercept','perimeter','raid')
FEATURES=14

def scenes(n,rng):
    # Counts exclude the volunteer who is about to make a decision.
    x=np.zeros((n,FEATURES))
    x[:,0]=1
    x[:,1]=rng.integers(0,7,n)/6
    x[:,2]=np.minimum(1,(x[:,1]*6+rng.integers(0,6,n))/9)
    x[rng.random(n)<.18,1:3]=0
    x[:,3]=rng.random(n)<.53
    state=rng.integers(0,5,n)
    x[:,4:7]=state[:,None]==[0,1,2]
    x[:,7]=rng.random(n)<.45
    x[:,8]=rng.random(n)
    x[:,9]=rng.integers(0,4,n)/3
    x[:,10]=rng.random(n)
    x[:,11]=rng.integers(0,3,n)/2
    x[:,12]=x[:,1]*x[:,3]
    x[:,13]=x[:,1]*x[:,10]
    return x

def rollout(x,rng):
    # Same latent opposition, travel noise and reinforcements for all ten plans.
    n=len(x)
    def noise():return rng.random((n,1))
    _,close,local,contact,ours,losing,taking,remote,distance,posted,supply,flanks,_,_=x.T[:,:,None]
    entry,side,high,rear,road,guard,support,cut,ring,raid=np.eye(10)[:,None,:]
    delay=(distance*1.5+side+high+2*rear+road+cut*1.5+ring+raid*2.2+noise()).astype(int)
    enemy=np.maximum(0,contact*1.8+losing+noise()*2.6-ours-.95*(1-contact))
    team=close*6
    available=np.maximum(0,local*9-team)
    progress=.3*taking+.86*ours+.54*losing
    alive=np.ones((n,10));score=np.zeros_like(alive)
    raid_risk=noise()
    for t in range(7):
        arrived=(t>=delay)*alive
        inside=(entry+guard*(.35+.65*np.maximum(ours,losing)))*arrived
        wave=(noise()<(.04+.34*supply+.18*contact))*(.5+noise()*1.6)
        ambush=(.85*cut+.62*ring+.43*rear+.17*high)*arrived
        blocked=wave*np.minimum(.95,ambush+.21*posted)
        enemy=enemy+wave-blocked
        arrive=np.minimum(available,.1+noise()*.65)
        team=team+arrive
        available=available-arrive
        cross=(.91*side+1.12*rear+.78*road)*(1-.48*flanks)
        fire=(.67*support+.64*high+.41*ring+.35*guard+.24*cut)*(1-.51*posted)
        cover=(.9*support+.56*guard+.45*high+.31*ring)*arrived
        strength=team+inside
        damage=np.minimum(team,.155*enemy*(.5+noise())/(1+cover+.32*posted))
        team=team-damage
        dealt=np.minimum(enemy,(strength*.12+arrived*(cross+fire)*.43)*(noise()+.6))
        enemy-=dealt
        hazard=(.055+.052*enemy)*(.84*entry+.55*guard+.41*road+.6*side+.76*rear+
                .23*high+.29*support+.48*cut+.37*ring)+raid*.18*raid_risk
        alive*=1-hazard*(t>=delay)
        alive=np.clip(alive,0,1)
        # A wider perimeter alone cannot claim the flag.
        pressure=np.clip(team+inside-enemy,-1.8,1.8)
        progress=np.clip(progress+.15*np.where((strength<.5)&(pressure>0),0,pressure),0,1)
        score+=.17*progress+.13*blocked+.13*dealt-.17*damage
    return score+2.1*progress+.39*alive+.93*raid*alive*remote*(1-.7*raid_risk)

def train(seed=431):
    rng=np.random.default_rng(seed)
    w=np.zeros((FEATURES,len(ROLES)))
    m=w.copy();v=w.copy()
    for t in range(1,161):
        x=scenes(1024,rng)
        y=rollout(x,rng)
        target=softmax(y/.18)
        grad=x.T@(target-softmax(x@w))/len(x)
        m=.9*m+.1*grad;v=.999*v+.001*grad**2
        w+=.045*m/(v**.5+1e-7)
    x=scenes(8192,rng)
    y=rollout(x,rng)
    p=softmax(x@w)
    report=dict(training=160*1024,validation=len(x),enter=float(y[:,0].mean()),
        learned=float((y*p).sum(1).mean()),uniform=float(y.mean()),
        empty=float(p[x[:,1]==0,0].mean()),crowded=float(p[x[:,1]>=.8,0].mean()),
        distribution=dict(zip(ROLES,p.mean(0).tolist())))
    return w,report

def export(folder,weights=None):
    if weights is None:w,report=train()
    else:
        w=np.load(weights,allow_pickle=False)
        if w.shape!=(FEATURES,len(ROLES)) or not np.isfinite(w).all() or abs(w).max()>5:
            raise ValueError('invalid role weights')
        report=dict(imported=str(weights))
    folder.mkdir(exist_ok=True,parents=True)
    np.save(folder/'roles.npy',w)
    (folder/'roles.json').write_text(json.dumps(report,indent=2))
    (folder/'role_weights.h').write_text('static const float v2_role_weights[140]={\n'+
        ',\n'.join(','.join('%.9ef'%v for v in row) for row in w)+'\n};\n')
    print(report)

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('folder',type=Path)
    parser.add_argument('--weights',type=Path)
    args=parser.parse_args()
    export(args.folder,args.weights)
