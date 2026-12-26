"""Compare deterministic trials, and separately show the training evidence."""
from html import escape
from compare_trials import render
from field_report import NAMES
from mappo import load,describe,logits,softmax,np,Path,argparse,read_actor


def table(title,labels,rows,caption):
    head=''.join('<th>'+escape(k)+'</th>' for k in labels)
    body=''.join('<tr>'+''.join('<td>'+escape(str(v))+'</td>' for v in row)+'</tr>' for row in rows)
    return (f'<section style="overflow:auto"><h2>{title}</h2><table style="min-width:625px"><thead>'
            f'<tr>{head}</tr></thead><tbody>{body}</tbody></table><small>{caption}</small></section>')


def evidence(folders,evaldir,w):
    samples=[]
    for index,folder in enumerate(folders,1):
        paths=sorted(folder.glob('train-*.npz'))
        for path,b in zip(paths,load(paths)):
            name=path.stem.split('-',2)[2]
            samples.append([index,NAMES.get(name,name),len(b.a),int((b.successor>=0).sum()),b.paired,
                            *(int((b.a[:,3]==j).sum()) for j in (1,2))])
    rows=[]
    outcomes=[]
    paths=sorted(evaldir.glob('eval-*.npz'))
    for path,b in zip(paths,load(paths,'eval')):
        key=path.stem.split('-',2)[2]
        name=NAMES.get(key,key)
        a,r=b.a,b.r
        pred=softmax(logits(a,w))
        if np.max(abs(pred-a[:,7:10]))>.002 or np.any(a[:,6]!=a[:,7:10].argmax(1)):
            raise ValueError('Unexpected evaluation policy')
        moves=np.bincount(a[:,6].astype(int),minlength=3)
        rows.append([name,len(a),int((a[:,5]!=a[:,6]).sum()),*moves])
        outcomes.append([name,f'{r[:,0].mean():.2f}',f'{r[:,1].mean():.2f}',
                        int((r[:,:2]>.5).all(1).sum()),int((r[:,5:7]>0).any(1).sum()),
                        int((r[:,3:5]>0).any(1).sum())])
        describe(b)
    return '\n'.join([
        table('实战训练样本',['批次','地图','样本','连续转移','有队友策略','阵营一','阵营二'],samples,
              '每条样本包含两名同队人机随后的状态。连续转移要求下一次仍与相同队友协作。有队友策略表示对方在此前 24 帧内也作出了模型决策。探索局不计入上面的版本对照。'),
        table('冻结权重后的选择',['地图','样本','改变原选择','短暂放慢','持枪推进','冲刺'],rows,
              '按已有完整反馈的样本统计。改变原选择指在同一输入下与旧版动作不同。仅按新策略执行，无法观察旧版在完全相同场景中的后果。'),
        table('选择后 0.4 秒',['地图','本人前进 / 米','队友前进 / 米','双人前进','至少一人交火','至少一人受伤或失去士兵'],outcomes,
              '距离为沿发起者行进方向的平均位移。双人前进要求两人都超过 0.5 米。交火按至少一人进入目标锁定状态统计。队友可能重复出现在不同样本中，不能视为独立对局。')])


if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('baseline',type=Path)
    p.add_argument('validation',type=Path)
    p.add_argument('actor',type=Path)
    p.add_argument('output',type=Path)
    p.add_argument('training',nargs='+',type=Path)
    args=p.parse_args()
    html=evidence(args.training,args.validation,read_actor(args.actor))
    render([args.baseline,args.validation],args.output,html)
