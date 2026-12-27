[CmdletBinding()]
param(
    [string]$Game = $env:BF4_GAME,
    [string]$Map = 'XP3_Prpganda',
    [ValidateRange(2,64)][int]$Bots = 64,
    [ValidateRange(15,3600)][int]$Seconds = 155,
    [ValidateSet('stock','rules','policy','gpu','balanced')][string[]]$Modes = @('stock','policy')
)
$ErrorActionPreference = 'Stop'
if([string]::IsNullOrWhiteSpace($Game)){throw 'Pass -Game or set BF4_GAME to the BF4 directory.'}
if ($Bots % 2 -ne 0) { throw 'Use an even bot count.' }
$Game = (Resolve-Path -LiteralPath $Game).Path
$launcher = Join-Path (Split-Path $PSScriptRoot -Parent) 'OfflineLauncher'
$compiler = "$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$driver = Join-Path $Game 'BF4TacticsEval.exe'
if (Test-Path -LiteralPath $driver) { throw 'Trial driver already exists.' }
if (-not (Test-Path -LiteralPath (Join-Path $Game 'OfflineAI\Server\BotModCore.dll'))) { throw 'Install the tactical module first.' }
$files = (Get-ChildItem -LiteralPath $launcher -Filter '*.cs' -File | Where-Object Name -ne 'FeatureTests.cs').FullName
$folder = Join-Path $env:LOCALAPPDATA ('BF4Offline\tests\trials\' + (Get-Date -Format 'yyyyMMdd-HHmmss'))
New-Item -ItemType Directory -Path $folder | Out-Null
$defines=@()
if($env:BF4_TRIAL_KILL_EVENTS -ceq '1'){ $defines+='/define:BP_TRIAL_KILLS' }
& $compiler /nologo /codepage:65001 /platform:x64 /optimize+ /target:exe /main:MatchEval @defines "/out:$driver" "$PSScriptRoot\MatchEval.cs" $files
if ($LASTEXITCODE) { throw 'Trial build failed.' }
$previousStop = $env:BF4_TRIAL_STOP
try {
    # At full capacity the server reserves one player slot unless this
    # unattended trial provides the same stop signal as Series.ps1.
    if ($Bots -eq 64 -and !$previousStop) {
        $env:BF4_TRIAL_STOP = Join-Path $folder 'stop'
    }
    $sequence = 0
    foreach ($mode in $Modes) {
        $sequence++
        $dest = Join-Path $folder "$sequence-$mode.csv"
        & $driver $mode $Bots $Seconds $Map | Tee-Object -FilePath $dest
        if ($LASTEXITCODE) { throw "Trial failed or uneven teams ($LASTEXITCODE). See $dest." }
    }
    Write-Host "Trials saved in $folder"
} finally {
    $env:BF4_TRIAL_STOP = $previousStop
    Remove-Item -LiteralPath $driver
}
