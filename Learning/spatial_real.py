"""Pair only genuine server transitions with their complete spatial choice sets."""
from spatial import predict,gradient,np,Path,K,N,SIZE
from arena import write
from field15 import segment
import csv,argparse

def extract(block,w):
    plan={};opts={};result={}
    for line in block.splitlines():
        if line[9:13] not in (b'spD ',b'spX ',b'spR '):continue
        tag,f,i,*rest=line[9:].split()
        key=int(f),int(i)
        table,size={b'spD':(plan,5),b'spX':(opts,N),b'spR':(result,8)}[tag]
        if table is opts:key+=(int(rest.pop(0)),)
        row=np.array(rest,dtype='f')
        if len(row)!=size or key in table or not np.isfinite(row).all():raise ValueError('invalid record')
        table[key]=row
    if not result or result.keys()-plan.keys():raise ValueError('unpaired outcomes')
    keys=sorted(result)
    info=np.stack([plan[k] for k in keys]);end=np.stack([result[k] for k in keys])
    x=np.array([[opts[k+(j,)] for j in range(K)] for k in keys])
    if (np.max(abs(x))>1 or not np.isin(info[:,0],[1,2]).all() or not np.isin(info[:,1],np.arange(K)).all()
        or not np.isin(end[:,[1,2,3,4,6]],[0,1]).all() or (end[:,0]<=0).any() or (end[:,0]>360).any()
        or np.any(abs(end[:,5])>4) or np.any((end[:,7]<0)|(end[:,7]>1))):raise ValueError('range')
    p,_=predict(x,w)
    if np.max(abs(p[np.arange(len(p)),info[:,1].astype(int)]-info[:,2]))>.0001:
        raise ValueError('server probabilities differ')
    ok=end[:,6]==0
    return x[ok],info[ok],end[ok],len(plan)-len(keys)

def summary(info,r,missing):
    travel=info[:,3]>=4
    levels=abs(info[:,4])>=2.6
    return dict(n=len(info),pending=missing,team=[int(sum(info[:,0]==s)) for s in [1,2]],
        moved=int(sum(travel)),arrived=int(sum(r[travel,1])),vertical=int(sum(levels)),
        changed=int(sum(r[levels,4])),contacts=int(sum(r[:,2])),lost=int(sum(r[:,3])),
        gains=int(sum(r[:,5]>0)),losses=int(sum(r[:,5]<0)))

def fit(x,info,r,w):
    if len(x)<80 or min(np.bincount(info[:,0].astype(int),minlength=3)[1:])<20:return None
    # The selected node, height and arrival are diagnostics only. They earn no reward.
    rewards=.35*r[:,5]+.075*r[:,2]-.28*r[:,7]-.14*r[:,3]
    for s in (1,2):
        k=info[:,0]==s
        rewards[k]=(rewards[k]-rewards[k].mean())/max(.08,rewards[k].std())*(len(x)/2/k.sum())
    g=gradient(x,w,info[:,1].astype(int),rewards,0)
    new=w+g*(.035/max(.035,np.linalg.norm(g)))
    p,_=predict(x,w);q,_=predict(x,new)
    kl=float(np.mean(np.sum(p*np.log(p/q),1)))
    if not np.isfinite(kl) or kl>.01:raise ValueError('unstable update')
    return new,dict(n=len(x),kl=kl,changed=int(sum(p.argmax(1)!=q.argmax(1))))

def panel(root,results,updated):
    get=lambda field:sum(r[field] for r in results.values())
    lines=[f"自由选位    {get('n')} 条反馈    ·    {get('contacts')} 次接敌",
           f"目标距离至少 4 米    到位 {get('arrived')}/{get('moved')}    ·    高差达标 {get('changed')}/{get('vertical')}",
           '已生成实战微调候选。' if updated else '本批仅验证。']
    details=['自由选位    /    近两处据点','每次由模型比较 12 个可达位置，包含原地。','']
    for k,r in results.items():
        details.extend([k,f"有效反馈 {r['n']}    窗口未结束 {r['pending']}    双方 {r['team'][0]} / {r['team'][1]}",
            f"目标距离至少 4 米 {r['moved']}    到位 {r['arrived']}",
            f"目标高差至少 2.6 米 {r['vertical']}    实际达标 {r['changed']}",
            f"接敌 {r['contacts']}    角色失效 {r['lost']}",
            f"据点控制改善 {r['gains']}    恶化 {r['losses']}",''])
    details+=['同一据点可能同时影响多人。以上按决策计数。','实际到位和高差只用于评估，不直接给模型加分。']
    for name,rows in [('space-real',lines),('space-details',details)]:
        tmp=root/(name+'.tmp')
        tmp.write_text('\n'.join(rows),encoding='utf8')
        tmp.replace(root/(name+'.txt'))

if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('log',type=Path);p.add_argument('trial',type=Path)
    p.add_argument('--fit',action='store_true')
    args=p.parse_args();folder=args.trial
    with np.load(folder/'spatial.npz',allow_pickle=False) as ck:w=ck['w']
    records=[];report={}
    with (folder/'matches'/'summary.csv').open(encoding='utf-8-sig') as f:
        for n,row in enumerate(csv.DictReader(f),1):
            if row['bots']!='64' or row['player_hit_events'] not in ('','0'):raise ValueError('unexpected participants')
            x,info,r,missing=extract(segment(args.log,row),w)
            key=str(n)+'-'+row['map']
            report[key]=summary(info,r,missing)
            records.append((x,info,r))
            np.savez_compressed(folder/(key+'.npz'),x=x,info=info,outcome=r)
    if not records:raise ValueError('empty series')
    print(report);write(folder/'report.json',report)
    result=fit(*(np.vstack(t) for t in zip(*records)),w) if args.fit else None
    if result:
        np.savez(folder/'spatial_real.npz',w=result[0])
        write(folder/'update.json',result[1]);print(result[1])
    panel(folder.parent,report,bool(result))
