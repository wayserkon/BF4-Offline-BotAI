"""Small-team response to a squad sighting. Synthetic local information only."""
from network import np,rng,softmax
from train import scenarios,report_scores
from league import forward
from movement import draw,basis

def team_guard(w):
    # Fresh report by an objective, the same flag crowded, an old report
    # across the map, and an exposed wounded soldier.
    x=np.array([[.33,1,0,1,.75,0,.75,0],[.33,1,1,1,.75,0,.75,0],
                [.88,.9,0,0,0,0,.33,.96],[.16,.47,0,0,0,.69,.4,.08]])
    order=forward(w,x).argmax(1)
    return list(order)==[2,3,0,1]

def team_sample(n,ally,rival,unit,unused=False):
    size=((n+unit-1)//unit)*unit
    x,_=scenarios(size)
    # Groups receive a common report. Keep the original teacher equations
    # for every sample by retaining each actor's non-shared state.
    for k in (0,2,3,7):
        x[:,k]=np.repeat(x[::unit,k],unit)
    teacher=report_scores(x)
    demo=softmax(4*teacher)
    a=draw(softmax(forward(ally,x)))
    y,_=scenarios(size)
    y[:,0]=x[:,0]
    b=draw(softmax(forward(rival,y)))
    groups=basis[a].reshape(-1,unit,4)
    mates=((groups.sum(1,keepdims=True)-groups)/(unit-1)).reshape(size,4)
    direct,wide=mates[:,2:3],mates[:,3:4]
    d,hp,crowd,flag,support,hit,style,age=x.T[:,:,None]
    pressure=np.array([0.,.12,1.,.78])
    push=np.array([0.,0.,1.,0.])
    flank=np.array([0.,0.,0.,1.])
    fresh=(1-.72*age)*(1-.45*d)
    overlap=push*(.7*direct+.75*crowd)+flank*(.6*wide+.45*(d<.2))
    combined=push*wide+flank*direct+.35*mates[:,1:2]*pressure
    threat=.35+.25*(b[:,None]>=2)+.26*hit+.24*(1-hp)
    danger=np.clip(threat*pressure*(1-.24*support-.25*combined)+.14*overlap,0,1)
    stale=pressure*age*(1-.58*flag)
    contact=fresh*pressure*(1-.48*danger)
    objective=(.45+.55*flag)*contact
    teamwork=fresh*combined-.55*overlap
    quality=.30*contact+.20*objective+.27*teamwork-.24*danger-.18*stale+.19*demo
    reward=.28*teacher+1.35*quality
    return np.hstack([x,demo,reward])[:n],quality[:n],danger[:n],stale[:n]
