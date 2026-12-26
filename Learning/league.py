"""Time-bounded offline adversarial population training. No live writes."""
from network import Net,Path,np,rng,softmax
from movement import situation, encounter, basis, draw
from cuda_train import GPU
from datetime import datetime
import argparse
import csv
import re
import time

field=None
contexts=None

def load_domain():
    """Weight maps equally, sampling the two observed marginals independently."""
    table={}
    with Path(__file__).with_name('field_distribution.tsv').open(encoding='ascii') as f:
        for row in csv.DictReader(f,delimiter='\t'):
            size=20 if row['distribution']=='allies' else 12
            values=table.setdefault((row['map'],row['distribution']),np.zeros(size))
            values[int(row['value'])]+=int(row['count'])
    maps=sorted({name for name,_ in table})
    return [tuple(table[name,k]/table[name,k].sum() for k in ('allies','distance')) for name in maps]

def passes_probes(w):
    probes=np.array([[.6,1,.9,1,1,0,1,-1.8],[.5,1,0,1,1,0,1,-1.8],[.6,.4,0,0,.5,.2,1,-1.5]])
    return list(forward(w,probes).argmax(1))==[3,2,0]

def read_weights(name='MovementWeights'):
    text=(Path(__file__).resolve().parents[1]/'OfflineLauncher'/f'{name}.cs').read_text()
    data=[float(v) for v in re.findall(r'([-+0-9.eE]+)f\b',text)]
    assert len(data)==212
    return np.array(data,dtype=np.float32)

def forward(w,x):
    h=np.maximum(0,x@w[:128].reshape(8,16)+w[128:144])
    return h@w[144:208].reshape(16,4)+w[208:]

def prepare(n,replay=None):
    x,demo=situation(n)
    # In the live advisor the side clearance sensor is binary. Support
    # includes the allies ahead. Exercise both open and tight terrain.
    x[:,6]=(x[:,6]>.34)
    x[:,4]=np.maximum(x[:,4],x[:,2]*.75)
    x[:,7]=-1.25-.42*(rng.random(n)<.68)-rng.random(n)*.20
    if field:
        pair,dist=field[rng.integers(len(field))]
        index=np.flatnonzero(rng.random(n)<.65)
        support=rng.choice(len(pair),len(index),p=pair)
        bins=rng.choice(len(dist),len(index),p=dist)
        x[index,0]=(np.maximum(3,5*bins)+rng.random(len(index))*np.where(bins==0,2,5))/60
        x[index,4]=(support//4)/4
        x[index,2]=(support%4)/3
    if replay:
        samples=replay[rng.integers(len(replay))]
        chosen=np.flatnonzero(rng.random(n)<.7)
        x[chosen]=samples[rng.integers(len(samples),size=len(chosen))]
    # Recalculate the synthetic teacher after matching the input domain.
    d,hp,crowd,flag,helping,hit,space,style=x.T
    danger=(1-hp)*1.6+hit
    intent=hp+.55*flag+.42*(-1-style)+.35*helping-hit
    demo=softmax(4.2*np.stack([danger+.5*d-.4*flag,
         .6+1.12*(1-d)+.24*danger-.25*crowd,
         .6+intent-.76*d-.95*crowd,
         intent*.44+crowd+.5*space+.25*helping-.48*(1-d)],1))
    return x,demo

def sample(n,ally,rival,unit,feasible=False):
    count=((n+unit-1)//unit)*unit
    replay=contexts[0 if feasible else 1] if contexts else None
    x,demo=prepare(count,replay)
    y,other=prepare(count,replay)
    y[:,0]=x[:,0]
    kind=rng.choice(4,count,p=[.4,.25,.2,.15])
    foe=draw(softmax(forward(rival,y)))
    foe=np.where(kind==0,draw(softmax(forward(ally,y))),foe)
    foe=np.where(kind==2,draw(other),foe)
    foe=np.where(kind==3,rng.integers(0,4,count),foe)
    team=basis[draw(softmax(forward(ally,x)))].reshape(-1,unit,4)
    mates=((team.sum(1,keepdims=True)-team)/(unit-1)).reshape(count,4)
    skill=rng.choice([.76,.89,1.,1.11,1.24],(count,2),p=[.1,.2,.4,.2,.1])
    u,k,d,o,p,t,c=encounter(x,mates,foe,skill[:,:1],skill[:,1:],(kind==2)[:,None])
    # Value surviving repeated contacts. An unavailable move falls back
    # to rules in the host. Penalise proposing it where it cannot execute.
    blocked=(x[:,6:7]==0)*np.array([0.,1.,0.,1.])
    blocked[:,2]=(x[:,1]<.38)|(x[:,0]<.10)
    reward=u+.48*c+.16*t-.44*blocked
    validate=.30*c+.20*o+.15*p+.20*t+.10*demo+.05*(k-d)-.35*blocked
    if feasible:
        # Apply availability to the demonstrations sent to the discriminator.
        # Leave selection samples and their original evaluator untouched.
        demo=demo*(1-.94*blocked)
        demo/=demo.sum(1,keepdims=True)
        reward=.52*reward+.95*validate+.15*c
    return np.hstack([x,demo,reward])[:n],validate[:n],d[:n],blocked[:n]

def rank(weights,sets):
    # Rank greedy decisions, as used by the launcher, on shared fresh draws.
    scores=[]
    for w in weights:
        values=[]
        for rows,u,d,b in sets:
            a=forward(w,rows[:,:8]).argmax(1)
            index=np.arange(len(a)),a
            values.append([u[index].mean(),d[index].mean(),b[index].mean(),
                           np.bincount(a,minlength=4).min()/len(a)])
        scores.append(np.mean(values,axis=0))
    return np.array(scores)

def flat(net):
    return np.concatenate([w.ravel() for w in net.w])

def run(folder,end,seed,population,epochs,initial=None,feasible=False,
        generator=sample,guard=passes_probes,model='MovementWeights'):
    folder.mkdir(parents=True,exist_ok=False)
    rng.bit_generator.state=np.random.default_rng(seed).bit_generator.state
    original=read_weights(model)
    best=np.load(initial,allow_pickle=False) if initial else original.copy()
    if best.shape!=(212,) or not np.isfinite(best).all() or not guard(best):
        raise ValueError("Invalid initial weights")
    archive=[best.copy()]
    gpu=GPU()
    try:
        with (folder/'score.csv').open('x',encoding='ascii',newline='') as stream:
            out=csv.writer(stream)
            out.writerow(['clock','epoch','updates_per_model','candidates','baseline','incumbent','winner',
                          'death_estimate','invalid','smallest_action','adopt','train_rows'])
            epoch=0
            while time.time()<end and (not epochs or epoch<epochs) and not (folder/'stop').exists():
                epoch+=1
                rivals=[original,best,archive[rng.integers(len(archive))]]
                population_start=np.asarray([[rivals[i%3]+rng.normal(0,.012,212),flat(Net())] for i in range(population)])
                params=rng.uniform([.18,.04,.20],[.68,.14,.64],(population,3))
                gpu.initialize(population_start,params,batches=8)
                source=best
                for block in range(48):
                    if time.time()>=end or (folder/'stop').exists():
                        return
                    rows,*_=generator(16384,source,rivals[block%3],4+block%2,feasible)
                    gpu.train(rows,.0016 if block<32 else .00055)
                    if block%4==3:
                        source=gpu.read('w')[rng.integers(population),0]
                policies=gpu.read('w')[:,0]
                # Screen for diversity and survivability, then cross-check
                # the shortlist against independent opponent draws.
                pool=np.vstack([original,best,policies])
                metrics=rank(pool,[generator(4096,best,r,4+i%2) for i,r in enumerate(rivals)])
                valid=(metrics[:,3]>=.022)&(metrics[:,1]<=metrics[0,1]+.015)&(metrics[:,2]<=metrics[0,2]+.005)
                short=[j for j in np.argsort(-metrics[:,0]) if j>=2 and valid[j] and guard(pool[j])][:4]
                finalists=pool[[0,1]+short]
                scores=rank(finalists,[generator(8192,r,best,5-i%2) for i,r in enumerate(rivals)])
                good=(scores[:,3]>=.022)&(scores[:,1]<=scores[0,1]+.015)&(scores[:,2]<=scores[0,2]+.005)
                win=int(np.argmax(np.where(good,scores[:,0],-np.inf)))
                accept=win>=2 and scores[win,0]>max(scores[0,0],scores[1,0])+.0002
                if accept:
                    best=finalists[win].copy()
                    archive=(archive+[best])[-18:]
                    np.save(folder/f'candidate-{epoch:06}.npy',best,allow_pickle=False)
                out.writerow([datetime.now().isoformat(timespec='seconds'),epoch,gpu.step,population,
                              *np.round([scores[0,0],scores[1,0],*scores[win]],7),int(accept),gpu.step*1024])
                stream.flush()
                if epoch==1 or accept or epoch%100==0:
                    print(datetime.now(),epoch,round(scores[win,0],6),'promoted' if accept else 'hold',flush=True)
    finally:
        gpu.close()

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('folder',type=Path)
    parser.add_argument('--until',required=True,type=datetime.fromisoformat)
    parser.add_argument('--seed',type=int,default=490126)
    parser.add_argument('--population',type=int,default=32,choices=(8,16,32,64))
    parser.add_argument('--epochs',type=int,default=0)
    parser.add_argument('--field',action='store_true')
    parser.add_argument('--feasible',action='store_true')
    parser.add_argument('--reports',action='store_true')
    parser.add_argument('--inputs',type=Path)
    parser.add_argument('--initial',type=Path)
    args=parser.parse_args()
    if args.field:
        field=load_domain()
    if args.inputs:
        if not args.feasible or args.reports:
            parser.error('--inputs requires --feasible for footwork')
        from contexts import load
        contexts=load(args.inputs)
    if args.reports:
        from reports import team_sample,team_guard
        run(args.folder,args.until.timestamp(),args.seed,args.population,args.epochs,args.initial,
            False,team_sample,team_guard,'ModelWeights')
    else:
        run(args.folder,args.until.timestamp(),args.seed,args.population,args.epochs,args.initial,args.feasible)
