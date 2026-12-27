# Local, sequential trials only. Keep all personal settings and the live rotation intact.
[CmdletBinding()]
param(
    [string]$Game = $env:BF4_GAME,
    [Parameter(Mandatory)][string]$Folder,
    [Parameter(Mandatory)][string[]]$Maps,
    [ValidateRange(30,3600)][int]$Seconds=300,
    [ValidateSet('rules','policy','balanced','gpu','profile')][string]$Mode='policy',
    [ValidateRange(2,64)][int]$Bots=64,
    [string]$Candidate,
    [string]$Reports,
    [switch]$Sample,
    [switch]$Scores,
    [switch]$RoundReport,
    [ValidateSet('On','Off')][string]$NativeRescue,
    [ValidateRange(1,16)][int]$MedicLimit=16,
    [DateTimeOffset]$Until=[DateTimeOffset]::MaxValue
)
$ErrorActionPreference='Stop'
if([string]::IsNullOrWhiteSpace($Game)){throw 'Pass -Game or set BF4_GAME to the BF4 directory.'}
if (($Bots%2 -and $Mode -ne 'profile') -or (Test-Path -LiteralPath $Folder)) { throw 'Use even teams outside profile mode and a fresh results folder.' }
$Game=(Resolve-Path -LiteralPath $Game).Path
$root=Split-Path $PSScriptRoot -Parent
$driver=Join-Path $Game 'BF4TacticsEval.exe'
$server=Join-Path $Game 'OfflineAI\Server'
$log=Join-Path $server 'BotMod_25205.log'
$modulePath=Join-Path $server 'BotModCore.dll'
$hash=(Get-FileHash -LiteralPath $modulePath).Hash
$playerConfig=Join-Path $Game 'OfflineAI\BotMod\botcount_25205.txt'
$previous=(Get-FileHash -LiteralPath $playerConfig).Hash
function Test-PlayerBusy {
    return [bool](Get-Process bf4_Server_Final,bf4_no_drm,BF4OfflinePad,BF4BlazeServer*,bf4,bf4_x86,BF4TacticsEval -ErrorAction SilentlyContinue)
}
if ((Test-PlayerBusy) -or (Test-Path -LiteralPath $driver)) { throw 'Busy' }
$Folder=(New-Item -ItemType Directory -Path $Folder).FullName
$files=(Get-ChildItem -LiteralPath "$root\OfflineLauncher" -File -Filter '*.cs'|Where-Object Name -ne 'FeatureTests.cs').FullName
if($Candidate){
    $weights=Join-Path $Folder 'MovementWeights.cs'
    python "$PSScriptRoot\export_candidate.py" $Candidate $weights
    if($LASTEXITCODE){throw 'Candidate did not pass screening'}
    $files=@($files|Where-Object {$_ -notlike '*\MovementWeights.cs'})+@($weights)
    (Get-FileHash -LiteralPath $Candidate).Hash|Set-Content -LiteralPath "$Folder\candidate.sha256"
}
if($Reports){
    $weights=Join-Path $Folder 'ModelWeights.cs'
    python "$PSScriptRoot\export_candidate.py" $Reports $weights --reports
    if($LASTEXITCODE){throw 'Report policy did not pass screening'}
    $files=@($files|Where-Object {$_ -notlike '*\ModelWeights.cs'})+@($weights)
    (Get-FileHash -LiteralPath $Reports).Hash|Set-Content -LiteralPath "$Folder\reports.sha256"
}
$hash|Set-Content -LiteralPath "$Folder\module.sha256"
$compiler="$env:windir\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$defines=if($Sample){'/define:BP_TRIAL_INPUTS'}else{'/define:BP_TRIAL'}
if($env:BF4_TRIAL_KILL_EVENTS -ceq '1'){ $defines+=',BP_TRIAL_KILLS' }
& $compiler /nologo /codepage:65001 /platform:x64 /optimize+ /target:exe /main:MatchEval $defines "/out:$driver" "$PSScriptRoot\MatchEval.cs" $files
if($LASTEXITCODE){throw 'Compilation failed'}
$stopBefore=$env:BF4_TRIAL_STOP
$captureBefore=$env:BF4_TRIAL_INPUTS
$scoreBefore=$env:BF4_TRIAL_SCORES
$env:BF4_TRIAL_STOP=Join-Path $Folder 'stop'
try{
    $index=0
    foreach($map in $Maps){
        if((Test-PlayerBusy) -or (Test-Path -LiteralPath $env:BF4_TRIAL_STOP) -or
           [DateTimeOffset]::Now.AddSeconds($Seconds+60) -gt $Until){break}
        if((Get-FileHash $modulePath).Hash -ne $hash -or (Get-FileHash $playerConfig).Hash -ne $previous){throw 'Settings changed'}
        if($map -notmatch '^[A-Za-z0-9_]+$'){throw 'Invalid map'}
        $index++
        $base=Join-Path $Folder "$index-$map"
        if($Sample){$env:BF4_TRIAL_INPUTS="$base.inputs"}
        if($Scores){$env:BF4_TRIAL_SCORES="$base.scores"}
        $start=Get-Date
        $offset=if(Test-Path $log){(Get-Item $log).Length}else{0}
        Write-Host "$($start.ToString('HH:mm:ss')) $map $Mode $Bots"
        $trialArgs=@($Mode,$Bots,$Seconds,$map)
        if($RoundReport){$trialArgs+='round-report'}
        if($NativeRescue){
            if(!$RoundReport){$trialArgs+='no-report'}
            $trialArgs+=@($NativeRescue.ToLowerInvariant(),$MedicLimit)
        }
        $job=Start-Process -FilePath $driver -WorkingDirectory $Game -WindowStyle Hidden -Wait -PassThru -ArgumentList $trialArgs -RedirectStandardOutput "$base.csv" -RedirectStandardError "$base.txt"
        $status=$job.ExitCode
        if($status -eq 3){break}
        if($status -ne 0){throw "Trial failed ($status) $base"}
        if($NativeRescue){
            [ordered]@{NativeRescue=$NativeRescue;ControlBotLimit=$MedicLimit}|ConvertTo-Json|
                Set-Content -LiteralPath "$base.medic.json" -Encoding ASCII
            python "$root\BotPolicy\contact_report.py" $log | Tee-Object -FilePath "$base.rescues.txt"
            if($LASTEXITCODE){throw 'Could not summarize the server log'}
        }
        if((Get-FileHash $playerConfig).Hash -ne $previous){throw 'Check bot count'}
        & "$PSScriptRoot\Measure-Trial.ps1" $Folder $base $server $Mode $map $offset $Seconds
        if($RoundReport){
            $rounds=Get-ChildItem -LiteralPath "$server\BotTrials\TelemetryTransactionLog" -Filter 'TelemetryTransactionLog*.log' -File -ErrorAction SilentlyContinue |
                Where-Object {$_.LastWriteTime -ge $start} | Sort-Object LastWriteTime
            if(!$rounds){Write-Warning 'No engine round log was written. Revive count unknown.'}
            foreach($round in $rounds){
                python "$root\BotPolicy\contact_report.py" --telemetry $round.FullName | Tee-Object -FilePath "$base.events" -Append
                if($LASTEXITCODE){throw 'Could not read engine events'}
            }
        }
    }
}finally{
    $env:BF4_TRIAL_STOP=$stopBefore
    $env:BF4_TRIAL_INPUTS=$captureBefore
    $env:BF4_TRIAL_SCORES=$scoreBefore
    Remove-Item -LiteralPath $driver
}
