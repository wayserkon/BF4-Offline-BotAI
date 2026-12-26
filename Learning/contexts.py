"""Anonymous observer inputs from disposable bot-only trials."""
import argparse
import csv
import re
from pathlib import Path
from network import np

def read(path):
    if path.stat().st_size%32:
        raise ValueError('Partial trial record in '+path.name)
    raw=np.fromfile(path,dtype='<f4')
    if not len(raw) or len(raw)%8:
        raise ValueError('Missing or truncated trial '+path.name)
    rows=raw.reshape(-1,8)
    if (not np.isfinite(rows).all() or rows[:,:7].min()<0 or
        rows.max()>1 or rows[:,7].min() < -2 or
        ((rows[:,7]<0)&(rows[:,7]>-1)).any()):
        raise ValueError('Invalid advisor features')
    return rows

def completed(directory):
    with (directory/'summary.csv').open(encoding='utf-8-sig') as f:
        maps=[row['map'] for row in csv.DictReader(f)]
    if any(not re.fullmatch(r'[A-Za-z0-9_]+',name) for name in maps):
        raise ValueError("Invalid map name")
    return [directory/f"{i}-{name}.inputs" for i,name in enumerate(maps,1)]

def load(directory):
    files=completed(directory)
    if len(files)!=6 or len({p.stem.split('-',1)[1].lower() for p in files})!=6:
        raise ValueError("Use a completed series with six distinct maps")
    train,hold=[],[]
    for path in files:
        rows=read(path)
        duel=rows[rows[:,7]<0]
        if len(duel)<40:
            raise ValueError("Too few duel inputs in "+path.name)
        (train if int(path.stem.split('-')[0])%2 else hold).append(duel)
    return train,hold

def blocked_moves(x,a):
    return ((x[:,6]==0)&((a==1)|(a==3)))|((a==2)&((x[:,1]<.38)|(x[:,0]<.1)))

def compare(path,models):
    from league import forward
    rows=read(path)
    x=rows[rows[:,7]<0]
    print(path.stem,"reports",len(rows)-len(x),"duels",len(x))
    if not len(x):
        return
    for name,w in models.items():
        a=forward(w,x).argmax(1)
        blocked=blocked_moves(x,a)
        print(name, np.bincount(a,minlength=4),'blocked',round(100*blocked.mean(),2))

if __name__=='__main__':
    from league import read_weights
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('folder',type=Path)
    p.add_argument('candidates',nargs='*',type=Path)
    args=p.parse_args()
    weights={'launcher':read_weights()}
    weights.update({src.parent.name+'/'+src.stem:np.load(src,allow_pickle=False) for src in args.candidates})
    for path in completed(args.folder):
        compare(path,weights)
