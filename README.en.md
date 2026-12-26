# BF4 Offline BotAI

[简体中文](README.md) · **English**

Tactical bots, a Windows launcher and training tools for local Battlefield 4 Conquest Large matches. Version 1.5.5 prioritizes the player's squad, scores [first contact and survival decisions](Learning/接敌与生存.md), coordinates medical and ammo support, and responds to objectives under attack. Learned policies help choose actions within movement and firing constraints.

**The base game and this repository alone cannot start an offline match.** This project extends an existing offline installation. It does not include the game, offline client, server binaries, map assets, Mod loader or third-party source code.

Bots try to fill the player's five-person squad. Medics favor teammates leading a push and give extra weight to a player who advances. Holding back frees the medic to support other attackers. Downed players get priority for a fast rescue attempt. Medics favor a defibrillator and M18 smoke combination and can screen an approach if time and the throw path permit. Visible enemy reloads influence combat and rescue decisions.

**An upstream limitation still affects revives.** Medics can approach, charge the paddles, release and move away. In-place revives remain unconfirmed for both humans and bots. The [rescue notes](BotPolicy/README.md) explain how the logs distinguish releases from ordinary deployments.

| Goal | What you need |
| --- | --- |
| Edit policies and run standalone tests | Python, NumPy and Zig. No game installation required. |
| Build the launcher and tactical module | Windows x64, the .NET Framework 4.x compiler and the pinned upstream source below |
| Play a match | A working BF4 offline client, local server, compatible BotMod loader and configuration |
| Train or evaluate policies in matches | Depending on the experiment, CUDA, navigation data, a server installation and logs you collect locally |

## Find the original offline Mod

The original offline package came from [this Bilibili release video](https://www.bilibili.com/video/BV1hzJU6zE3g/). Its description lists the shared package as `bf4bot_offline`. The copy tested here was **Battlefield 4 LAN BOT ALPHA v0.2**. Its `_说明.txt` identifies client build 179547 and requires all DLC files. Check the instructions in your download, as the shared files may change.

| Source | Components |
| --- | --- |
| Original offline package | Client launch components, base login service, Final server, navigation pack and original settings |
| Additional compatibility components | `BF4BlazeServer4901.exe` for the tested client build 179857, plus the separate tactical server, BotMod loader and configuration under `OfflineAI` |
| This repository plus the upstream source below | The sources for building the launcher, audio helper and tactical AI module |

**Check the tactical server dependencies even if the original package works.** The original `Server\xinput9_1_0.dll` and the tactical loader with the same filename are different files. Verify that you can join an original offline match before setting up the tactical server.

## Check the game installation

Open PowerShell in the repository root. Replace the example paths throughout this guide with your own. Skip this section if you only plan to develop or test policies.

```powershell
$env:BF4_GAME = 'C:\Games\Battlefield 4'
.\tools\CheckRuntime.ps1 -BeforeInstall
```

This read-only check lists missing dependencies and verifies the SHA-256 hash of the tactical server executable. It downloads nothing, starts no services and makes no changes to the game. Passing the check confirms the expected paths and server build. You still need to test joining a match.

- The game directory must contain BF4 and compatible offline launch components. Client build 179857 also requires `Server\BF4BlazeServer4901.exe`.
- `Server` contains the original offline server. It needs the local login service, Final server, navigation pack, data and settings under `Instance\Admin`.
- `OfflineAI\Server` contains the separate tactical server. It needs the compatible Final build, data, navigation pack, loader and settings. `OfflineAI\BotMod` holds bot configuration. See [CheckRuntime.ps1](tools/CheckRuntime.ps1) for the full checklist.
- Resolve any missing dependencies first. Empty folders, renamed files or the three build outputs alone cannot supply the offline runtime.

## Build from source

The tested toolchain uses 64-bit Windows, Windows PowerShell, Python 3.10, NumPy 1.26.4, Zig 0.13.0 and the .NET Framework compiler at `Framework64\v4.0.30319\csc.exe`. The standard build uses the supplied weights and requires neither CUDA nor retraining.

1. Download and extract the repository ZIP, or run `git clone https://github.com/wayserkon/BF4-Offline-BotAI.git`.
2. Separately obtain the [pinned SanDiegoLAN/BF4_BotMod src directory](https://github.com/SanDiegoLAN/BF4_BotMod/tree/09e44188bec9c7078d594266778b03a9c60f40d5/BF4-BotMod-beta/files/BotMod/src) at commit `09e44188bec9c7078d594266778b03a9c60f40d5`. Preserve the directory structure. Set `-SourceDir` to the folder directly containing `core.c`. The adapter checks this file before applying changes.
3. Run the following commands from the repository root. If you already have a compatible Python environment, use its `python.exe` instead of creating a new one.

```powershell
py -3.10 -m venv .venv
$python = (Resolve-Path .\.venv\Scripts\python.exe).Path
& $python -m pip install numpy==1.26.4
$zig = 'C:\Tools\zig-0.13.0\zig.exe'
$src = 'C:\Dev\BF4_BotMod\BF4-BotMod-beta\files\BotMod\src'
.\tools\Build.ps1 -SourceDir $src -Python $python -Zig $zig
```

The script prepares adapted sources in a temporary directory, prints paths and hashes, and writes the three files below to `dist`. For subsequent builds, choose a new output directory with `-OutDir .\dist-test`. Use `-Policy` to supply a compatible spatial policy you trained.

| Output relative to dist | Purpose |
| --- | --- |
| `BF4OfflinePad.exe` | Maps, bot count, inference settings and local services |
| `BF4Quiet.exe` | Optional in-game audio enhancement |
| `OfflineAI\Server\BotModCore.dll` | Tactical server module containing bot logic and policies |

## Install and join a match

1. Close the game, launcher and local services. Back up any existing files at the three paths above. Copy the build outputs into the game directory, preserving their relative paths. Leave all other settings and assets in place, especially the original module under `Server`.
2. Run `.\tools\CheckRuntime.ps1` again without `-BeforeInstall`. Open `BF4OfflinePad.exe` from the game directory. Select Conquest Large, enable **战术人机（实验）** (experimental tactical bots), select a map and bot count, then start.
3. In the game, open the server list through **捷徑** (Shortcuts) and **遊戲** (Games). Join the local room, for example `Blue Archive`, select a spawn point and deploy. The tested server has 64 slots, leaving room for up to 63 bots with one human player. Air Superiority uses the original bot logic.
4. If joining fails, close duplicate services, check any port conflicts reported by the launcher and inspect `OfflineAI\Server\BotMod_25205.log`. You can disable tactical bots and restart, or stop the server and restore the backup. See the [launcher and joining guide](OfflineLauncher/离线启动与进服.md) in Chinese.

Use this project only in a local offline environment. Generating the navigation cache for the first time can cause short pauses. GPU mode accelerates part of the inference workload. Simulation, pathfinding and much of the combat logic still run on the CPU.

## Development and verification

The linked technical notes are primarily in Chinese.

| Location | Where to start |
| --- | --- |
| [BotPolicy](BotPolicy/README.md) | `prepare.py` adapts upstream sources, `weapons.h` and `handling.h` control gun handling, and `teamplay.inc` handles team coordination |
| [Learning](Learning/README.md) | Training, evaluation and comparisons, including [reinforcements](Learning/临时回防.md) and [spatial and team policies](Learning/战术训练V2.md) |
| [OfflineLauncher](OfflineLauncher) | C# launcher, controller support, input method handling, inference and service management |
| [tools](tools) | Standalone build and environment checks |

Reuse the PowerShell variables from the build steps. Standalone tests do not launch the game. The last command also compiles the upstream integration without loading it.

```powershell
& $python .\BotPolicy\verify.py --zig $zig
& $python -m unittest discover -s BotPolicy
& $python -m unittest discover -s Learning
.\tools\TestLauncher.ps1
& $python .\BotPolicy\verify.py --zig $zig --src $src
```

Launcher tests use temporary settings on a Windows desktop and require no game installation. The training suite skips three optional tests by default. Set `BF_ARENA_PROBE` and `BF_ARENA_ZIG` to the route sampler and Zig executables respectively. Set `BF_ARENA_TEST=1` to enable the CUDA test when its dependencies are available.

The standard build uses [spatial-152.npz](Learning/spatial-152.npz). C headers and C# sources contain additional weights, including the reinforcement policy. Git includes these models. Rebuild and compare results after editing a policy. Local logs, navigation caches, full experimental checkpoints and Python environments are excluded. Paths and results in historical reports are examples.

The launcher's training center separately requires a Python environment and `v2\code` under `%LOCALAPPDATA%\BF4Offline\tests\engagement-v1`. The standard build does not install that environment. Pass `-Game` or set `BF4_GAME` for live experiments. Read the experiment instructions first. Some scripts temporarily replace the tactical module and start local services, so run them only when nobody is playing.

## Project scope

This is an unofficial project. Its source is publicly visible and currently has no license attached. The game and third-party Mod files remain subject to their respective owners' terms.
