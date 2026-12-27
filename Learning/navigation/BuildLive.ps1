# Local, disposable telemetry build. Never install or load a module here.
[CmdletBinding()]param(
    [Parameter(Mandatory)][string]$Folder,
    [string]$Policy,
    [string]$Lab="$env:LOCALAPPDATA\BF4Offline\tests\engagement-v1",
    [string]$Python="$Lab\training-cu128\Scripts\python.exe",
    [string]$Zig="$Lab\compiler\ziglang\zig.exe",
    [string]$SourceDir="$Lab\src",
    [switch]$Arm
)
$ErrorActionPreference='Stop'
if(!$Policy){$Policy=Join-Path $PSScriptRoot '..\spatial-152.npz'}
if (Test-Path -LiteralPath $Folder) { throw 'Build in a fresh folder' }
$Folder=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Folder)
if ($Folder -notmatch '^[a-zA-Z]:\\' -or $Folder.Length -gt 225) { throw 'Use a short local folder' }
$source=Join-Path $PSScriptRoot '..\..\BotPolicy'
$env:ZIG_GLOBAL_CACHE_DIR=Join-Path $Lab 'zig-cache'
$env:ZIG_LOCAL_CACHE_DIR=Join-Path $Lab 'local-cache'
& $Python "$source\prepare.py" $SourceDir $Folder
if($LASTEXITCODE){throw 'Could not prepare module'}
Copy-Item -LiteralPath $Policy -Destination "$Folder\frozen.npz"
& $Python "$PSScriptRoot\..\spatial.py" $Folder --export "$Folder\frozen.npz"
if($LASTEXITCODE){throw 'Invalid policy'}

function Edit-LiveAnchor([string]$sourceText,[string]$anchor,[string]$replacement){
    if($sourceText.IndexOf($anchor,[StringComparison]::Ordinal) -lt 0 -or
       $sourceText.IndexOf($anchor,[StringComparison]::Ordinal) -ne $sourceText.LastIndexOf($anchor,[StringComparison]::Ordinal)){
        throw "Expected one staged anchor: $anchor"
    }
    return $sourceText.Replace($anchor,$replacement)
}
$utf8=New-Object System.Text.UTF8Encoding($false)
$code=[IO.File]::ReadAllText("$Folder\core.c")
$anchor='static void steer_bot(int i, BotDrive *d)'
$start=@'
static void bp_live_sample(void);
static int bp_live_ray_ready;
typedef struct { unsigned frame; float x,z,goal[3]; } BPLiveSteer;
static BPLiveSteer bp_live_steer[MAX_BOTS];
'@
$code=Edit-LiveAnchor $code $anchor ($start+"`n"+$anchor)
$anchor='bp_corner(i,so,d,pos,&wx,&wz,fine);'
$code=Edit-LiveAnchor $code $anchor ($anchor+"`n    bp_live_steer[i]=(BPLiveSteer){H->frame,wx,wz,{tx,ty,tz}};")
$anchor='if (!caster) return 0;'
$code=Edit-LiveAnchor $code $anchor ($anchor+"`n    bp_live_ray_ready=1;")
$anchor='PERF(15, "drive_bots", drive_bots());'
$code=Edit-LiveAnchor $code $anchor ($anchor+"`n    bp_live_sample();")
[IO.File]::WriteAllText("$Folder\core.c",$code+"`n"+'#include "live_sample.inc"'+"`n",$utf8)
Copy-Item -LiteralPath "$PSScriptRoot\live_sample.inc" -Destination "$Folder\live_sample.inc"
# UTF-16 numeric constants keep non-ASCII paths intact without C-escaping.
$units=($Folder.ToCharArray()|ForEach-Object {[int]$_}) -join ','
[IO.File]::WriteAllText("$Folder\live_path.h","static const wchar_t bp_live_directory[]={$units,0};",$utf8)
& $Zig cc -DBF_ARENA=1 -DBF_SPATIAL=1 -DBF_SPATIAL_LIVE=1 -std=gnu11 -O2 -shared "$Folder\core.c" "$Folder\chat.c" "$Folder\nav.c" -lws2_32 -o "$Folder\BotModCore.dll"
if($LASTEXITCODE){throw 'Could not link trial module'}
if($Arm){New-Item -ItemType File -Path "$Folder\live.arm" | Out-Null}
Get-FileHash -LiteralPath "$Folder\frozen.npz","$Folder\BotModCore.dll" | Format-List Path,Hash
