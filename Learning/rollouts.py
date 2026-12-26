"""Join anonymous cooperative actions with fixed-horizon BF4 server outcomes."""
import argparse
import csv
import hashlib
from pathlib import Path
import re
from network import np
from field15 import segment

# A = step, actor, partner, side, mask, prior, decision, probabilities 3,
#     local observation 16, partner health. R = step, actor, outcome 9.
# Outcome = advance, partner advance, final gap, two damage fractions,
#           two fight flags, two lost-body flags.
def parse(block,evaluation=False):
    tag=b'coopV' if evaluation else b'coopA'
    actions,results={},{}
    for line in block.splitlines():
        if b' coop' not in line:continue
        tok=line[9:].split()
        if not tok or tok[0] not in (b'coopA',b'coopR',b'coopV'):continue
        if tok[0] not in (tag,b'coopR'):raise ValueError('Training and evaluation mixed')
        a=tok[0]==tag
        row=np.array([float(x) for x in tok[1:]])
        if len(row)!=(27 if a else 11) or not np.isfinite(row).all():
            raise ValueError('Truncated or invalid record')
        key=(int(tok[1]),int(tok[2]))
        store=actions if a else results
        if key in store:raise ValueError('Duplicate record')
        store[key]=row
    if not actions or results.keys()-actions.keys():raise ValueError('Unpaired rollout')
    paired=sorted(results)
    if len(paired)<.9*len(actions):raise ValueError('Too many missing outcomes')
    a=np.stack([actions[k] for k in paired])
    r=np.stack([results[k][2:] for k in paired])
    check(a,r)
    return a,r,len(actions)-len(paired)


def check(a,r):
    if (a.ndim!=2 or a.shape[1]!=27 or r.shape!=(len(a),9) or not len(a)
        or not np.isfinite(a).all() or not np.isfinite(r).all()):
        raise ValueError('Shape or finite check failed')
    f,i,j,t,mask,prior,act=a[:,:7].T
    p,x=a[:,7:10],a[:,10:26]
    if (np.any(a[:,:7]!=np.floor(a[:,:7])) or np.any(f<1) or
        np.any((i<0)|(j<0)|(i>=64)|(j>=64)|(j==i)) or not np.isin(t,[1,2]).all() or
        not np.isin(mask,[0,1]).all() or not np.isin(a[:,5:7],[0,1,2]).all() or
        np.any((mask==1)&((act==0)|(prior==0)|(p[:,0]!=0))) or
        np.any(p<0) or np.max(abs(p.sum(1)-1))>1e-5 or
        np.any(p[np.arange(len(a)),act.astype(int)]<=0) or
        np.any(x>1) or np.any(x[:,8]<-1) or np.any(np.delete(x,8,axis=1)<0) or
        np.any((a[:,26]<=0)|(a[:,26]>150)) or np.any(abs(r[:,:2])>7.01) or
        np.any(r[:,2]<0) or np.any((r[:,3:5]<0)|(r[:,3:5]>1)) or
        not np.isin(r[:,5:],[0,1]).all()):
        raise ValueError('Inconsistent action, observation or result')


def archive(log,folder,evaluation=False):
    prefix='eval' if evaluation else 'train'
    with (folder/'summary.csv').open(encoding='utf-8-sig') as src:
        rows=list(csv.DictReader(src))
    if not rows:raise ValueError('No completed maps')
    for n,row in enumerate(rows,1):
        if row['bots'] not in ('60','62','64') or row['mode']!='policy' or not re.fullmatch(r'[A-Za-z0-9_]+',row['map']):
            raise ValueError('Expected a 30v30 to 32v32 policy trial')
        data=segment(log,row)
        if row.get('player_hit_events') not in ('','0',None):raise ValueError('Unexpected player')
        a,r,dropped=parse(data,evaluation)
        if np.any(a[:,1:3]>=int(row['bots'])):raise ValueError('Invalid roster slot')
        more={}
        score=folder/f"{n}-{row['map']}.scores"
        if score.exists() or b' coopD ' in data:
            from horizon import delayed
            long,stats=delayed(data,a,score)
            more=dict(horizon=long,proxy=stats)
        dest=folder/f"{prefix}-{n}-{row['map']}.npz"
        np.savez_compressed(dest,a=a,r=r,kind=prefix,source=hashlib.sha256(data).hexdigest(),**more,
                            module=(folder/'module.sha256').read_text(encoding='utf-8-sig').strip())
        print(dest.name,len(a),'paired',dropped,'unmatched',np.bincount(a[:,6].astype(int),minlength=3))


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('log',type=Path)
    p.add_argument('folder',type=Path)
    p.add_argument('--eval',action='store_true')
    args=p.parse_args()
    archive(args.log,args.folder,args.eval)
