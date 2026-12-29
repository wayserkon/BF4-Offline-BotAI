# BF4 Offline BotAI

[简体中文](README.md) · **English**

A tactical bot extension for local Battlefield 4 Conquest Large matches. The project includes server-side AI, a Windows launcher and training tools. The current gameplay build is **v1.5.6**. You can lead a squad or switch back to the original offline Mod for comparison.

**[Watch the demo on Bilibili](https://www.bilibili.com/video/BV1p82EztEhJ/)** (Chinese subtitles). The video uses 3D animations and a 64-player match replay to show why bots miss shots, how they use cover to advance and how they choose routes.

**Before you play**　The base game and this repository still require a compatible offline installation. The repository excludes the game, offline client, server binaries, map assets, Mod loader and third-party source code.

[Bot behavior](#how-bots-play-a-round) · [Technology](#from-observations-to-actions) · [Navigation lab](#3d-navigation-lab) · [Requirements](#check-the-game-installation) · [Build](#build-from-source) · [Play](#install-and-join-a-match) · [Development](#development-and-verification)

## Project goals

The [long-term goals and acceptance scenarios](Learning/开发目标.md) (in Chinese) track gameplay decisions, open questions and work toward fewer third-party dependencies. The sections below describe the current build.

The aim is to give players repeated, challenging fights where positioning, shooting and teamwork can lead to high kill counts. We look at travel time between fights, opportunities to engage several opponents, how well teammates keep up with a push and whether a losing squad can recover. Total kills capture only part of that experience.

Imagine leading a push into a defended street when your team starts losing a flag behind you. Nearby teammates can suppress the defenders, advance behind smoke or try another level of the map. The reinforcement policy estimates how many people to send back. They can intercept the attackers on their approach and rejoin the push when the danger passes. The following systems work together to produce different outcomes.

## How bots play a round

| Situation | What bots consider and try to do |
| --- | --- |
| First contact | The [contact policy](Learning/接敌与生存.md) samples head, chest and lower-body exposure on both sides. It weighs health, allies, threats, incoming fire, weapon range and shot confidence to choose between firing, closing the gap, stepping into cover or withdrawing. It can also report the target. |
| Lost sight | [Prefire](BotPolicy/intel.inc) uses recent sightings, footstep direction, teammate reports and spots to look for an opening beside cover or in smoke. Bots can wait, fire a short burst or suppress. Ray, friendly-fire and ammo checks still apply. |
| Close encounters | A [weapon choice model](Learning/交战选择.md) weighs range, orientation, pressure and ammunition in both weapons. Bots may keep firing, reload, switch weapons or try melee after checking visibility, reach and elevation. |
| Placing equipment | Bots consider objectives, approaches, recent reports, allies and actual inventory when placing T-UGS, claymores, M15 mines or MP-APS. They avoid duplicate placements on the same floor. Some effects still need in-game verification. |
| Friendly fire | When the server confirms friendly fire is off, bots can provide closer fire support. They still check for blocked shots, self-damage and flash exposure. Missing or stale settings keep the stricter checks. |
| Aiming and tracking | [Weapon handling](BotPolicy/handling.h) accounts for yaw and pitch rates, relative motion, elevation and slant range. Fast reactions coupled with large aim changes increase the chance of a wide miss. Five skill bands concentrate most bots in the middle. Vehicle gunners and grenade throws also have aim error. |
| Aiming down sights | Infantry [choose whether to request zoom](BotPolicy/zoom.h) based on range, weapon, speed and pressure. Close encounters favor hip fire. A per-round model adjusts the odds using eligible bursts. Server input readback has been verified. The first-person sight animation still needs confirmation. |
| Flanks and reinforcements | When a team under pressure holds only its home flag or has lost all flags, up to one squad per wave can reinforce an underused flank. Flankers may pass up distant targets off to the side to keep moving. The deployment queue prioritizes longer waits while preserving the revive window and the engine's deployment checks. See the [Metro route trials](Learning/地铁通路复测.md) and [deployment tests](Learning/地铁出口与开镜.md) in Chinese. |
| Smoke at choke points | Soldiers are more likely to bring smoke when their squad runs out. On Metro Conquest Large, a model uses nearby teammates' engagements and health to estimate risk over the next 3.5 seconds and adjust the chance of throwing smoke. A recent contact report can prompt a throw between the lead soldier and the threat. See the [Metro smoke trials](Learning/地铁交火口.md) in Chinese. |
| Under pressure | Health, cover, support and enemy fire influence whether to trade shots, recover behind cover or relocate. Seeing a bot reload briefly reduces the estimated threat from that opponent. Other enemies still count. Wounded or low-ammo bots can ask for help and look for packs or boxes. |
| Moving between flags | [Movement](Learning/玩家中心与兵种.md) considers elevation, different floors, connected paths and teammate distribution. Some bots rotate early and try sprint jumps where the approach and landing permit. Detour outcomes can change the ranking of exits during a round. |
| Defending objectives | [Reinforcement decisions](Learning/临时回防.md) account for lost capture progress, incoming contacts, engaged teammates and other threatened flags. Bots can intercept attackers or leave the situation to teammates already nearby. Assignments expire as the danger passes. |
| Team strategy | [Squad objectives](BotPolicy/strategy.inc) reflect flag control, friendly positions, spotted vehicles, recent contacts and other squads already heading there. A preference for the current objective reduces reversals. |
| Raids and breakouts | The [squad policy](Learning/突围.md) can launch raids during normal play. If the team stalls, the model increases the odds of a detour while other squads keep up frontal pressure. Raiders can bypass distant contacts, hide a beacon and make room for reinforcements to flank or take the flag. |
| Enemy equipment | Bots can fire short bursts at identified enemy beacons and T-UGS after checking visibility, smoke and friendly fire. They may avoid a recently observed claymore placement. |
| Pursuit and disengagement | A [pursuit model](BotPolicy/pursuit.inc) weighs infantry markers, footsteps, firing cues and recent visual contact against the current route. Seeing a wounded opponent makes pursuit more likely. Bots can break off as recovery estimates, reported reinforcements, support and travel risks change. |
| Moving deliveries | Carriers can drop ammo or medical supplies within 5 m along each horizontal axis and 1.25 m vertically. They also drop supplies periodically in safe locations without a request, prioritizing nearby players, groups and flags. They check for walls and nearby supplies on the same floor. |
| Escaping loops | Automatic reloads release their input when the timer expires so steering and recovery can resume. A rolling four-second window uses elevation throughout the walk to distinguish stairs from loops. When a bot gets close to a waypoint on another floor without gaining or losing height, the planner can favor another entrance. [Prison trials (Chinese)](Learning/折返与错层.md) still show some loops. |
| Squad routes | Squads can split across the front before a team is pinned down. A [local learner](BotPolicy/lane_learning.inc) rewards actual progress through unused approaches, survival and joint advances. A [trained pair of models](Learning/小队分合训练.md) helps members choose between widening their firing angles and regrouping. Soldiers scan on the run and can slow down for fresh threats. |
| Approaching corners and splitting routes | A terrain model estimates available space, connections between floors, overhead levels and short drops. Sprinters check ahead at shoulder width. Under heavy fire or smoke, one squad is favored to hold the approach while others look for quieter paths. If those are blocked too, bots can use smoke and evasive movement to advance. |
| Combined arms | [Infantry](BotPolicy/combined.inc) can screen a vehicle's approach from the flanks. Engineers favor driving, screening and repairs, and try to carry both a repair tool and a launcher. |
| Transport | [Newly deployed bots](BotPolicy/lift.inc) can board friendly vehicles, operate gunner seats, dismount in narrow streets or parachute from transport helicopters. Drivers usually retain valuable vehicles. Bots can try to take over abandoned enemy vehicles. |
| Vehicle crews | [Crew allocation](BotPolicy/fleet.inc) favors engineers and groups drivers and key gunners into as few squads as practical. Drivers report immobilization to their team and hold under fire. After evacuation they can ask an allied engineer to clear the empty vehicle. |
| Emplacements | Experimental support covers selected machine guns and anti-vehicle launchers. It depends on the engine exposing a usable seat and a controllable weapon. Automated scenarios cover these decisions. Live use remains unconfirmed. |
| Squads and kits | Bots try to fill the player's five-person squad. [Class selection](BotPolicy/roster.inc) weighs anti-vehicle, medical and ammo demand alongside the current team composition at redeployment. Medics favor advancing teammates. A player leading the push gets extra weight, while holding back frees the medic to help others. |
| Following around corners | In Operation Locker on Conquest Large, medics escorting a bot favor its recent route and allow for brief stops at corners. Other maps retain the previous escort behavior. See the [trial results and limits (Chinese)](Learning/跟随与通路.md). |
| Downed teammates | [Medics](BotPolicy/medic_host.inc) favor defibrillators paired with M18 smoke. They can use cover, smoke and reload windows or take a chance in the open. A downed player gets priority for a fast attempt. When time and the throw path permit, the medic can screen the route, draw paddles on approach and look for an exit at release. |

### Lead with the Q wheel

The player directs their first squad by default. After a switch, the destination squad may keep its leader. Newly deployed bots get priority for vacancies, up to five squad members. This leadership role belongs to the AI. The game controls its own squad leader icon.

**No chat commands are required.** Face a target and use Go Go Go on the Q wheel. The message carries no flag ID, so bots use the player's heading or fall back to the squad objective. Available squadmates can respond when their leader takes damage at low health. The wheel also supports medical, ammo, repair, ride, boarding and exit requests. Negative cancels tactical requests issued by the caller.

The tactical planner runs off the field without assigning a soldier as commander. When the roster confirms a [native commander](Learning/原生指挥官.md), that team's automated attack orders pause. A matching commander can use friendly team chat to request an attack with `!go B`, prioritize relief with `!defend A`, or cancel with `!cancel`. These commands have been tested with simulated senders. Live seat access, map clicks and native assets remain unverified. Squad leaders retain local discretion. Routine calls stay in squad chat, and other squads cannot divert a player-led squad with an automated broadcast.

Two models estimate flag progress over 24 seconds and how far surviving troops can advance over 12 seconds. The decision takes account of team and squad class mix, health, primary ammunition, rockets and supplies. Engineers can request ammunition from nearby squads. A persistent shortage under vehicle pressure can shift the next eligible spawn to Support. In exceptional cases an idle Recon far from objectives may redeploy, potentially costing a ticket. See [command and supply constraints](BotPolicy/README.md#指挥官与小队长).

Optional commands include `!sq` for squad IDs, `@12 sos` for a specific teammate and `!go B` for a flag. Metro large conquest matches letters by flag position once navigation is ready. Other maps use server index order. Player-entered text remains visible to the selected chat audience.

The server combines duplicate Q-wheel ammo requests from the same broadcast. Support bots favor ammo boxes and can approach teammates before a request. For undirected requests, the squad may receive a clock bearing and distance to friendly ammo within 16 m on the same floor with a clear line of sight. Chat delivery and pickup by a human still need verification.

### Assisted revives with the original Mod

Select Conquest Large, enable tactical bots (`战术人机（实验）`) and check `原包协同救援（实验）` before starting the server. The second option is off by default. It allows the original Mod to control up to a quarter of the starting bot count, rounded up and capped at 16. **The original Mod also influences movement, aim and firing for these bots.** This can change the pace of combat. Stopping the server restores the tactical configuration. Uncheck the option before the next match to return to tactical control alone.

In two five-minute bot-only trials with 64 bots on Pearl Market, engine reports recorded six bot-to-bot revives with the original medic feature enabled and zero with it disabled. This confirms that revives can occur in the combined setup. The sample cannot establish a success rate. **Human players giving or receiving revives on the tactical server and the tactical controller reviving teammates independently remain unverified.** See the [controlled test](Learning/原包救援对照.md) and [rescue behavior](BotPolicy/README.md#v155-医疗兵跟随与救援).

Respawn timers are unchanged. Recent contact reports help identify safe squadmates behind the main engagement. The policy considers nearby friendly activity, a confirmed squad beacon and the model’s estimate of remaining on foot nine seconds later. Automatic deployment can request a squadmate or use the default engine process. Bots can board vehicles after deployment. Direct selection of a beacon, flag or vehicle as a spawn point remains unverified.

## From observations to actions

1. **Perception and constraints**　The server-side C module filters candidate actions using visibility, time and navigation checks. For instance, a solid obstruction rules out a prefire ray.
2. **Positioning and combat**　The [spatial policy](BotPolicy/spatial.inc) scores the current position and nearby connected alternatives. Height, path cost, flags, allies and recent reports help the model find positions on a flank or higher ground. Small models independently evaluate contact, damage response and reinforcement counts.
3. **Execution and feedback**　The server handles pathfinding, turning, aiming, reloads, equipment changes and action conflicts. Rescue, evasion or a blocked path can interrupt a plan. Match analysis distinguishes action commands, inventory changes and engine-confirmed outcomes.

### Multithreaded AI decisions

Tactical bots in Conquest Large use [one to four native worker threads](BotPolicy/path_pool.inc) by default, depending on the number of logical processors. The server thread reads match state and copies available observations. Workers search infantry routes on a read-only navigation graph, analyze nearby allies, contact reports and crowding, and score positions on different floors. The server continues ticking. It checks the bot, map and assignment before applying results, performing physics checks and issuing actions. Vehicles, special routes and timeouts retain the host planner. Daily play requires no Python process.

Squadmates can take separate approaches across floors or move together. The policy samples choices using health, combat, spacing and detour costs. Later observations of the same pair and their combat outcomes inform subsequent choices. Bots can preview three directions before a short gap jump. They check head, foot and shoulder clearance again at takeoff and require extra room to run out after landing across a deep gap.

[Optional local route tables](Learning/README.md#局部多层路径) cover a multilevel approach on Pearl Market and a park passage on Operation Metro. The passage guides infantry already heading that way and yields to combat or urgent assignments. Regular navigation works without these locally generated files. The surveyed areas cover only part of each map, so some buildings or objectives may remain inaccessible.

No launcher changes are needed. For comparisons, set `BF4_AI_WORKERS` before starting the launcher. Use `0` to disable this pool or `1` through `4` to set its size. See the [training and profiling notes](Learning/README.md).

Infantry aiming error increases quadratically with angular speed. Each fast sweep has about a 2% chance of reduced turn error, sampled once per sweep. The probability applies only to this error term. Hit and headshot rates also depend on the rest of the encounter.

The locally cached navigation graph provides connections between floors. Bots recheck nearby obstructions, prioritizing predicted fragmentation grenade landing areas. A previously blocked gap must pass repeated ground, width and headroom checks before the planner can use it temporarily. The host cannot identify destructible walls in advance, and bots do not assign demolition targets.

### Inference, difficulty and training

Infantry check pose and visibility before choosing between head and torso aim. Under fire, bots can duck, strafe, jump or weave toward cover. Lateral runs narrow as bots approach their destination. BF4 controls whether a weapon can fire during a jump. The host lacks reliable hit location data, so head aim counts cannot measure headshot rates.

The same soldier can open with volume fire and wait for a steadier shot on the next burst. Automatic weapons select the trigger threshold separately from taps, bursts and sustained fire. Turn speed, distance, visible target area and movement affect aim. The current host lacks reliable sight transition, attachment and class bonus data. These inputs have an explicit unknown state.

Under fire, infantry estimate the threat direction from recent footsteps, nearby bot discharges and available damage reports. A model compares holding, strafing, sprinting and weaving across a lane. It samples protection along the route and at the destination. When pressing an opening, bots can swing wide, crouch, jump or keep aiming. Round-local feedback uses survival, displacement and actual firing. Sound provides a rough bearing. Prefire has separate obstruction and friendly-fire checks. See the [training notes](Learning/README.md).

- **CPU and GPU**　The [launcher](OfflineLauncher/Advisor.cs) receives batches of spotting and combat movement requests asynchronously through local shared memory. Auto uses the CPU. GPU mode runs these models on CUDA with CPU fallback on failure or timeout. Pathfinding, physics and other small models stay on the server.
- **Rules and balancing**　Rules-only mode disables launcher inference and switches several policies to rules. Built-in contact and injury scoring still runs on the server. Optional [dynamic balancing](Learning/README.md#动态平衡) improves aim, recoil control and aggression for selected infantry on a team pinned near its last flag or far behind on tickets. It normally selects 8 of 32 bots, rising to 12 under sustained pressure. Only the stronger boost applies. Player attributes, health, damage and tickets remain unchanged.
- **How models are trained**　[Prefire and advance timing](Learning/战术协作.md) use adversarial training with discriminator feedback and Double DQN respectively. [Spatial selection](Learning/战术训练V2.md) uses simplified self-play and policy gradients. Contact and injury models fit action values on synthetic samples. [Multi-agent experiments on local servers](Learning/实战协作训练.md) and [side-swapped comparisons](Learning/对抗训练与脱困.md) run separately from the gameplay build.
- **How we evaluate changes**　With the same map and population, compare first-shot time, number of bots in contact, distinct opponents seen in short windows, stuck events and server frame time. Human playtests check support, rescue and the pace of a push. Bot-only results cannot predict a player's kill count.

## 3D navigation lab

Select a soldier in the [navigation lab](Learning/navigation/README.md) to trace their movement, inspect their next waypoint and see how they respond to obstacles. This replay comes from a 30 vs. 30 bot match on Operation Locker. Blue and orange arrows show the two teams. The white line connects waypoints, and the dashed yellow line points to the destination.

![Operation Locker replay showing both teams approaching a passage and a list of suspected loops](Learning/navigation/screenshots/locker.png)

| Operation Metro · Height slice | Pearl Market · Route comparison |
| --- | --- |
| [![A height slice around bot 21 on Operation Metro](Learning/navigation/screenshots/metro.png)](Learning/navigation/screenshots/metro.png) | [![Shortest and risk-weighted paths on Pearl Market](Learning/navigation/screenshots/market.png)](Learning/navigation/screenshots/market.png) |
| Isolate a height range to see if the soldier reached the intended floor. | The white path minimizes distance. The green path also accounts for predicted movement delays. |

The screenshots show locally generated walkable surfaces and anonymous infantry traces. The experimental model remains offline. Its prediction error exceeded the constant baseline in both Pearl Market trials. [Inspect a loop](Learning/navigation/README.md#从回放定位折返) · [Training results](Learning/navigation/training.md)

## Runtime and development requirements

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

### Choosing sides

Before launch, choose automatic assignment (自动分配), Team 1 or Team 2. The launcher reads faction overrides from the room template. If you select a team, wait for the launcher to show your current team before deploying. Preselection will never end a life.

During a match, select the other team and click **换边并重部署**. This ends your current life if alive and keeps the map and round running. The launcher checks the roster to confirm your side. Choose automatic and click 取消选边 to clear the preference while keeping your current team. Tactical servers can temporarily free a seat. A stock test bot switched both ways during one round. Human transfers on the tactical server still need verification. See the [test notes](Learning/research/README.md#本机选边) and [spectator recording research](Learning/观战录制.md) in Chinese.

## Development and verification

The linked technical notes are primarily in Chinese.

| Location | Where to start |
| --- | --- |
| [BotPolicy](BotPolicy/README.md) | `prepare.py` adapts upstream sources, `weapons.h` and `handling.h` control gun handling, and `teamplay.inc` handles team coordination |
| [Learning](Learning/README.md) | Training, evaluation and comparisons, including [reinforcements](Learning/临时回防.md) and [spatial and team policies](Learning/战术训练V2.md) |
| [3D navigation lab](Learning/navigation/README.md) | Inspect layered walkable surfaces, replay local bot trials or follow them live, compare paths, and train offline navigation policies. Maps, traces and candidate weights stay local. The interface and guide are in Chinese. |
| [BF4 research index](Learning/research/README.md) | Chinese reference guide, searchable public EBX metadata, local map and mode inventory, and a multilayer movement comparison |
| [OfflineLauncher](OfflineLauncher) | C# launcher, controller support, input method handling, inference and service management |
| [tools](tools) | Standalone build and environment checks |

Reuse the PowerShell variables from the build steps. Standalone tests do not launch the game. The last command also compiles the upstream integration without loading it.

```powershell
& $python .\BotPolicy\verify.py --zig $zig
& $python -m unittest discover -s BotPolicy
& $python -m unittest discover -s Learning
& $python -m unittest discover -s Learning/navigation
.\tools\TestLauncher.ps1
& $python .\BotPolicy\verify.py --zig $zig --src $src
```

Launcher tests use temporary settings on a Windows desktop and require no game installation. The training suite skips three optional tests by default. Set `BF_ARENA_PROBE` and `BF_ARENA_ZIG` to the route sampler and Zig executables respectively. Set `BF_ARENA_TEST=1` to enable the CUDA test when its dependencies are available.

The standard build uses [spatial-152.npz](Learning/spatial-152.npz). C headers and C# sources contain additional weights, including the reinforcement policy. Git includes these models. Rebuild and compare results after editing a policy. Local logs, navigation caches, full experimental checkpoints and Python environments are excluded. Paths and results in historical reports are examples.

The launcher's training center separately requires a Python environment and `v2\code` under `%LOCALAPPDATA%\BF4Offline\tests\engagement-v1`. The standard build does not install that environment. Pass `-Game` or set `BF4_GAME` for live experiments. Read the experiment instructions first. Some scripts temporarily replace the tactical module and start local services, so run them only when nobody is playing.

## Project scope

This is an unofficial project. Its source is publicly visible and currently has no license attached. The game and third-party Mod files remain subject to their respective owners' terms.
