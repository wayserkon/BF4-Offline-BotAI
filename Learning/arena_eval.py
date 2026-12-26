"""Matched, fixed-seed evaluation of frozen local policies. No training or promotion."""
from arena import Arena,HELD,Path,initial,maps,np,scores,write,busy,mirror,SIZE
import argparse

def benchmark(server,paths,output):
    if busy():raise RuntimeError('game has priority')
    models={}
    for path in paths:
        with np.load(path,allow_pickle=False) as a:w=a['w']
        if w.shape!=(SIZE,) or not np.all(np.isfinite(w)) or not np.allclose(w,mirror(w)):
            raise ValueError('incompatible actor')
        if path.parent.name in models:raise ValueError('use distinct folders')
        models[path.parent.name]=w
    foe=initial()
    cases=[('push',foe,2),('rule',foe,3)]+[(label,w,4) for label,w in models.items()]
    g=Arena(1024)
    summary={}
    try:
        for name in HELD:
            grid=maps(server,[name])
            summary[name]={}
            for label,w,mode in cases:
                if busy():raise RuntimeError('game has priority')
                rows=[scores(g.play(name,grid,w,foe,seed,mode)) for seed in range(98207,98215)]
                mean={k:np.mean([r[k] for r in rows],axis=0).tolist() for k in rows[0]}
                summary[name][label]=mean
                print(name,label,*[round(mean[k],3) for k in ('reward','control','contact','losses')])
    finally:g.close()
    write(output,summary)

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('server',type=Path);p.add_argument('output',type=Path)
    p.add_argument('models',type=Path,nargs='+')
    a=p.parse_args()
    benchmark(a.server,a.models,a.output)
