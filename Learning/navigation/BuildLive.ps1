# Local, disposable telemetry build. Never install or load a module here.
[CmdletBinding()]param(
    [Parameter(Mandatory)][string]$Folder,
    [string]$Policy,
    [string]$Lab="$env:LOCALAPPDATA\BF4Offline\tests\engagement-v1",
    [string]$Python="$Lab\training-cu128\Scripts\python.exe",
    [string]$Zig="$Lab\compiler\ziglang\zig.exe",
    [string]$SourceDir="$Lab\src",
    [switch]$Arm,
    [switch]$NoZoom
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
typedef struct {
    unsigned frame;
    float x,z,goal[3],raw[3],plan[2],bend[2];
    int fine,escape,wallpass;
} BPLiveSteer;
static BPLiveSteer bp_live_steer[MAX_BOTS];
static unsigned bp_live_exit[MAX_BOTS],bp_live_chase[MAX_BOTS];
static int bp_live_role[MAX_BOTS];
typedef struct {unsigned frame; char *life; int id,mode; float x,z;} BPLiveOrder;
static BPLiveOrder bp_live_order[MAX_BOTS];
static void bp_live_source(int i,char *life,BotDrive *d,int id){
    bp_live_order[i]=(BPLiveOrder){H->frame,life,id,d->mode,d->tx,d->tz};
}
'@
$code=Edit-LiveAnchor $code $anchor ($start+"`n"+$anchor)
$anchor='bpu_goal(i,so,pos,&tx,&ty,&tz);'
$code=Edit-LiveAnchor $code $anchor ("BPLiveSteer live={.raw={tx,ty,tz}};`n    "+$anchor)
$anchor='else route_point(i, pos, tx, ty, tz, &wx, &wz, &last);'
$code=Edit-LiveAnchor $code $anchor ($anchor+"`n    live.plan[0]=wx;live.plan[1]=wz;")
$anchor='if(bpw_pass(i,so,d,pos,&wx,&wz)){fine=1;last=0;}'
$code=Edit-LiveAnchor $code $anchor 'if(bpw_pass(i,so,d,pos,&wx,&wz)){fine=1;last=0;live.wallpass=1;}'
$anchor='bp_corner(i,so,d,pos,&wx,&wz,fine);'
$capture=@'
live.bend[0]=wx;live.bend[1]=wz;live.fine=fine;live.escape=!fine && bf_exiting(i);
    bp_corner(i,so,d,pos,&wx,&wz,fine);
    live.frame=H->frame;live.x=wx;live.z=wz;
    live.goal[0]=tx;live.goal[1]=ty;live.goal[2]=tz;
    bp_live_steer[i]=live;
'@
$code=Edit-LiveAnchor $code $anchor $capture
# Tag only the branch which accepted an order, without calling the selector twice.
$orders=[ordered]@{
    'bp_help_route(i,pos)'=1
    'bf_rendezvous(i,pos)'=2
    'br_moves[i].rank>=8 && br_move(i,pos)'=3
    'bp_respond(i) || (br_moves[i].rank<8 && br_move(i,pos))'=11
    'bpr_grid.nodes && bpr_order(i,pos,raidTarget>=0?raidTarget:bp_strategy_goal(team,player_squad(H->bots[i])))'=4
    'bp_break_march(i,pos)'=13
    'raidTarget<0 && bp_wing_order(i,pos)'=5
    'v2_order(i,pos)'=6
    'bp_shift(i,pos)'=7
    'bp_team_move(i,pos)'='bp_live_role[i]'
    'bp_sweep(i,t,pos)'=12
}
foreach($condition in $orders.Keys){
    $id=$orders[$condition]
    $anchor="if($condition)continue;"
    $tagged="if($condition){bp_live_source(i,so,d,$id);continue;}"
    if($id -eq 11){
        $tagged='if(bp_respond(i)){bp_live_source(i,so,d,11);continue;} if(br_moves[i].rank<8 && br_move(i,pos)){bp_live_source(i,so,d,3);continue;}'
    }
    $code=Edit-LiveAnchor $code $anchor $tagged
}
foreach($anchor in @('d->on = 1; d->mode = 3; d->tx = tx; d->tz = tz; g_stopNear[i] = 1.0f;',
                     'd->on = 1; d->mode = 3; d->tx = fp[0]; d->tz = fp[2];')){
    $code=Edit-LiveAnchor $code $anchor ($anchor+' bp_live_source(i,so,d,9);')
}
$squad=[IO.File]::ReadAllText("$Folder\squad_host.inc")
$anchor='BPMapOrder order=bp_read_map(i,pos,goal);'
$squad=Edit-LiveAnchor $squad $anchor ('bp_live_role[i]=8;'+$anchor)
foreach($anchor in @('else if(s->human && s->medic){','else if(s->medic && s->partner>0 && s->partner<=H->botCount){')){
    $squad=Edit-LiveAnchor $squad $anchor ($anchor+'bp_live_role[i]=10;')
}
[IO.File]::WriteAllText("$Folder\squad_host.inc",$squad,$utf8)
$route=[IO.File]::ReadAllText("$Folder\route_host.inc")
$route=Edit-LiveAnchor $route 'if(mode)return mode;' 'if(mode){bp_live_exit[i]=H->frame;return mode;}'
[IO.File]::WriteAllText("$Folder\route_host.inc",$route,$utf8)
$chase=[IO.File]::ReadAllText("$Folder\pursuit.inc")
$anchor='b->used++;*x=b->goal[0];'
$chase=Edit-LiveAnchor $chase $anchor ('bp_live_chase[i]=H->frame;'+$anchor)
[IO.File]::WriteAllText("$Folder\pursuit.inc",$chase,$utf8)
$anchor='if (!caster) return 0;'
$code=Edit-LiveAnchor $code $anchor ($anchor+"`n    bp_live_ray_ready=1;")
$anchor='PERF(15, "drive_bots", drive_bots());'
$code=Edit-LiveAnchor $code $anchor ($anchor+"`n    bp_live_sample();")
[IO.File]::WriteAllText("$Folder\core.c",$code+"`n"+'#include "live_sample.inc"'+"`n",$utf8)
Copy-Item -LiteralPath "$PSScriptRoot\live_sample.inc" -Destination "$Folder\live_sample.inc"
# UTF-16 numeric constants keep non-ASCII paths intact without C-escaping.
$units=($Folder.ToCharArray()|ForEach-Object {[int]$_}) -join ','
[IO.File]::WriteAllText("$Folder\live_path.h","static const wchar_t bp_live_directory[]={$units,0};",$utf8)
$extra = @()
if($NoZoom){$extra += '-DBP_NO_ZOOM=1'}
& $Zig cc @extra -DBP_NAV_RECORD=1 -DBF_ARENA=1 -DBF_SPATIAL=1 -DBF_SPATIAL_LIVE=1 -std=gnu11 -O2 -shared "$Folder\core.c" "$Folder\chat.c" "$Folder\nav.c" -lws2_32 -o "$Folder\BotModCore.dll"
if($LASTEXITCODE){throw 'Could not link trial module'}
if($Arm){New-Item -ItemType File -Path "$Folder\live.arm" | Out-Null}
Get-FileHash -LiteralPath "$Folder\frozen.npz","$Folder\BotModCore.dll" | Format-List Path,Hash
