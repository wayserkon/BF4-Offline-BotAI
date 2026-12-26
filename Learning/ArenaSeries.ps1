# Private, unattended run only. Restore the exact module installed before the test.
[CmdletBinding()]param(
 [Parameter(Mandatory)][string]$Folder,
 [string]$Game=$env:BF4_GAME,
 [string]$Lab="$env:LOCALAPPDATA\BF4Offline\tests\engagement-v1",
 [string]$Policy="$Lab\v2\center\checkpoint.npz",
 [string[]]$Maps=@('XP3_MarketPl','MP_Prison'),
 [ValidateRange(90,3600)][int]$Seconds=180,
 [switch]$Fit,
 [switch]$Roles,
 [string]$RoleWeights,
 [string]$Spatial,
 [ValidateRange(0,2)][int]$OriginalSide=0
)
$ErrorActionPreference='Stop'
if([string]::IsNullOrWhiteSpace($Game)){throw 'Pass -Game or set BF4_GAME to the BF4 directory.'}
$server=Join-Path $Game 'OfflineAI\Server'
$module=Join-Path $server 'BotModCore.dll'
$py=Join-Path $Lab 'training-cu128\Scripts\python.exe'
$zig=Join-Path $Lab 'compiler\ziglang\zig.exe'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $Lab 'zig-cache'
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $Lab 'local-cache'
function Assert-ArenaFree {
    if((Get-Process bf4_Server_Final,bf4_no_drm,BF4OfflinePad,BF4BlazeServer*,bf4,bf4_x86,BF4TacticsEval -ErrorAction SilentlyContinue) -or
       (Test-Path "$Game\BF4TacticsEval.exe")){throw 'Local game or test already running'}
}
Assert-ArenaFree
if($Spatial -and ($Roles -or $RoleWeights)){throw 'Use one policy per trial'}
if($OriginalSide -and !$Spatial){throw 'Duel needs a spatial policy'}
if(Test-Path $Folder){throw 'Use a new trial folder'}
$Folder=(New-Item -ItemType Directory -Path $Folder).FullName
if(!$Spatial){Copy-Item -LiteralPath $Policy -Destination "$Folder\policy.npz"}
$src=Join-Path (Split-Path $PSScriptRoot -Parent) 'BotPolicy'
$build="$Folder\module"
& $py "$src\prepare.py" "$Lab\src" $build
if($LASTEXITCODE){throw 'Prepare failed'}
if(!$Spatial){
    Push-Location $PSScriptRoot
    try {
        & $py -c "from arena import *;import sys;export(Path(sys.argv[2]),np.load(sys.argv[1],allow_pickle=False)['w'])" "$Folder\policy.npz" "$build\arena_weights.h"
        if($LASTEXITCODE){throw 'Invalid model'}
    } finally { Pop-Location }
}
$dll="$build\BotModCore.dll"
$defines=@('-DBF_ARENA=1')
if($Spatial){
    Copy-Item -LiteralPath $Spatial -Destination "$Folder\spatial.npz"
    & $py "$PSScriptRoot\spatial.py" $build --export "$Folder\spatial.npz"
    if($LASTEXITCODE){throw 'Spatial policy export failed'}
    $defines+='-DBF_SPATIAL=1'
    if($OriginalSide){
        & $py "$PSScriptRoot\duel_build.py" "$Lab\src" $build $OriginalSide
        if($LASTEXITCODE){throw 'Original infantry dispatch failed'}
        $defines+='-DBF_DUEL=1'
    }
}
if($Roles -or $RoleWeights){
    $options=@()
    if($RoleWeights){$options=@('--weights',$RoleWeights)}
    & $py "$PSScriptRoot\roles.py" $build @options
    if($LASTEXITCODE){throw 'Role training failed'}
    $defines+='-DBF_ROLES=1'
}
& $zig cc @defines -std=gnu11 -O2 -shared "$build\core.c" "$build\chat.c" "$build\nav.c" -lws2_32 -o $dll
if($LASTEXITCODE){throw 'Compile failed'}
Assert-ArenaFree
$test=(Get-FileHash $dll).Hash
Copy-Item -LiteralPath $module -Destination "$Folder\previous.dll"
$before=(Get-FileHash "$Folder\previous.dll").Hash
try {
    if($before -ne (Get-FileHash $module).Hash){throw 'Changed baseline'}
    Copy-Item -LiteralPath $dll -Destination $module -Force
    & "$PSScriptRoot\Series.ps1" -Game $Game -Folder "$Folder\matches" -Maps $Maps -Seconds $Seconds -Bots 64 -Mode gpu -Scores
} finally {
    if((Get-Process bf4_Server_Final -ErrorAction SilentlyContinue) -or (Get-FileHash $module).Hash -ne $test){
        throw "Changed server or module. Original retained at $Folder\previous.dll"
    }
    Copy-Item -LiteralPath "$Folder\previous.dll" -Destination $module -Force
    if($before -ne (Get-FileHash $module).Hash){throw 'Failed to restore daily build'}
}
if(!(Test-Path "$Folder\matches\summary.csv") -or @(Import-Csv "$Folder\matches\summary.csv").Count -ne $Maps.Count){
    Write-Output 'Trial interrupted, skipping training'
    return
}
$extra=@()
if($Fit){$extra=@('--fit')}
$reader=if($Spatial){'spatial_real.py'}else{'arena_real.py'}
& $py "$PSScriptRoot\$reader" "$server\BotMod_25205.log" $Folder @extra
if($LASTEXITCODE){throw 'Invalid trajectory or model update'}
