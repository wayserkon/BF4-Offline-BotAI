# 离线无人局实时采样

对应 [N01、N02、T01、T04](../开发目标.md)。用于已有兼容离线环境的对照实验。浏览器和 Python 只读本地文件，不访问游戏进程。日常版不含此采样器。服务器仍需已有离线模块、地图和导航缓存。

## 采样与查看

在项目根目录使用 PowerShell。无人局录制使用现有实验工作区，默认从 `%LOCALAPPDATA%\BF4Offline\tests\engagement-v1` 读取 `src` 中的上游源码、`training-cu128\Scripts\python.exe` 和 `compiler\ziglang\zig.exe`。构建脚本会检查源码版本。GPU 试局还需要原有 GPU 推理环境。假设已按导航查看器的说明生成独立站点，站点根目录有 index.html。按实际情况调整下面的站点路径。启动查看器的 Python 命令会保持运行，按 Ctrl+C 结束服务。

```powershell
$site = "$env:LOCALAPPDATA\BF4Offline\research\R56\navigation-v1\viewer"
$run = "$env:LOCALAPPDATA\BF4Offline\tests\nav-" + (Get-Date -Format yyyyMMdd-HHmmss)
$run
python .\Learning\navigation\live.py --root "$site" --csv "$run\trace.csv" --port 8765
```

访问 [本地查看器](http://127.0.0.1:8765/#live)。可先打开查看器再开始采样。把第一个终端显示的新目录作为第二个终端的 $run，$env:BF4_GAME 应指向 BF4 安装目录。关闭已有对局后再执行。目标目录应在本地磁盘，避免选择共享或同步目录。

```powershell
.\Learning\navigation\Record.ps1 -Game $env:BF4_GAME -Folder $run -Map MP_Prison -Bots 60 -Seconds 120
```

[Record.ps1](Record.ps1) 在无人试局期间临时替换服务端模块，完成后验证还原结果。避免在此时另开游戏或强行终止脚本。若中途断电等导致还原未执行，停服后核对本次目录的 previous.dll 备份，再恢复它。

只需编译时使用 [BuildLive.ps1](BuildLive.ps1) 与新目录。编译脚本只写临时构建目录和编译缓存，不会自动安装或运行。使用 -Arm 或显式设置 BF4_NAV_LIVE=1 才允许采样。每个临时模块固定写入自己的构建目录，拒绝覆盖已有 trace.csv 或 trace.map。换图后停止记录。构建产物含本地输出目录路径，切勿上传模块、游戏资源或原始轨迹。

## 数据格式

- trace.map 保存地图和模式键。现有无地图标签的 CSV 可用 --map MP_Prison 等明确指定地图。前十列与[旧轨迹](../research/README.md)兼容。
- 4 Hz 为目标频率，使用相对秒数和引擎帧号。每次只写一批数字行，最后一行 end=1。末尾未写完的帧会在下一次查询重新读取。仅记录存活且不在载具中的人机，不记录玩家名称、帐号、聊天、内存地址。
- tx、ty、tz 是当前导航目标，wx、wy、wz 是路径中的下一个网格路点，q1 到 q4 记录其后至多四个点。sx、sz 是应用局部转向修正后的水平位置。Y 为高度，朝向使用弧度。没有有效路径时相关字段可能为空。缺失数字用 nan 表示。
- 按槽位轮换，每批最多 16 条沿转向方向的水平射线，起点高出当前位置 1.15 米，终点至多 4 米。hit 为 1 表示该线段上有命中，并记录 hx、hy、hz。0 表示这条射线没有命中。未测时为空。单条射线不能判断双肩是否能通过，也不能证明发生撞墙、地面可走或障碍物可破坏。
- 每帧把可读取的旗点快照依次放在前几行，和同一行的士兵没有归属关系。flag 是内部编号，不能直接换算成 A 至 E。owner 为 0 表示未确认完全控制。可见旗点可能少于实际数量。hold、cover、give、place 为动作状态，可用于区分暂时停留和卡住，旧版轨迹可能缺少这些字段。

## 增量接口

GET /api/live?after=0 返回 cursor、reset、map、frames、more。下次把 cursor 用作 after。首次仅需最新时可加 &tail=1。more 为真时继续取下一页，尾部没有新增帧时返回空列表。遇到文件截断或替换，reset 提示前端清除旧帧。

每帧提供 sec、frame、count、bots、flags。count 表示总槽位数，可能多于当前存活步兵。每名人机包含位置、目标、下个路点、后续 route 数组、实测命中位置 hit 和射线起止位置 ray。JSON clear 为 1 表示已测未命中，为 0 表示已测命中，缺测为 null。每个旗点提供 id、team、x、y、z。HTTP 仅监听 127.0.0.1，站点目录只放生成的可视化文件。

不启动游戏即可运行 `python .\Learning\navigation\test_live.py`，检查环回 HTTP、旧格式回放、尾帧、换文件和缺失射线。
