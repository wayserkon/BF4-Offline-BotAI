# BF4 Offline BotAI

**简体中文** · [English](README.en.md)

为《战地 4》本地大型征服对局开发的战术人机、Windows 启动器和训练工具。当前日常策略 v1.5.5 包含玩家小队补位、[接敌与受伤决策](Learning/接敌与生存.md)、协作救援与补给、临时回防和空间选位。规则负责动作约束，学习到的策略参与部分决策。

**只有 BF4 本体和这个仓库，无法直接开局。** 本项目扩展已有的离线环境。它不包含游戏、离线客户端、服务器程序、地图资源、Mod 加载器或第三方源码。

战术人机会优先补满玩家所在的 5 人小队。医疗兵优先跟随正在推进的突击队友，玩家带头冲锋时额外加权，留在后方时不固定占用医疗兵。玩家倒地时，附近医疗兵优先尝试快速救援。医疗兵配装偏向电击器搭配 M18 烟雾弹，时间和投掷路线允许时可先封烟。人机会把观察到的敌方换弹动作纳入交火和救援判断。

**电击器复活仍受上游限制。** 已实现接近、充能、放电和撤离动作。尚未确认电击器能让倒地的玩家或人机原地起身。正常部署和放电分开统计，详见[救援说明](BotPolicy/README.md)。

| 想做的事 | 还需要准备什么 |
| --- | --- |
| 阅读、修改策略，跑独立测试 | Python、NumPy、Zig，无需安装游戏 |
| 编译启动器和战术模块 | Windows x64、.NET Framework 4.x 编译器及下方指定的上游源码 |
| 实际游玩 | 自备可正常运行的 BF4 离线客户端、本机服务器、兼容的 BotMod 加载器与配置 |
| 训练或做真实对局评估 | 视实验另需 CUDA、导航数据、服务器环境和自行采集的对局日志 |

## 原版离线 Mod 从哪里获取

本项目最初使用的离线包来自 B 站视频 [《优质战士4 离线人机测试版发布》](https://www.bilibili.com/video/BV1hzJU6zE3g/)。视频简介中的分享名称为 `bf4bot_offline`。本项目核对过的本地包版本为 **Battlefield 4 LAN BOT ALPHA v0.2**，包内 `_说明.txt` 标注基于客户端 build 179547，要求具备全部 DLC 文件。分享内容可能更新，请以实际下载包内的说明为准。

| 来源 | 提供的内容 |
| --- | --- |
| 原版离线包 | 客户端启动组件、基础登录服务、Final 版服务器、地图导航包和原版配置 |
| 另行准备的兼容组件 | 测试所用客户端 build 179857 需要的 `BF4BlazeServer4901.exe`，以及 `OfflineAI` 下的战术服目录、BotMod 加载器和对应配置 |
| 本仓库与下文指定的上游源码 | 编译生成启动器、音频辅助程序和战术 AI 模块 |

**下载原版离线包后仍需检查战术服依赖。** 原包 `Server` 里的 `xinput9_1_0.dll` 与战术服的同名加载器不同，不能直接互换。建议先确认原版离线对局能进入，再检查战术服环境。

## 先检查游戏环境

在仓库根目录打开 PowerShell。下文的路径都是示例，请换成自己的目录。只做开发可跳过此节。

```powershell
$env:BF4_GAME = 'C:\Games\Battlefield 4'
.\tools\CheckRuntime.ps1 -BeforeInstall
```

脚本只读，列出缺失项并核对战术服务端的 SHA-256。它不会下载文件、启动进程或修改游戏。通过检查仅表示关键路径与服务端版本匹配，仍需确认原离线环境可正常进服。

- 游戏目录需要有 BF4 本体和兼容的本地启动组件。客户端 build 179857 还需要 `Server\BF4BlazeServer4901.exe`。
- `Server` 是原离线服务端，需要本机登录服务、Final 版服务端、导航包、数据和 `Instance\Admin` 下的配置。
- `OfflineAI\Server` 是单独的战术服，需要兼容的 Final 版、数据、导航包、加载器和配置。`OfflineAI\BotMod` 用来存放人机配置。完整检查项见 [CheckRuntime.ps1](tools/CheckRuntime.ps1)。
- 如果缺少这套离线环境，请先解决依赖。空目录、改名或仅复制下面三个构建产物都无法补齐它。

## 从源码构建

已验证工具链为 64 位 Windows、Windows PowerShell、Python 3.10、NumPy 1.26.4、Zig 0.13.0 和 .NET Framework 的 `Framework64\v4.0.30319\csc.exe`。日常构建不需要 CUDA，也无需从头训练。

1. 下载本仓库 ZIP 并解压，或执行 `git clone https://github.com/wayserkon/BF4-Offline-BotAI.git`。
2. 另行准备 [SanDiegoLAN/BF4_BotMod 固定版本的 src 目录](https://github.com/SanDiegoLAN/BF4_BotMod/tree/09e44188bec9c7078d594266778b03a9c60f40d5/BF4-BotMod-beta/files/BotMod/src)。版本为 `09e44188bec9c7078d594266778b03a9c60f40d5`。保留整个目录结构，`-SourceDir` 指向直接含 `core.c` 的目录。适配器会校验该文件，防止把修改应用到不匹配的版本。
3. 在本仓库根目录执行以下命令。若已有对应 Python 环境，可直接指定其 `python.exe`。

```powershell
py -3.10 -m venv .venv
$python = (Resolve-Path .\.venv\Scripts\python.exe).Path
& $python -m pip install numpy==1.26.4
$zig = 'C:\Tools\zig-0.13.0\zig.exe'
$src = 'C:\Dev\BF4_BotMod\BF4-BotMod-beta\files\BotMod\src'
.\tools\Build.ps1 -SourceDir $src -Python $python -Zig $zig
```

脚本在临时目录生成适配后的代码，打印工作路径与校验值，只将下表三个文件写入 `dist`。再次构建请指定新目录，如 `-OutDir .\dist-test`。可以用 `-Policy` 指定自己训练的兼容空间策略。

| 构建产物，路径相对于 dist | 用途 |
| --- | --- |
| `BF4OfflinePad.exe` | 地图、人数、推理和本地服务管理 |
| `BF4Quiet.exe` | 可选的游戏声音细节增强 |
| `OfflineAI\Server\BotModCore.dll` | 战术服加载的人机逻辑与策略 |

## 安装与开局

1. 关闭游戏、启动器和本地服务。先备份游戏目录中与上表同名的文件，再按相对路径复制三个文件。保留其他配置和资源，尤其不要覆盖 `Server` 下的原版模块。
2. 运行 `.\tools\CheckRuntime.ps1` 做安装后检查。打开游戏目录中的 `BF4OfflinePad.exe`，选大型征服，勾选「战术人机（实验）」，选地图和人数后启动。
3. 在游戏「捷徑」进入「遊戲」服务器列表，加入本地房间（示例名 `Blue Archive`），选出生点后部署。实测 64 个槽位，玩家局最多 63 个人机。空域优势走原版逻辑。
4. 进服异常时先关闭重复启动的服务，检查启动器报告的端口占用，再查 `OfflineAI\Server\BotMod_25205.log`。可关闭战术人机重开，或停服后恢复备份。详见[启动与进服说明](OfflineLauncher/离线启动与进服.md)。

仅用于本地离线环境。首次生成导航缓存时可能短暂卡顿。GPU 只负责部分推理，模拟、寻路和大量战斗逻辑仍使用 CPU。

## 开发和验证

| 位置 | 修改入口 |
| --- | --- |
| [BotPolicy](BotPolicy/README.md) | `prepare.py` 适配上游，`weapons.h` 和 `handling.h` 处理枪械，`teamplay.inc` 等实现协作 |
| [Learning](Learning/README.md) | 训练、评估和对照实验。参见[临时回防](Learning/临时回防.md)和[空间与协作训练](Learning/战术训练V2.md) |
| [OfflineLauncher](OfflineLauncher) | C# 启动器、手柄、输入法、推理和本地服务管理 |
| [tools](tools) | 可独立运行的构建和环境检查脚本 |

沿用上面的 PowerShell 变量。独立测试无需启动游戏。最后一条会额外编译上游适配模块，但不会加载它。

```powershell
& $python .\BotPolicy\verify.py --zig $zig
& $python -m unittest discover -s BotPolicy
& $python -m unittest discover -s Learning
.\tools\TestLauncher.ps1
& $python .\BotPolicy\verify.py --zig $zig --src $src
```

启动器测试在 Windows 桌面环境中使用临时配置，无需游戏。训练测试默认跳过需要本地采样器、Zig 和 CUDA 的三项。如已准备好对应工具，可分别设置环境变量 `BF_ARENA_PROBE`、`BF_ARENA_ZIG` 为可执行文件路径，设置 `BF_ARENA_TEST=1` 启用 CUDA 测试。

日常构建使用 [spatial-152.npz](Learning/spatial-152.npz)，派援策略和其他权重还分布在 C 头文件及 C# 源码中。模型随 Git 一起下载。修改策略后重新构建并对照测试即可。日志、导航缓存、完整实验检查点和本地 Python 环境未上传，历史实验记录中的目录和结果仅供参考。

启动器的训练中心另依赖 `%LOCALAPPDATA%\BF4Offline\tests\engagement-v1` 下的 Python 环境和 `v2\code`。日常构建不会部署训练中心。使用实机实验脚本时传入 `-Game` 或设置 `BF4_GAME`，并先阅读对应说明。部分脚本会临时替换战术模块并启动本地服务，请勿在游玩时运行。

## 项目范围

这是非官方项目。当前公开源码，暂未附加许可证。游戏及第三方 Mod 的文件与授权由各自权利人管理。
