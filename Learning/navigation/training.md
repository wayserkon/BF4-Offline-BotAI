# 离线导航训练与跨图评测

对应 [N01、N02、T01、T04](../开发目标.md)。本轮用历史步兵轨迹训练低位移风险模型，并让一个局部导航策略在 NAV5 三维图上练习到达目标。监狱的预测有改善，地铁改善很小，红桥市场的预测比固定概率更差。候选模型仅供离线研究，未装入游戏。新录制的对局只用于外测，游戏里的士兵没有执行这两套候选模型。

## 复现

使用 Python 3.10 和 NumPy 1.26.4，在仓库根目录运行。不需要 GPU、启动游戏或修改游戏目录。先用合成小图测试有向边、临时封路、错层、超时、回放、样本过滤、重复数据、策略学习与冻结评测。

```powershell
python .\Learning\navigation\test_training.py
```

完整复现还需要本地对应版本的 NAV5 缓存和完整对局 CSV。设定环境变量 `$env:BF4_GAME` 指向游戏目录。历史样本来自 flow156，目录名中的前缀 phase 在命令中拼接。新采样参考[实时采样说明](live.md)。若另用自己的数据，替换文件列表，按完整对局划分训练和验证。脚本会拒绝字节相同的副本，并在存在 trace.map 时检查地图和模式。不要把同一局剪成两份，或把外测局混入训练。旧记录没有标签时需自行核对地图。

```powershell
$adv = Join-Path $env:BF4_GAME 'OfflineAI\Server'
$study = "$env:LOCALAPPDATA\BF4Offline\tests\engagement-v1\flow156\stock-walk"
$cache = "$env:LOCALAPPDATA\BF4Offline\research\R56\navigation-v1"
$out = Join-Path $cache ("run156-" + (Get-Date -Format yyyyMMdd-HHmmss))
$train = 'baseN2','baseRepeatN2','clearN2','confirmN2','riseN2','riseRepeatN2','ordersN3','prisonFollowN3' |
    ForEach-Object { "$study\phase$_\trace.csv" }
$hold = 'prisonEscortN3','prisonTrackN3' | ForEach-Object { "$study\phase$_\trace.csv" }
$test = 'metroBaseN3','metroPassN3','metroLinkN3','metroTrackN3','metroEscortN3' |
    ForEach-Object { "$study\phase$_\trace.csv" }
$prison = "$adv\BotMod_nav5_MP_Prison_ConquestLarge0.bin"
$metro = "$adv\BotMod_nav5_XP0_Metro_ConquestLarge0.bin"
$market = "$adv\BotMod_nav5_XP3_MarketPl_ConquestLarge0.bin"
python .\Learning\navigation\train.py --grid $prison --train @train --holdout @hold `
    --transfer $metro --transfer-trace @test --preview-grid $market `
    --seed 156 --queries 12 --actor-episodes 2048 --out $out
```

输出写入新目录，已有目录不会被覆盖。`policy.npz` 保存风险预测参数。`metrics.json` 保存种子、训练先验、分局窗口数、地图及模型散列、测试结果和预览路线。`actor.npz` 保存局部策略及特征顺序，省略 `--actor-episodes` 时跳过这项训练。原始轨迹、地图和生成物请留在本机。新录制的四局在确认各自 eval.txt 出现 120 秒、30 对 30 的结束结果且文件写完后执行冻结评估。下列命令仅打印结果。

```powershell
python .\Learning\navigation\train.py --grid $prison --score $out "$cache\prison1\trace.csv"
python .\Learning\navigation\train.py --grid $metro  --score $out "$cache\metro1\trace.csv"
python .\Learning\navigation\train.py --grid $market --score $out "$cache\market1\trace.csv"
python .\Learning\navigation\train.py --grid $market --score $out "$cache\market2\trace.csv"
```

## 训练目标和验证口径

1. 按槽位、生命和阵营分段，剔除采样中断和瞬移，使用 4 Hz 下互不重叠的 13 帧窗口。只计入持续约 3 秒、起点水平目标距离至少 8 米、全程导航模式为 3、血量稳定、无交敌、手动动作、驻守、掩护、补给或放置标记的片段。丢弃目标未知的起点。水平 2 米、垂直 0.8 米以内选择最近三维节点。起终点三维净位移小于 3 米且窗口内高度跨度小于 1.6 米，记作一次低位移。此标签也会覆盖合理折返、拥堵或改变目标，不能据此判定撞墙。
2. [train.py](train.py) 使用单层图卷积和逻辑回归输出头。9 个局部特征涵盖连通度、对向出口、可逆通路、高差和同格层数，再聚合有向邻居均值，经 12 个 tanh 隐藏单元输出概率。全批次 Adam 训练 100 轮。推理仅需 NAV5 拓扑与高差，输入不含绝对坐标、地图名、士兵 ID 和未来信息。固定基线统一采用监狱训练集 947 / 11,474 的低位移比例。Brier 是概率预测的均方误差，越低越好，AUC 为 0.5 时排序接近随机。
3. [env.py](env.py) 提供 reset、step、合法动作掩码、临时封闭有向边及回放。A* 基线按三维距离计费，学习版将距离乘以 `1 + 3 × 目的节点预测风险`。搜索上限 12,000 个节点。仅在两条路径都有结果时逐边回放检查。`metrics.json` 的 routes 中每张图最多保留三组对比，优先展示有改变及高差大的路线。baseline 和 learned 使用紧凑节点编号，原始编号通过 `grid.ids` 查询。示例不是随机抽样统计，模拟回放奖励也不能独立验证模型。
4. 独立的局部策略采用 REINFORCE，按训练集观测的节点低位移频率加两次均值先验平滑来设置训练代价。到达奖励 20，未到惩罚 20，扣除行程和重复访问代价，延迟回报折扣为 0.96。策略只观察下一步的距离收益、高差收益、是否访问过、预测风险、出口数量和转向连续性。共训练 2,048 回合。测试阶段每组随机抽取最多 256 个成功移动超过 10 米且两端都能投影的真实窗口，用同一批起终点在静态图上比较，每回合最多 24 步。基线总选最接近终点的合法邻居，训练策略选最高分邻居，双方均不调用 A*。

## 2026-12-27 结果

风险模型 SHA-256 为 `9fff9d60cacc8b4786685eede6f876d0598c3f772bb299eafbf3cefa8b9aadc2`，启用附加策略训练前后相同。相同环境、种子和输入下重跑一次，两个权重文件与评测 JSON 都逐字节一致。监狱 8 局训练数据中 11,482 个窗口有 11,474 个起点匹配。

| 对局 | 起点匹配 / 有效窗口 | 低位移 | Brier 基线 → 模型 | AUC |
|---|---:|---:|---:|---:|
| 监狱留出 2 局 | 2,830 / 2,830 | 216 | 0.07054 → 0.06365 | 0.7322 |
| 地铁跨图 5 局 | 8,167 / 8,485 | 1,469 | 0.15699 → 0.15543 | 0.6148 |
| prison1 | 1,454 / 1,455 | 102 | 0.06538 → 0.06026 | 0.7218 |
| metro1 | 1,591 / 1,662 | 267 | 0.14693 → 0.14522 | 0.6362 |
| market1 | 1,270 / 1,284 | 134 | 0.09491 → 0.10684 | 0.5280 |
| market2 | 1,228 / 1,228 | 130 | 0.09520 → 0.10465 | 0.5210 |

market1 为旧采样器，缺 hold、cover、give、place 四列，冻结评估会明确输出 omitted_filters。训练和常规留出评测会拒绝缺列的文件。红桥结果存在口径差异，仍应视为未通过。补齐字段的 market2 同样未通过。每张图的完整外测只有一局，局内窗口相互关联，微小差值不能说明可靠提升。

| 局部策略测试 | 24 步内到达，基线 → 训练 | 曾重复访问节点，基线 → 训练 |
|---|---:|---:|
| 监狱留出 | 249 → 251 | 7 → 7 |
| 地铁跨图 | 234 → 237 | 22 → 23 |
| prison1 | 248 → 254 | 8 → 6 |
| metro1 | 234 → 236 | 22 → 21 |
| market1 | 244 → 245 | 10 → 10 |
| market2 | 246 → 249 | 10 → 11 |

以上各行分母均为 256 回合。地铁留出集和红桥第二局出现回访的回合数增加。成功穿越的短途端点偏向容易路线，不能代表长时脱困、分流或楼梯转向。另做的 A* 路径对照，监狱 12 组均可回放，改变 8 组。地铁 12 组中有 11 组可回放，改变 9 组，1 组未在预算内找到完整对照。红桥从静态图生成的 12 组预览路线均改变，不参与实测计分。

尚未模拟动态碰撞、可破坏墙、交互门、电梯、战斗和其他士兵阻挡。下一轮需要红桥更多独立样本、地下出口分层对照、转向射线与同伴占用，并在游戏里独立测量到达耗时、折返、错层、拥堵和帧时间。当前结果不能证明日常版的游戏行为或性能已有变化。
