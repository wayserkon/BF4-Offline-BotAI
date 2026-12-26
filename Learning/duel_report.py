"""Aggregate paired trials only. No inference that overlapping windows are independent."""
from pathlib import Path
import argparse,json

def report(results):
    rows=[];seen=set()
    for folder in results:
        pair=json.loads((folder/'result.json').read_text())['matches']
        if sorted(g['side'] for g in pair)!=[1,2] or len({(g['map'],g['seconds']) for g in pair})!=1:
            raise ValueError('need both sides under the same settings')
        for g in pair:
            if g['start'] in seen:raise ValueError('duplicate match')
            seen.add(g['start']);rows.append(g)
    if not rows or len({g['policy'] for g in rows})!=1:
        raise ValueError('only one evaluated policy per report')
    def stats(team):
        samples=sum(r[team]['n'] for r in rows)
        result={k:sum(r[team][k]*r[team]['n'] for r in rows)/samples for k in ('distance','contact','lost','stalled','flag')}
        return dict(n=samples,**result)
    kills=sum(r['kills'] for r in rows);opp=sum(r['opponent'] for r in rows)
    return dict(games=len(rows),kills=[kills,opp],share=kills/max(1,kills+opp),
        wins_by_kills=sum(r['kills']>r['opponent'] for r in rows),
        candidate=stats('player'),reference=stats('reference'))

def summary(q):
    a,b=q['candidate'],q['reference']
    k,l=q['kills']
    return [f"本地 {q['games']} 局分边对抗    /    新版与上游步兵",
        f"合计击杀 {k} 比 {l}，不代表整局胜率。",
        f"有反馈的移动决策 {a['n']} 比 {b['n']} 次",
        f"位移低于 1 米  {a['stalled']:.1%} 比 {b['stalled']:.1%}",
        f"平均位移  {a['distance']:.1f} 比 {b['distance']:.1f} 米",
        f"接敌窗口  {a['contact']:.1%} 比 {b['contact']:.1%}",
        "双方共用服务器、装备和底层寻路。","包含战术、移动与射击改动，无法单独归因于训练。"]

if __name__=='__main__':
    parser=argparse.ArgumentParser()
    parser.add_argument('results',nargs='+',type=Path)
    parser.add_argument('--panel',type=Path)
    args=parser.parse_args()
    q=report(args.results)
    print(json.dumps(q))
    if args.panel:
        args.panel.mkdir(exist_ok=True,parents=True)
        (args.panel/'space-details.txt').write_text('\n'.join(summary(q)),encoding='utf8')
        (args.panel/'space-real.txt').write_text('\n'.join(summary(q)[:3]),encoding='utf8')
