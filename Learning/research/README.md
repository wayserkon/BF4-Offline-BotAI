# BF4 离线人机研究索引

2026-12-27 · 本机客户端 179857 · 公开 EBX 176744 · 仅针对本机离线测试环境

[按功能查 80 个入口](topics.tsv) · [索引生成器](catalog.py) · [三维轨迹核验](layers.py) · [离线浏览器生成器](browser.py)

## 步兵开镜输入

2026-12-29 · F04。核对本地保存的公开 EBX 176744 快照。[VeniceSoldierInputMapping 第 377–381 行](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/gameplay/Input/VeniceSoldierInputMapping_offset_.txt#L377-L381)将 `ConceptZoom` 映射到 1018302687，与 [开火](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/gameplay/Input/VeniceSoldierInputMapping_offset_.txt#L176-L180) 分开。固定版本的离线 Mod 上游只在动作扫描排除表里列出该开镜编号。适配器通过已有步兵输入接口发送，回读值仅描述按键状态。姿态、瞄具倍率、弹道和观战画面仍需分别验证。见[同局记录](../观战录制.md#独立开镜决策)。

## 范围与使用

[GreyDynamics/BF4_EBX](https://github.com/GreyDynamics/BF4_EBX/tree/4e19b479df7294c70744fedf762575bdef9c6db8) 的 [DataVersion](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/DataVersion_offset_.txt) 标明 176744。仓库说明对应 2016 年 R56 服务端。已完整读取这一快照的 120,164 个文件。120,161 个以 `_offset_.txt` 结尾，其中 10 个空文件。按行首十六进制标号后的第一个英文标识符建立索引，共 10,304 个不同名称和 4,142,558 条去重的名称与文件关联。索引词包含类型、字段和数组标记。嵌套结构、同名字段、引用关系和覆盖配置仍需回到原文核对。文本里的数据位置不能直接当作本地运行对象的字段地址。

这份资料覆盖公开数据快照和下方列出的社区项目。没有找到可核验的完整 BF4 引擎源码、所有版本的反编译成果或原版中文离线包的完整源码。公开数据中有战役、多人、测试关与编辑器样例。落地前应核对活动模式、实际生成的蓝图、实例状态和动作结果。每次升级都要重新核版本。

### 开发时怎样查

在本机资料目录打开 `BF4.html`，可离线搜索中文主题、字段和资源路径，查看全部地图模式与采样轨迹。点击原文链接需要联网。本地 Git 对象库保留了同一提交的全部文本，使用命令行能离线查原文。运行环境为 Python 3.10、Git 和 PowerShell，轨迹分析另需 NumPy。

```powershell
$ref = Join-Path $env:LOCALAPPDATA 'BF4Offline\research\R56'
$ebx = Join-Path $ref 'BF4_EBX'
$tool = '.\Learning\research\catalog.py'
python $tool $ref --key MobileSpawnComponentData
python $tool $ref --repo $ebx --path MpSoldier_offset --key ReviveQueryDuration --lines
python $tool $ref --repo $ebx --path RadioBeacon --key ParachuteSpawnDistance --lines
git -C $ebx show '4e19b479df7294c70744fedf762575bdef9c6db8:AI/Templates/AssaultArchetype_offset_.txt'
```

重新生成时使用新的目录。服务端地图清单从本机游戏目录读取。生成器只读游戏，输出写到指定资料目录。公开数据、游戏文件、数据库和对局轨迹均不放进本项目的 Git 历史。

```powershell
$ref = Join-Path $env:LOCALAPPDATA 'BF4Offline\research\R56-new'
$ebx = Join-Path $ref 'BF4_EBX'
git clone --no-checkout https://github.com/GreyDynamics/BF4_EBX.git $ebx
python .\Learning\research\catalog.py $ref --repo $ebx --game $env:BF4_GAME --build
python .\Learning\research\browser.py $ref
```

### 其他已核对来源

| 公开项目 | 可复用信息 | 适用边界 |
|---|---|---|
| [Battl4Bots](https://github.com/SanDiegoLAN/BF4_BotMod) 和 [本项目固定的上游版本](https://github.com/SanDiegoLAN/BF4_BotMod/tree/09e44188bec9c7078d594266778b03a9c60f40d5/BF4-BotMod-beta/files/BotMod/src) | 伪玩家、部署、车辆、梯子、战斗、目标、导航与聊天 | 仓库声明征服、突袭、爆破和团队死斗。当前启动器只给大型征服启用战术路径 |
| [GreyDynamics Frostbite 3 Editor](https://greydynamics.github.io/Frostbite3_Editor/) | 关卡布局、资源引用、静态场景预览 | 项目已停止开发。预览几何与运行时碰撞分开验证 |
| [Frostbite-Scripts](https://github.com/NicknineTheEagle/Frostbite-Scripts) | 各代引擎资源、EBX 与分块格式 | 工具资料有助于定位本机版本对应的资源。此次没有导出本体资产 |
| [FrostbiteGen](https://github.com/CallumCVM/FrostbiteGen) | 引擎类型和 SDK 结构的研究线索 | 作者列出 BF4。未在本机运行，无法代替目标版本验证 |
| [bf-visual-editor](https://github.com/Bartis1313/bf-visual-editor) | BF4 环境、光照、粒子、静态几何栅格化 | 可研究视觉环境。烟雾遮挡、视线和弹道应分开测 |
| [BattleFox](https://github.com/Kiiyya/BattleFox) 和 [PRoCon](https://github.com/AdKats/Procon-1) | 服务器事件、计分、地图轮换、管理员通信 | 可做事件对账，无法直接推导士兵骨骼或通行状态 |
| [EA PC 手册](https://eaassets-a.akamaihd.net/eahelp/manuals/battlefield-4-manuals_PC.pdf)、[EA 秋季补丁记录](https://eaassets-a.akamaihd.net/dice-commerce/battlefield4/assets/patch_notes/Patchnotes_FallPatch_EN.pdf) 和 [Realmware 设置工具](https://battlefield.realmware.co.uk/bf4-settings-editor/features) | 操作语义、版本变化、设置分组与输入 | 辅助验证玩家体验，无法确认离线 AI 实际调用 |

## 哪些依赖可以替代

| 层 | 已有证据 | 下一步验收 |
|---|---|---|
| 人机决策与寻路 | 我们有模型、工作线程和战术适配。上游提供原生玩家动作与射线建图。本机已有 11 份大型征服 NAV5 | 独立测试副本中逐项做功能对照，核对创建、部署、交火、换图、救援和清场 |
| 中文包 AI 与导航 | [LocalMatch.cs](../../OfflineLauncher/LocalMatch.cs) 启动前检查原包服务端、模块与导航包。[MedicProfile.cs](../../OfflineLauncher/MedicProfile.cs) 的可选救援路径会启用原包控制和接受救援 | 将前置检查和实际运行依赖分开，验证纯战术路径能否独立完成倒地、蓄力、拉起、确认和恢复控制 |
| 上游 BotMod | [prepare.py](../../BotPolicy/prepare.py) 依赖固定上游源码与布局。当前仓库不能独立构建完整服务层 | 隔离引擎接口，先以同一状态回放验证替代实现，保留兼容性回退 |
| 服务器、客户端、会话 | 两条启动路径仍需本机游戏、匹配的服务端、登录和会话组件。启动器核对战术服文件版本 | 需要独立、兼容且可用的运行环境和端到端联机测试。仅有 SDK 或 EBX 无法补齐这些组件 |

**当前结论**　有条件优先拆分原包的人机行为与导航依赖。尚未证明原版离线包整体可删除。不要据此删除已安装文件。

## 地图与模式

本机两个 `builtLevels.json` 的 SHA-256 一致。去重得到 34 个关卡、23 个模式标识、322 个关卡模式组合，包含教学、变体和不同规模。逐项清单见生成的 `modes.tsv`。所有关卡至少找到一对 TOC 和 SB，部分只有补丁目录命中，未验证每个依赖分块。165 个组合有同名前缀、100 个只有同族线索、57 个没有匹配。匹配按关卡目录和规范化文件名前缀，无法代替关卡加载和胜负验收。

| 模式族 | 清单中的组合数 | 需要补的逻辑或验证 |
|---|---:|---|
| 大型征服、小型征服、Domination | 33 / 33 / 33 | 独立活动边界、点位、兵力票、载具与人数组合，不能直接共用同一份导航 |
| Rush、Obliteration | 33 / 33 | 优先验证上游 M-COM、炸弹归属、携行、护送、拆除与换阶段 |
| 团队死斗、小队死斗 | 33+1 / 32+1 | 复活安全、队伍数与击杀结算，尤其检查双队假设 |
| Elimination、夺旗、枪械大师 | 30 / 13 / 13+2 | 回合与存活限制、夺旗归还、击杀后武器进阶 |
| 空域优势、航母突袭大小图、连线 | 5 / 4+4 / 5 | 空中争夺区域、登舰阶段切换、旗点连通计分 |
| 小队爆破、山丘之王、ConquestDA、小队征服、教学 | 8 / 2 / 1 / 1 / 1 | 先核对玩法语义、目标和出生权限。特殊变体单测 |

[Maps.cs](../../OfflineLauncher/Maps.cs) 列出 17 项，本机版本过滤 2 项，实际入口为 11 项战术可选的大型征服及 4 项原版空域优势。另有 305 项未列入。启动器限定战术服轮换为大型征服，[MatchEval.cs](../MatchEval.cs) 也固定使用该模式。扩展时要同步处理目录、启动、轮换、训练、目标语义和回合结算。清单未列出独立的 Breakthrough。分区攻防可借鉴 Rush 的阶段与征服的占领，仍需自行定义战线推进、出生区、撤退与结算。验收应覆盖玩家加入、双方部署、目标推进、终局和换图。

### 大型征服据点字母

2026-12-27 · [N01、N02](../开发目标.md) · [AI导航训练可视化](../navigation/README.md#据点字母)。从公开 EBX 176744 取 `CQ_CapturePointPrefab_BF4_*` 名称中的字母和 `BlueprintTransform.trans`，排除双方 HQ。按三维距离与离线大型征服的 10 份回放逐点对照。下表的 F 号仅用于复查这批记录。

| 蓝图来源 | 回放数 | 采到的内部编号与字母 | 本批未采到 |
|---|---:|---|---|
| [极地监狱](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/Levels/MP/MP_Prison/ConquestLarge0_Logic_offset_.txt) | 1 | F3 → A、F5 → B、F4 → D、F1 → E | C |
| [地铁行动](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/XP0/Levels/MP_Subway/Conquest_Common_offset_.txt) | 7 | F1 → A、F3 → B、F4 → C | 无 |
| [红桥市场](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/XP3/Levels/XP3_Marketplace/CQ_L_Logic_offset_.txt) | 2 | F3 → B、F4 → C、F6 → D、F5 → E | A |

11 个采样位置各自唯一匹配一个蓝图。最近的蓝图与实测位置相差最多 20.77 米（地铁 B），次近的至少相距 79 米。两类坐标有偏差，因此[查看器](../navigation/viewer.js)以实测坐标为基准，仅在同图最近实测点距离小于 5 米时显示字母。显示位置和归属仍取当前帧。其他模式、补丁版本和未采到的据点需要另行验证，这份对照没有改变服务器的目标选择。

## 机制与模型

| 领域 | 可核对的资料与当前限制 | 对后续设计的意义 |
|---|---|---|
| 原生 AI | [突击兵模板](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/AI/Templates/AssaultArchetype_offset_.txt) 引用冲锋与撤退查询。掩体查询包含火线、寻路、目标距离。AI 模板包含战役内容 | 用交火和移动数据验证特征，不能断言原包使用这些模板或神经网络 |
| 部署 | 15 份文本含移动出生组件，其中有车辆变体、测试对象和信标。信标的全队出生与直接入座标志均为假，Venom 均为真。本地服实际信标标识和阵营与公开对象吻合。[自动部署](../../BotPolicy/deploy_host.inc)经本地上游 core.c 的 cmd_spawnfull 请求合适的地面队友或默认出生。2026-12-28 核对的上游版本 09e44188 中，squad_spawn_mate 排除车内乘员。附近已确认的同小队信标可参与队友评分，载具仍须出生后另行上车 | 从引擎可用项中区分己方基地、己方控制点、队友、信标及载具。先验证阵营、小队、实体寿命、剩余座位、降落方式和引擎接受结果。再用模型估计抵达时间、早死、交火机会和队伍缺口。不得把默认出生流程直接标为基地 |
| 反配备 | 信标和 T-UGS 是载具类蓝图，绊雷是爆炸物类。上游载具名过滤会漏掉信标。[本地地铁对照](../突围.md)在兼容离线服中以库存变化和实体快照交叉确认目标，观察到对信标和 T-UGS 的短点射与扣弹。尚未确认摧毁归因 | 验证可见、敌对、友军爆炸风险与实体消失原因，评估排除、避让、标记或继续交火 |
| 楼梯与交互 | 多人士兵引用 DefaultSoldierPhysics。公开值有半径 0.275、步高 0.5、跳高 0.6、爬梯接近角 33。监狱实测 4 个开门交互点，另有关闭项。地铁电梯使用独立交互标识。上游爬梯链接默认关闭 | 区分踏步与格间高差。用楼层图和实时净空校验路径，通过上下层射线、武器露出、落点和队友拥堵训练交火与通过策略。以门通行、轿厢位移、攀爬状态和上端落脚确认交互 |
| 救援与补给 | 多人士兵资源列出救援询问延时 2、持续 10。电击器配置有多套蓄力值。医疗箱治疗单元半径 3.5、最大 4。箱和包各有单独资源 | 救援分开记录倒地资格、充电、命中、确认、复起和存活。补给记录库存消耗、实体、同层范围和实际增量。禁止以按键次数代替成功 |
| 火控与感知 | AK-12 存在多条射击配置和 AI 弹种引用，散布资源区分移动、跳跃、冲刺等。士兵有压制、标记及回血字段。脚步音效资源不能证明人机听到了声音 | 分离实际武器、配件、弹种和姿态，从可感知信息训练追踪、瞄准、开火与停火。以命中、暴露、压制、反击和误判共同评估 |
| 协作与载具 | 快捷消息界面、指挥官、旗点、载具座位和修理工具可分别查阅。通信可见范围仍依靠服务器验证 | 队伍、小队、点名分流。基地指令需区分己方集结与敌方基地外围，约束禁区。用团队目标收益、伤亡和补给缺口训练角色和载具调度 |

**试验边界**　一次出生点变换探针触发本地测试服退出，原模块已恢复。移除该项后的开门定位对照完成。该出生点取值方式不可据此上线。没有确认人机信标复活、拆除敌方配备、上下电梯或爬梯已成功。本轮的模型与基地指令草稿没有接入日常版本。

## 监狱同人数对照

原版中文离线包与本项目 GPU 战术版各一局，双方各 30 人，120 秒。另一次请求 64 人的战术局只入场 63 人，已排除。用匿名步兵位置、生命、血量、方向按约 4 Hz 采样，比较每局样本末尾 100 秒。采样缺口、换生命、换队、单步超过 4 米均切段。10 秒窗口内血量稳定，垂直跨度至多 1.6 米，水平包围框对角至多 7 米，行走至少 15 米且净位移至多 2.5 米才计折返。每个槽位合并重叠窗口，所以合并段的长度和净位移可以超过窗口阈值。

| 观察项 | 原版 | 战术版 |
|---|---:|---:|
| 步兵有效采样秒数 | 5,295.1 | 5,083.1 |
| 折返槽位 / 合并片段 | 7 / 7 | 14 / 15 |
| 折返秒数 / 有效秒数 | 89.0 / 1.68% | 217.5 / 4.28% |
| 同时满足累计绝对转角至少 720° 的秒数 | 66.0 | 189.0 |
| 最长合并片段 | 20.5 秒 | 48.0 秒 |
| 最长段水平行程 / 净位移 | 45.89 / 0.24 米 | 73.23 / 0.75 米 |

[导航源码](https://github.com/SanDiegoLAN/BF4_BotMod/blob/09e44188bec9c7078d594266778b03a9c60f40d5/BF4-BotMod-beta/files/BotMod/src/nav.c) 和本机缓存显示，监狱 NAV5 的间距为 2 米，336 × 190 格，每格最多 6 层，共 73,309 个可走节点。横向为 X、Z，高度为 Y。最长战术段的中心约为 (-578.17, 999.68, -268.55)，附近同一格同时有 999.68 和 1004.80 米两层，各有八向出口。网格还有更高的表面，不能当成已确认可到达的楼层。所有折返段的多数采样点附近都有垂直重叠的网格，未与正常通行样本做配对检验，无法据此将原因归为楼层。

这是把两局轨迹投到同一份战术版静态网格的结果。原包导航格式独立。静态网格不含对局每一刻的物理变化，轨迹也不说明玩家意图。下一轮应同时记录目标层、实际层、下一条边、膝胸肩射线、门状态、同伴占用、目标切换与连续进度。用成功穿越样本作对照，分地图留出验证。不要只训练模型复现折返标签。

复现轨迹分析时，输入 CSV 列为 `sec,count,slot,life,team,x,y,z,yaw,hp`，时间单位为秒，朝向用弧度，按时间排序。索引工具不读取游戏进程。本机研究目录的 `MP_Prison_30v30` 保存了本次匿名样本、计分和对应的导航快照。其他电脑需自行提供对应地图的数据。

```powershell
$sample = Join-Path $ref 'MP_Prison_30v30'
$navFile = Join-Path $sample 'BotMod_nav5_MP_Prison_ConquestLarge0.bin'
python .\Learning\research\layers.py $navFile "$ref\layers.json" "$sample\s3.csv" "$sample\t3.csv"
python .\Learning\research\browser.py $ref
python .\Learning\research\test_research.py
```

## 无人试验的击杀武器归因

对应 [F02、F04](../开发目标.md#f感知交火与难度)。[BattleFox 的 BF4 解析器](https://github.com/Kiiyya/BattleFox/blob/ad76a2bde0a644e0b86c371fe46ecdc021156f90/battlefield_rcon/src/bf4.rs#L185-L200) 在 `player.onKill` 中依次读取击杀者、受害者和武器。同一版本 [ad76a2b 的订阅请求](https://github.com/Kiiyya/BattleFox/blob/ad76a2bde0a644e0b86c371fe46ecdc021156f90/battlefield_rcon/src/rcon.rs#L527-L534) 使用 `admin.eventsEnabled true`。事件回执参考 [RobFreiburger 的 BF3 协议样例](https://gist.github.com/RobFreiburger/6694093)（2013-09-25，原文版本 `4970b8e`）。它只用于核对包头标志和序号，不能证明本机 BF4 会发出事件。

在运行 [Evaluate.ps1](../Evaluate.ps1) 或 [Series.ps1](../Series.ps1) 前显式设置 `$env:BF4_TRIAL_KILL_EVENTS='1'`，结束后恢复原值。仅这两类测试构建会按开关编译[事件计数器](../MatchEval.cs)。房间就绪后，后台通过独立的本机回环连接订阅。有效事件按原序号回复 `OK`。不写出用户名、原包或未知武器字符串。每局结束时查看标准错误的 `trialKills` 行，Series 保存在该局的 TXT 中。

`events` 含非击杀事件。`kills` 排除空击杀者、自杀、缺人名或缺武器的记录，未区分队杀。按 EBX 176744 与[武器表](../../BotPolicy/weapons.h)识别刀具 `knife` 和手枪 `pistol`，通用近战 `melee` 另计，其余包括未知名称都进 `other`。只有 `status=subscribed` 且 `kills>0` 才有可比较样本。订阅中断、无事件、别名未覆盖、计分开始早于订阅都可能导致漏计。击杀归因不能说明是哪一次切枪操作起效，也不能推断近战尝试成功率、爆头或完整击杀总数。

本地内存合成测试覆盖了事件回执、连续重复序号、序号回绕、拒绝订阅、无事件等待、截断包和超时。12 个去重事件里有 8 次有效击杀，刀具 2 次、通用近战 1 次、手枪 3 次、其他 2 次。该样本只验证解析与统计逻辑。

2026-12-27，极地监狱大型征服，32 对 32。收到 399 个事件，其中 161 条归类为击杀。手枪 4 条，分别为 M1911、CZ75、SW40 和 UNICA6，刀具和通用近战均为 0。计分板两队击杀合计 174，两个统计口径存在差异。详见[交战选择实测](../交战选择.md)。

## 持枪槽、配备和友伤设置

2026-12-27 · G09、F08、S07。[固定上游 core.c](https://github.com/SanDiegoLAN/BF4_BotMod/blob/09e44188bec9c7078d594266778b03a9c60f40d5/BF4-BotMod-beta/files/BotMod/src/core.c) 提供 `player_ammo`、`kit_gadget_action`、`gadget_tick` 和 `ACT_KNIFE`。本项目保留最近三帧更新的武器与该士兵武器槽的匹配结果。只匹配持有者时，槽位仍算未知。近战输入本身无法确认动画或伤害。

公开 EBX 176744 中核对了 [MP-APS](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/gameplay/Gadgets/MP_APS/U_MP_APS_offset_.txt)、[M15](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/gameplay/Gadgets/M15/U_M15_offset_.txt)、[T-UGS](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/gameplay/Gadgets/T-UGS/U_UGS_offset_.txt)、[绊雷](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/gameplay/Gadgets/Claymore/U_Claymore_offset_.txt)的配装名称。对照 [Motionsensor](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/gameplay/Gadgets/Motionsensor/U_Motionsensor_offset_.txt)，投掷式探测器与地面传感器分开处理。名称只供匹配，放置、探测、爆炸及拦截各需独立验证。

本地服务器的启动配置与实际 `vars.friendlyFire` 查询均为 `false`。只有同一服务器有效对局的成功响应能放宽检查。开启、缺失、异常或过期时使用严格检查。没有改动游戏设置，也未据此推断其他服务器的配置。

## 观众身份、镜头和录像

2026-12-28 · P06、P04、T04、T05 · [本机观战录制核验与试拍方案](../观战录制.md)。[EA 繁中 PC 手册第 46 页](https://eaassets-a.akamaihd.net/eahelp/manuals/battlefield-4-manuals--traditional-chinese_PC.pdf#page=46)说明观众身份在进服时选择。公开 EBX 176744 的 [SpectatorMode](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/gameplay/GameModes/CommonComponents/SpectatorMode_offset_.txt) 含 `AllowSpectatorCameraInput` 与追踪相机数据，[SpectatorOptionsScreen](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/UI/CppScreens/Spectator/SpectatorOptionsScreen_offset_.txt) 是观众选项资源。固定上游 [Battl4Bots 09e4418](https://github.com/SanDiegoLAN/BF4_BotMod/blob/09e44188bec9c7078d594266778b03a9c60f40d5/BF4-BotMod-beta/files/BotMod/src/core.c) 的 `all_players` 与 `cmd_players` 有观众枚举和标识。服务端能识别观众，不足以证明本机 179857 客户端、离线会话和人机跟随镜头均可用。

战术服普通玩家实例本次日志执行 `vars.alwaysAllowSpectators true` 和 `vars.maxSpectators 4`。真人加入后玩家数由 63 变为 64，观众数仍为 0。后续应区分房间观战入口、实际观众连接、能否选中人机、隐藏界面和实机录制五项。保留日常玩家局人数限制，不把配置值换算成额外可用人机槽位。

## 本机选边

2026-12-28 · P01、C03、T03、T05。[EA R55 176744 文档包](https://eaassets-a.akamaihd.net/dice-games/BF4/ServerDocumentation/BF4_PC_Server_R55_176744_Docs_ServerAdministrator.zip) 中的《BF4 PC Server Remote Administration Protocol》页 4–7、15、28–29 涵盖队伍、名单、换队和阵营覆盖。用 `admin.listPlayers all` 返回的字段名定位玩家和队伍。换边只用 `admin.movePlayer`，不改回合、地图或服务器全局分队规则。只有玩家已在名单中并点「换边并重部署」时才允许结束当前生命。预选如遇 `PlayerNotDead` 会停下。命令返回后重新读取名单确认。

[地铁默认阵营](https://github.com/GreyDynamics/BF4_EBX/blob/4e19b479df7294c70744fedf762575bdef9c6db8/XP0/Levels/MP_Subway/XP0_Metro_offset_.txt#L4781-L4782)为 0、1，本机两个离线实例的 `vars.teamFactionOverride` 返回 0、2、2、0。地铁战术服一二队实际兵种资源前缀分别为 US、CH。启动器按房间模板展示覆盖值，缺失时只显示队号，不从人机昵称猜测。核对的是队伍编号，换图时两边阵营可能变化。

- 本机原版服地铁 20 人。普通请求移动存活的测试人机被拒，允许重部署时名单从 10/10 变成 9/11。第二次直接使用 [TeamChoice](../../OfflineLauncher/TeamChoice.cs) 和原版测试人机，服务端名单确认 1 队 → 2 队 → 1 队，地图仍为地铁。
- 战术服地铁 64 人。通过本机共享内存临时保留 2 队席位，名单从 32/32 到 32/31。测试人机名被服务器拒绝（`InvalidPlayerName`），取消后恢复 32/32。此试验没有真人连接，战术人机与真人的会话不同。还需真人验证预选、存活时主动换边、小队归属、原版满员和重连。战术服空位请求最长 5 秒不刷新即失效，不改人数配置。

## 原生指挥官

2026-12-28 · C01、C03、C04、P01、P03、P04、T05 · [申请条件、角色编号、命令与实测边界](../原生指挥官.md)。[EA PC 手册第 31–38 页](https://eaassets-a.akamaihd.net/eahelp/manuals/battlefield-4-manuals--traditional-chinese_PC.pdf#page=31)说明入席与下令流程。[R55 176744 协议](https://eaassets-a.akamaihd.net/dice-games/BF4/ServerDocumentation/BF4_PC_Server_R55_176744_Docs_ServerAdministrator.zip)只提供房间开关、名单和常规事件，角色编号另由 [PRoCon](https://github.com/AdKats/Procon-1/blob/b0d3c070a2938aacc3f940facabc4b7c1bec5e39/src/PRoCon.Core/Players/CPlayerInfo.cs#L71-L73) 与 [E4GLAdKats](https://raw.githubusercontent.com/Hedius/E4GLAdKats/858a6d3186f500e3f8906bf813e438f93303feb7/AdKats.cs) 核对。已有玩家局日志中，战术服设置的指挥官容量为 2，原包服为 0。公开 EBX 176744 列出申请、下令和军备数据。仍待验证离线会话入席、原生攻守命令的传递、接受和军备效果。上游 Battl4Bots 09e4418 未见人机申请入口。
