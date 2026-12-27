"""Add per-map v1.5 diagnostics to the existing offline comparison."""
from pathlib import Path
import argparse
from collections import Counter
import csv
from html import escape
from field15 import analyze,segment
from compare_trials import render

NAMES={'MP_Prison':'极地监狱','XP3_Prpganda':'政宣口号','MP_Siege':'上海之围',
       'XP0_Metro':'地铁行动','MP_Resort':'度假胜地'}


def report(log,directory):
    with (directory/'summary.csv').open(encoding='utf-8-sig') as source:
        matches=list(csv.DictReader(source))
    results={}
    for row in matches:
        counters=Counter(analyze(segment(log,row)))
        if not counters['kit']:
            raise ValueError('Missing field diagnostics')
        for key in ('rescue_runs','at_body','released','same_body_returns','near_redeploys'):
            counters[key]=int(row[key])
        results[row['map']]=counters
    results['合计']=sum(results.values(),Counter())
    return results


def evidence(results):
    title='时序协作版' if results['合计']['pace'] else '提前枪与协作版'
    cards=[f'<h2>{title}全部测试地图</h2><p>下表固定显示{title}。动作统计包括开服准备期，接触频率按上面的公共地图和时间窗口单独计算。</p>']
    def table(title,labels,fields,note):
        cards.append('<section style="overflow:auto"><h2>'+title+'</h2><table style="min-width:560px"><thead><tr><th>地图</th>')
        cards.extend('<th>'+s+'</th>' for s in labels)
        cards.append('</tr></thead><tbody>')
        for key,c in results.items():
            cards.append('<tr><td>'+escape(NAMES.get(key,key))+'</td>')
            cards.extend(f'<td>{c[x]}</td>' for x in fields)
            cards.append('</tr>')
        cards.append('</tbody></table><small>'+note+'</small></section>')
    if results['合计']['pace']:
        table('时序推进',['决策','满四次观察','放慢','持枪推进','冲刺','改变原速度','烟区'],
              ['pace','pace_history_4','pace_plan_0','pace_plan_1','pace_plan_2','pace_changed_1','pace_smoke_1'],
              '决策按 24 帧间隔统计。观察不足四次时用首次观测补齐。紧急动作可以覆盖推进选择。')
        table('推进后 1.2 秒',['可跟踪','前进 ≥ 2 米','出现目标','生命下降','跟踪中断'],
              ['followup','followup_forward_2m','followup_contact_1','followup_hurt_1','interrupted'],
              '只在无人测试期间记录，跟踪期间不重复起算。前进量为沿原方向的位移，期间可能发生其他动作。')
        c=results['合计']
        cards.append('<section style="overflow:auto"><h2>不同选择的后续表现</h2>'
                     '<table style="min-width:560px"><thead><tr><th>动作</th><th>烟区决策</th><th>其他决策</th>'
                     '<th>可跟踪</th><th>前进 ≥ 2 米</th><th>出现目标</th><th>生命下降</th></tr></thead><tbody>')
        for i,name in enumerate(('放慢','持枪推进','冲刺')):
            prefix=f'plan_{i}_'
            data=[c[f'smoke_1_plan_{i}'],c[f'smoke_0_plan_{i}'],c[f'followup_plan_{i}']]
            data.extend(c[prefix+k] for k in ('progress','contact','hurt'))
            cards.append('<tr><td>'+name+'</td>'+''.join(f'<td>{v}</td>' for v in data)+'</tr>')
        cards.append('</tbody></table><small>汇总本版全部地图。按跟踪开始时的选择分组，'
                     '不同局势触发不同选择，不能据此推断某个动作更安全。</small></section>')
        table('绕行后 3 秒',['学习样本','离开 ≥ 3 米','靠近目标 ≥ 2 米'],
              ['detour','away_3m','detour_forward_2m'],
              '每局从零开始学习。中途交火、换目标或更换角色等中断不作为训练样本。两项位移可重叠。')
    if results['合计']['pistol_request'] or results['合计']['knife_choice']:
        table('近身交战',['切手枪','已切手枪','手枪扣弹','切主武器','已切主武器','切回失败','选近战'],
              ['pistol_request','pistol_ready','pistol_debit','primary_request','primary_ready','primary_failed','knife_choice'],
              '扣弹按切换后首次观察到弹药减少统计。动作可能被打断。近战仅统计选择，击杀另查服务器事件。')
    if any(k.startswith('gear_') for k in results['合计']):
        table('地面配备',['信标扣减','信标实体','T-UGS 扣减','T-UGS 实体','绊雷扣减','M15 扣减','MP-APS 扣减','提前恢复'],
              ['gear_beacon_debit','gear_beacon_entity','gear_TUGS_debit','gear_TUGS_entity',
               'gear_claymore_debit','gear_M15_debit','gear_MP-APS_debit','gear_restore'],
              '扣减按实际库存统计。实体按关联事件计数。提前恢复仅在记录了连续两次主武器就绪时统计。')
    table('提前枪',['开火指令','主武器扣弹','烟区','声音','标记','队友报点'],
          ['prefire','counter_0_mask_1','prefire_smoke_1','prefire_source_2','prefire_source_3','prefire_source_4'],
          '主武器扣弹只表示指令后短时间内弹药减少，可能包含后续正面交火。烟区由人机投掷位置推算。情报来源还包括自己目击和友军倒地。')
    table('投掷物消耗',['指令','爆炸','烟雾','燃烧','闪光','照明棒'],
          ['release']+[f'counter_{i}_mask_64' for i in range(1,6)],
          '五类均按投掷物槽位扣减计数。扣减无法确认最终落点、爆炸或遮挡效果。')
    table('小队支援',['接单','送医','送弹','主动丢包','回血观察','补弹观察'],
          ['assigned','delivery_kind_2','delivery_kind_1','offer','gain_kind_2','gain_kind_1'],
          '送医和送弹按到达后的投放指令统计。资源变化也可能来自地图补给及自然恢复。')
    table('电击救援',['出发','取出电击器','放电','原士兵起身','附近重部署'],
          ['rescue_runs','at_body','released','same_body_returns','near_redeploys'],
          '重新部署不计入救活。伤员由引擎确认恢复，未启用有崩溃记录的强制复活调用。')
    table('短距离脱困',['转向尝试','完成观察','移出 3 米','抵达侧路点','受困重部署'],
          ['escape_start','escape_end','escaped_3m','escape_end_reached_1','trapped'],
          '一次受困可能尝试多次。移出 3 米与抵达侧路点可能同时发生，无法据此判断后续整条路线是否畅通。')
    return '\n'.join(cards)


if __name__=='__main__':
    p=argparse.ArgumentParser()
    for key in ('log','baseline','candidate','output'):
        p.add_argument(key,type=Path)
    args=p.parse_args()
    metrics=report(args.log,args.candidate)
    render([args.baseline,args.candidate],args.output,evidence(metrics))
    print(dict(metrics['合计']))
