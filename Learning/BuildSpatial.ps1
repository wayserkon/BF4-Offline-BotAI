# Create a new standalone local-server module from fixed weights.
# No changes to the installed files or to the training center.
[CmdletBinding()]param(
    [Parameter(Mandatory)][string]$Folder,
    [Parameter(Mandatory)][string]$Policy,
    [string]$Lab="$env:LOCALAPPDATA\BF4Offline\tests\engagement-v1",
    [string]$Python="$Lab\training-cu128\Scripts\python.exe",
    [string]$Zig="$Lab\compiler\ziglang\zig.exe",
    [string]$SourceDir="$Lab\src",
    [switch]$TestCrossings
)
$ErrorActionPreference='Stop'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $Lab 'zig-cache'
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $Lab 'local-cache'
$source=Join-Path (Split-Path $PSScriptRoot -Parent) 'BotPolicy'
if(Test-Path -LiteralPath $Folder){throw 'Build in a fresh folder'}
& $Python "$source\prepare.py" $SourceDir $Folder
if($LASTEXITCODE){throw 'Could not prepare module'}
Copy-Item -LiteralPath $Policy -Destination "$Folder\frozen.npz"
& $Python "$PSScriptRoot\spatial.py" $Folder --export "$Folder\frozen.npz"
if($LASTEXITCODE){throw 'Invalid policy'}
$extra = @()
if($TestCrossings){ $extra += '-DBP_ROUTE_TRIAL=1' }
& $zig cc @extra -DBF_ARENA=1 -DBF_SPATIAL=1 -DBF_SPATIAL_LIVE=1 -std=gnu11 -O2 -shared "$Folder\core.c" "$Folder\chat.c" "$Folder\nav.c" -lws2_32 -o "$Folder\BotModCore.dll"
if($LASTEXITCODE){throw 'Could not link module'}
$strings=[Text.Encoding]::ASCII.GetString([IO.File]::ReadAllBytes("$Folder\BotModCore.dll"))
if($strings.Contains('duel %u') -or $strings.Contains('spX %u') -or $strings.Contains('spD %u')){throw 'Trial telemetry in daily binary'}
Get-FileHash -LiteralPath "$Folder\frozen.npz","$Folder\BotModCore.dll" | Format-List Path,Hash
