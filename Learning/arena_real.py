"""Audit selected vs accepted plans. Conservative on-policy update on real decisions."""
import csv,argparse
from pathlib import Path
from field15 import segment
from arena import Arena,policy,validate,np,write,export,SIZE,ACTIONS,mirror

def extract(block,w):
    plans={};results={}
    for line in block.splitlines():
        if b' v2D ' not in line and b' v2R ' not in line:continue
        fields=line[9:].split()
        if fields[0] not in (b'v2D',b'v2R'):continue
        plan=fields[0]==b'v2D'
        store=plans if plan else results
        key=tuple(map(int,fields[1:3]))
        a=np.array(fields[3:],float)
        if len(a)!=(25 if plan else 11) or not np.isfinite(a).all() or key in store:
            raise ValueError('bad record or duplicate key')
        store[key]=a
    if results.keys()-plans.keys() or not results:raise ValueError('no valid paired decisions')
    keys=sorted(results)
    plan=np.stack([plans[k] for k in keys]);r=np.stack([results[k] for k in keys])
    x=np.zeros((len(plan),32),'f');x[:,:16]=plan[:,5:21];x[:,28:]=plan[:,21:];x[:,16:19]=plan[:,2:5];x[:,20]=1
    validate(x,w)
    if (not np.isin(plan[:,1],[1,2]).all() or (r[:,0]>360).any() or (r[:,0]<=0).any()
        or not np.isin(r[:,5:],[0,1]).all() or np.any((r[:,3:5]<0)|(r[:,3:5]>1))):
        raise ValueError('invalid outcome')
    # Includes vetoes. Discarding vetoed choices would bias the action distribution.
    forward=np.clip(r[:,1:3]/14,-1,1)
    x[:,19]=(.22*forward[:,0]+.19*forward[:,1]+.08*forward.min(1)+.13*r[:,5]+
              .11*r[:,6]+.12*r[:,5]*r[:,6]-.4*r[:,3]-.26*r[:,4]-.18*r[:,7]-.12*r[:,8]
              -.06*(1-r[:,9])+.12*r[:,10]-.04*(x[:,17]>=5))
    return x,r,plan[:,1].astype(int),np.array(keys),len(plans)-len(keys)

def report(x,r,teams,keys,missing):
    def metrics(k):
        return dict(n=int(k.sum()),accepted=int(r[k,9].sum()),changed=int(r[k,10].sum()),contact=int(r[k,5].sum()),
                    losses=int(r[k,7].sum()),mutual=int((r[k,5]*r[k,6]).sum()),
                    forward=round(float(r[k,1].mean()),3) if k.any() else None)
    masks=x[:,16].astype(int)
    both=(masks&12)==12
    return dict(n=len(x),pending=missing,teams=np.bincount(teams,minlength=3)[1:].tolist(),
                available=[int(((masks>>a)&1).sum()) for a in range(7)],
                both_open=np.bincount(x[both,17].astype(int),minlength=7).tolist(),
                complete=int((r[:,0]==360).sum()),bots=len(set(keys[:,1])),
                actions={a:metrics(x[:,17]==j) for j,a in enumerate(ACTIONS)})

def fit(sets,w):
    # Equal influence per map and side. Do not concatenate overlapping
    # six-second windows into fictitious episodes or infer kill ownership.
    features=[];advantages=[]
    for x,r,teams,keys,_ in sets:
        if len(x)<80 or min(np.bincount(teams,minlength=3)[1:])<15:
            raise ValueError('insufficient real samples')
        a=x[:,19].copy()
        for side in [1,2]:
            k=teams==side
            a[k]=(a[k]-a[k].mean())/max(.12,a[k].std())*(len(x)/2/k.sum())
        features.append(x);advantages.append(a/len(x))
    x=np.vstack(features)
    adv=np.concatenate(advantages)*len(x)/len(sets)
    old=policy(x,w)
    state=dict(w=w.copy(),m=np.zeros_like(w),v=np.zeros_like(w),updates=0,
               symmetric=bool(np.allclose(w,mirror(w),atol=1e-6)))
    gpu=Arena(max(64,(len(x)+23)//24))
    try:kl=gpu.update(state,x,adv,.00065,epochs=4)
    finally:gpu.close()
    if not state['updates'] or kl>.018:raise ValueError('update too large')
    new=policy(x,state['w'])
    return state['w'],dict(n=len(x),kl=kl,changes=int((old.argmax(1)!=new.argmax(1)).sum()))

def panel(folder,output,metrics):
    # Keep only the latest series in the launcher. Never count old rows again.
    rows=list(output.values())
    n=sum(d['n'] for d in rows)
    both=np.sum([d['both_open'] for d in rows],axis=0)
    names={'XP3_MarketPl':'红桥市场','MP_Prison':'极地监狱'}
    maps=[k.split('-',1)[1] for k in output]
    title='、'.join(names.get(k,k) for k in maps) if len(maps)<=2 else f'{len(rows)} 场无人测试'
    level=[sum(d['actions'][a][key] for d in rows for a in ['up','down']) for key in ['n','changed']]
    lines=[f'最近一组  {title}    ·    {n} 条反馈',
           f'左绕 {both[2]} 次，右绕 {both[3]} 次（两侧均可走）    换层达标 {level[1]}/{level[0]}',
           '已生成微调候选，尚未用于日常对局。' if metrics else '仅验证，未微调。']
    tmp=folder/'real.txt.tmp'
    tmp.write_text('\n'.join(lines),encoding='utf8')
    tmp.replace(folder/'real.txt')

def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('log',type=Path);p.add_argument('trial',type=Path)
    p.add_argument('--fit',action='store_true')
    a=p.parse_args()
    folder=a.trial/'matches'
    with np.load(a.trial/'policy.npz',allow_pickle=False) as state:w=state['w']
    if w.shape!=(SIZE,):raise ValueError('model dimensions')
    output={};sets=[];assignments={};learning=[]
    roles=a.trial/'module'/'roles.npy'
    if roles.exists():
        from arena_posts import audit,adapt,display
        role_weights=np.load(roles,allow_pickle=False)
    with (folder/'summary.csv').open(encoding='utf-8-sig') as f:
        for n,row in enumerate(csv.DictReader(f),1):
            if row['bots']!='64' or row['player_hit_events'] not in ('','0'):
                raise ValueError('expected unattended trial')
            block=segment(a.log,row)
            data=extract(block,w)
            key=str(n)+'-'+row['map']
            if roles.exists():
                assignments[key],eligible=audit(block,role_weights)
                if eligible is not None:learning.append(eligible)
            output[key]=report(*data)
            print(key,output[key])
            np.savez_compressed(a.trial/(key+'.npz'),x=data[0],results=data[1],teams=data[2],keys=data[3])
            sets.append(data)
    if not sets:raise ValueError('no completed trial')
    write(a.trial/'report.json',output)
    if assignments:
        write(a.trial/'assignments.json',assignments)
        adjusted=None
        if a.fit and learning:
            adjusted=adapt(learning,role_weights)
            if adjusted is not None:np.save(a.trial/'real_roles.npy',adjusted)
        display(a.trial.parent,list(assignments.values()),adjusted is not None)
    metrics=None
    if a.fit:
        new,metrics=fit(sets,w)
        print(metrics)
        np.savez(a.trial/'real.npz',w=new)
        export(a.trial/'real.h',new)
        write(a.trial/'update.json',metrics)
    panel(a.trial.parent,output,metrics)

if __name__=='__main__':main()
