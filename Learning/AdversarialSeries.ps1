# One adversarial imitation update requires games on both sides.
[CmdletBinding()]param(
 [Parameter(Mandatory)][string]$Folder,
 [Parameter(Mandatory)][string]$Spatial,
 [string]$Game=$env:BF4_GAME,
 [string]$Lab="$env:LOCALAPPDATA\BF4Offline\tests\engagement-v1",
 [string]$Map='XP3_MarketPl',
 [ValidateRange(120,1800)][int]$Seconds=165,
 [ValidateRange(1,30)][int]$Rounds=1
)
$ErrorActionPreference='Stop'
if([string]::IsNullOrWhiteSpace($Game)){throw 'Pass -Game or set BF4_GAME to the BF4 directory.'}
if(Test-Path -LiteralPath $Folder){throw 'Use a fresh results directory'}
$Folder=(New-Item -Path $Folder -ItemType Directory).FullName
$py=Join-Path $Lab 'training-cu128\Scripts\python.exe'
$log=Join-Path $Game 'OfflineAI\Server\BotMod_25205.log'
$solver=Join-Path $PSScriptRoot 'adversarial.py'
$Spatial=(Resolve-Path -LiteralPath $Spatial).ProviderPath
for($r=1;$r -le $Rounds;$r++){
    foreach($side in @(2,1)){
        if((Test-Path "$Folder\stop") -or (Get-Process bf4_Server_Final,bf4_no_drm,BF4OfflinePad,bf4,bf4_x86 -ErrorAction SilentlyContinue)){
            Write-Output 'Stopped for local game';return
        }
        $trial=Join-Path $Folder "round-$r-$side"
        & "$PSScriptRoot\ArenaSeries.ps1" -Folder $trial -Game $Game -Lab $Lab -Maps $Map -Seconds $Seconds -Spatial $Spatial -OriginalSide $side
        if(!(Test-Path "$trial\report.json")){Write-Output 'Incomplete game, no update';return}
        Get-Content "$trial\matches\summary.csv" -Tail 1
        Push-Location $PSScriptRoot
        try {
            & $py -c "from adversarial import *;import sys;parse(Path(sys.argv[1]),Path(sys.argv[2]))" $trial $log
            if($LASTEXITCODE){throw 'Duel validation failed'}
        }finally{Pop-Location}
    }
    $out=Join-Path $Folder "step-$r"
    & $py $solver $log $out "$Folder\round-$r-2" "$Folder\round-$r-1"
    if($LASTEXITCODE){throw 'Adversarial update failed'}
    $Spatial="$out\generator.npz"
    if(!(Test-Path -LiteralPath $Spatial)){
        Write-Output 'Both matches recorded for evaluation. Insufficient samples for an update.'
        return
    }
}
