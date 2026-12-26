[CmdletBinding()]
param([string]$Folder,[string]$Base,[string]$Server,[string]$Mode,
      [string]$Map,[long]$Offset,[int]$Seconds)
$ErrorActionPreference='Stop'
$root=Split-Path $PSScriptRoot -Parent
$log=Join-Path $server 'BotMod_25205.log'
$report=python "$root\BotPolicy\tempo_report.py" $log --last 1 --offset $offset |ConvertFrom-Csv
if($LASTEXITCODE -or !$report -or [int]$report.duration_s -lt $Seconds-10){throw 'Incomplete log'}
$runtime=Join-Path $server 'BotTrials\Logs\RuntimeLog_MSI_server.log'
$frames=foreach($line in (Get-Content -LiteralPath $runtime)){
    if($line -match 'Time: ([\d.]+) Frames: (\d+) Slept: ([\d.]+) Lost: ([\d.]+) Bad frames: (\d+) Worst frame: ([\d.]+)' -and [double]$Matches[1] -ge 40){
        [pscustomobject]@{elapsed=$Matches[1];frames=[int]$Matches[2];slept=[double]$Matches[3];lost=[double]$Matches[4];bad=[int]$Matches[5];worst=[double]$Matches[6]}
    }
}
$frames|Export-Csv -LiteralPath "$base-frames.csv" -NoTypeInformation
$result=Import-Csv -LiteralPath "$base.csv"|Select-Object -Last 1
if(!$result -or [int]$result.sec -lt $Seconds){throw 'Incomplete match'}
$fields=[ordered]@{map=$map;mode=$Mode;bots=([int]$result.n1+[int]$result.n2);offset=$offset;end=(Get-Item $log).Length;sec=$result.sec;k1=$result.k1;k2=$result.k2}
foreach($p in $report.PSObject.Properties){$fields[$p.Name]=$p.Value}
$fields.bad=($frames|Measure-Object bad -Sum).Sum
$fields.worst_ms=[math]::Round(1000*($frames|Measure-Object worst -Maximum).Maximum,2)
if($Mode -eq 'profile'){
    python "$PSScriptRoot\profile_ticks.py" $log $offset $fields.end "$base-ticks.csv"
    if($LASTEXITCODE){throw 'Could not read performance counters'}
}
[pscustomobject]$fields|Export-Csv -LiteralPath "$Folder\summary.csv" -NoTypeInformation -Append
python "$PSScriptRoot\field.py" $log $Folder --cache | Out-Null
if($LASTEXITCODE){throw 'Could not summarize contacts'}
Write-Host "$(Get-Date -Format HH:mm:ss) first $($report.first_shot_s) engaged $($report.bots_in_contact) 3+ $($report.bots_3plus_10s) trapped $($report.trapped) released $($report.released) bad $($fields.bad)"
