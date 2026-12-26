"""Offline, paired firefight simulation. Outcomes are proxies, not BF4 match data."""
from copy import deepcopy
from network import Net, Path, rng, np, softmax

# Actions: short retreat/anchor, sidestep, pressure, split wide.
basis = np.eye(4)

def situation(n):
    d,hp,crowd,flag,helping,hit,space,style=rng.random((8,n))
    hp=.23+.77*hp
    d=.06+.94*d
    crowd=np.round(crowd*3)/3
    helping=np.round(helping*4)/4
    hit*=rng.random(n)<.4
    flag=(flag<.38).astype(float)
    x=np.stack([d,hp,crowd,flag,helping,hit,space,-1-style],1)
    danger=(1-hp)*1.6+hit
    intent=hp+.55*flag+.42*style+.35*helping-hit
    demo=np.stack([danger+.5*d-.4*flag,
                   .6+1.12*(1-d)+.24*danger-.25*crowd,
                   .6+intent-.76*d-.95*crowd,
                   intent*.44+crowd+.5*space+.25*helping-.48*(1-d)],1)
    return x,softmax(4.2*demo)

def draw(p):
    return (p.cumsum(1)<rng.random((len(p),1))).sum(1).clip(0,3)

def encounter(x,friends,enemies,ability,opponent,fast):
    # Compare all four potential actions against the same squad/foe choices.
    # A covering teammate and a wide teammate can create a crossfire.
    d,hp,crowd,flag,support,hit,space,style=x.T[:,:,None]
    push=np.array([0.,.2,1.,.55])
    wide=np.array([0.,.32,.12,1.])
    close=np.array([.8,.22,.0,.08])
    evasion=np.array([.28,.42,.07,.26])
    cover=friends[:,0:1]+friends[:,1:2]
    partner=friends[:,2:3]
    cross=(wide*partner+push*friends[:,3:4])*support
    overlap=(1-wide)*crowd*push+wide*friends[:,3:4]*(1-space)
    objective=push*(.35+.65*flag)*hp
    exposure=(push*(1-.55*cover*support)+.42*hit+overlap*.37)
    exposed_enemy=np.array([.15,.46,.90,.56])[enemies,None]
    chance=.19+.22*exposed_enemy+.29*push*(1-d)+.21*cross-.15*overlap-.14*close*d
    kills=np.clip(ability*chance*(1-.3*hit),.01,.95)
    deaths=np.clip(opponent*(.28+.28*exposure+.28*(1-hp)+.09*fast-.31*evasion-.25*close),.01,.96)
    teamwork=cross+.45*cover*support*push+.32*close*partner-.5*overlap
    position=space*wide+close*(hit+.6*(1-hp))-.45*exposure
    # Losing a soldier has a cost. No local reward for conceding a kill.
    utility=1.3*kills-1.4*deaths+.38*objective+.4*teamwork+.25*position
    # A line of fire is most useful if the soldier can keep fighting.
    # Independent of marksmanship, with no bonus for being killed.
    contact=np.clip(chance/.65,0,1)*(1-deaths)
    return utility,kills,deaths,objective,position,teamwork,contact

def battle(policy,other,size,kind,groups=12):
    n=size*groups
    x,demo=situation(n)
    y,enemy_demo=situation(n)
    y[:,0]=x[:,0]
    if kind==3:
        enemy=rng.integers(0,4,n)
    elif kind==2:
        enemy=draw(enemy_demo) # fast-response proxy only
    else:
        enemy=draw(softmax(other.forward(y)))
    pi=softmax(policy.forward(x))
    actions=draw(pi)
    # Fire teams of four or five within each side, no links across matches.
    unit=5 if size==30 else 4
    team=basis[actions].reshape(-1,unit,4)
    mates=((team.sum(1,keepdims=True)-team)/(unit-1)).reshape(n,4)
    tiers=np.array([.76,.89,1.,1.11,1.24])
    skill=tiers[rng.choice(5,(n,2),p=[.1,.2,.4,.2,.1])]
    result=encounter(x,mates,enemy,skill[:,0:1],skill[:,1:2],kind==2)
    return x,demo,pi,actions,result

def evaluate(policy,old):
    # Rank snapshots by viable firing opportunities across the squad.
    # The simulator has no clock. Measure real contact density in server logs.
    values=[]
    for kind in range(4):
        x,demo,pi,a,metrics=battle(policy,policy if kind==0 else old,30,kind,80)
        _,k,d,objective,position,teamwork,contact=[m[np.arange(len(a)),a].reshape(-1,30).mean(1) for m in metrics]
        parity=2*np.minimum(k,d)/np.maximum(.01,k+d)
        realism=1-.5*abs(pi-demo).sum(1).mean()
        score=.30*contact+.05*parity*contact+.20*objective+.15*position+.20*teamwork+.10*realism
        values.append(score.mean())
    return np.dot(values,[.4,.25,.2,.15])

def main():
    policy,judge=Net(),Net()
    snapshots=[]
    best=None
    for step in range(1600):
        size=(8,16,30,32)[min(3,step//400)]
        kind=rng.choice(4,p=[.4,.25,.2,.15])
        opponent=snapshots[rng.integers(len(snapshots))] if kind==1 and snapshots else policy
        x,demo,pi,actions,metrics=battle(policy,opponent,size,kind)
        z=judge.forward(x)
        judge.update((demo+pi)/(1+np.exp(-z))-demo,.004)
        reward=metrics[0]-.52*np.logaddexp(0,-z)-.105*np.log(pi+1e-9)
        advantage=reward-(pi*reward).sum(1,keepdims=True)
        grad=pi-demo if step<200 else .44*(pi-demo)-pi*advantage
        policy.update(grad,.008 if step<1150 else .003)
        if (step+1)%100==0:
            if step>=799:
                score=evaluate(policy,snapshots[1])
                print("step",step+1,"simulated composite",round(score,4))
                if best is None or score>best[0]:best=score,deepcopy(policy)
            snapshots.append(deepcopy(policy))

    policy=best[1]
    x,demo=situation(16000)
    out=policy.forward(x)
    counts=np.bincount(out.argmax(1),minlength=4)
    print("held-out synthetic choices",counts)
    if not np.isfinite(out).all() or min(counts)<150:
        raise RuntimeError("collapsed movement policy")
    weights=np.concatenate([w.flatten() for w in policy.w]).astype(np.float32)
    assert len(weights)==212
    dest=Path(__file__).resolve().parents[1]/"OfflineLauncher"/"MovementWeights.cs"
    rows=["        "+",".join("%.9gf"%v for v in weights[j:j+8])+"," for j in range(0,len(weights),8)]
    dest.write_bytes(("// Generated by Learning/movement.py\ninternal static class MovementWeights {\n"
                      "    internal static readonly float[] Data = {\n"+"\n".join(rows)+"\n    };\n}\n").encode())

if __name__=="__main__":
    main()
