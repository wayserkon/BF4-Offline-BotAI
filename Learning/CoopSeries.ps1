# One on-policy batch or a deterministic evaluation on a private, unattended server.
[CmdletBinding()]
param(
    [Parameter(Mandatory)][string]$Folder,
    [Parameter(Mandatory)][ValidateSet('Train','Validate')][string]$Mode,
    [Parameter(Mandatory)][string[]]$Maps,
    [string]$Game=$env:BF4_GAME,
    [string]$Lab="$env:LOCALAPPDATA\BF4Offline\tests\engagement-v1",
    [string]$Actor,
    [ValidateRange(-1,63)][int]$Proxy=-1,
    [ValidateSet(60,62,64)][int]$Bots=64,
    [ValidateRange(90,3600)][int]$Seconds=300,
    [ValidateRange(1,2147483647)][int]$Seed=193857
)
$ErrorActionPreference='Stop'
if([string]::IsNullOrWhiteSpace($Game)){throw 'Pass -Game or set BF4_GAME to the BF4 directory.'}
if($Proxy -ge $Bots){throw 'Proxy must be a member of this roster'}
$policy=Join-Path (Split-Path $PSScriptRoot -Parent) 'BotPolicy'
$python=Join-Path $Lab 'training-cu128\Scripts\python.exe'
$zig=Join-Path $Lab 'compiler\ziglang\zig.exe'
$live=Join-Path $Game 'OfflineAI\Server\BotModCore.dll'
$log=Join-Path $Game 'OfflineAI\Server\BotMod_25205.log'
function Assert-TrialIdle {
    if((Get-Process bf4_Server_Final,bf4_no_drm,BF4OfflinePad,BF4BlazeServer*,bf4,bf4_x86,BF4TacticsEval -ErrorAction SilentlyContinue) -or
       (Test-Path -LiteralPath (Join-Path $Game 'BF4TacticsEval.exe'))){throw "Server busy"}
}
Assert-TrialIdle
if(Test-Path -LiteralPath $Folder){throw 'Use a new output folder'}
$Folder=(New-Item -ItemType Directory -Path $Folder).FullName
$build=Join-Path $Folder 'module'
$saved=Join-Path $Folder 'previous.dll'
$run=Join-Path $Folder 'matches'
& $python "$policy\prepare.py" "$Lab\src" $build
if($LASTEXITCODE){throw 'Preparation failed'}
$start=@()
if($Actor){
    $Actor=(Resolve-Path -LiteralPath $Actor).Path
    $start=@('--start',$Actor)
}
Push-Location $PSScriptRoot
try{
    & $python -c 'from mappo import *; import sys; export(read_actor(sys.argv[2]) if len(sys.argv)>2 and sys.argv[2] else np.zeros((17,3)),Path(sys.argv[1]))' "$build\coop_weights.h" $Actor
    if($LASTEXITCODE){throw 'Actor export failed'}
}finally{Pop-Location}
$flag=if($Mode -eq 'Train'){1}else{2}
$dll=Join-Path $build 'BotModCore.dll'
& $zig cc "-DBF_LEAGUE=$flag" "-DBF_PROXY=$Proxy" "-DBF_SEED=$($Seed)u" -std=gnu11 -O2 -shared "$build\core.c" "$build\chat.c" "$build\nav.c" -lws2_32 -o $dll
if($LASTEXITCODE){throw 'Compilation failed'}
Assert-TrialIdle
Copy-Item -LiteralPath $live -Destination $saved
$before=(Get-FileHash $saved).Hash
$test=(Get-FileHash $dll).Hash
if($before -ne (Get-FileHash $live).Hash){throw 'Unexpected baseline change'}
try{
    Copy-Item -LiteralPath $dll -Destination $live -Force
    & "$PSScriptRoot\Series.ps1" -Game $Game -Folder $run -Maps $Maps -Seconds $Seconds -Mode policy -Bots $Bots -Scores:($Proxy -ge 0)
}finally{
    Assert-TrialIdle
    if((Get-FileHash $live).Hash -ne $test){throw 'Live module changed during trial'}
    Copy-Item -LiteralPath $saved -Destination $live -Force
    if((Get-FileHash $live).Hash -ne $before){throw 'Restore failed'}
}
$summary=@(Import-Csv "$run\summary.csv")
if($summary.Count -ne $Maps.Count){throw 'Stopped early; skipping update'}
$read=@()
$write=@()
if($Mode -eq 'Validate'){$read=@('--eval')}
else{$write=$start+@('--output',"$Folder\actor.h")}
& $python "$PSScriptRoot\rollouts.py" $log $run @read
if($LASTEXITCODE){throw 'Invalid rollouts'}
& $python "$PSScriptRoot\mappo.py" $run @write
if($LASTEXITCODE){throw 'Training or evaluation failed'}
