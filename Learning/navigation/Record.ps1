# Single unattended local trial. Keep the original game module for rollback.
[CmdletBinding()]param(
    [string]$Game=$env:BF4_GAME,
    [string]$Lab="$env:LOCALAPPDATA\BF4Offline\tests\engagement-v1",
    [string]$Policy,
    [ValidatePattern('^[a-zA-Z0-9_]+$')][string]$Map='MP_Prison',
    [ValidateRange(2,64)][int]$Bots=60,
    [ValidateRange(15,3600)][int]$Seconds=120,
    [Parameter(Mandatory)][string]$Folder,
    [ValidateSet('gpu','policy','balanced')][string]$Mode='gpu',
    [switch]$NoZoom
)
$ErrorActionPreference='Stop'
if(!$Policy){$Policy=Join-Path $PSScriptRoot '..\spatial-152.npz'}
if(!$Game -or $Bots%2){throw 'Pass the BF4 directory and an even bot count'}
$module=Join-Path $Game 'OfflineAI\Server\BotModCore.dll'
$nav=Join-Path (Split-Path $module) "BotMod_nav5_$($Map)_ConquestLarge0.bin"
if(!(Test-Path -LiteralPath $nav)){throw "Missing cached grid: $nav"}
function Assert-FreeOfflineServer {
    if(Get-Process -Name bf4*,BF4TacticsEval -ErrorAction SilentlyContinue){
        throw 'Close the local match before recording'
    }
}
Assert-FreeOfflineServer
$initial=(Get-FileHash -LiteralPath $module).Hash
$Folder=$ExecutionContext.SessionState.Path.GetUnresolvedProviderPathFromPSPath($Folder)
& "$PSScriptRoot\BuildLive.ps1" -Folder $Folder -Lab $Lab -Policy $Policy -Arm -NoZoom:$NoZoom
$prev=Join-Path $Folder 'previous.dll'
$candidate=Join-Path $Folder 'BotModCore.dll'
$trialHash=(Get-FileHash -LiteralPath $candidate).Hash
$lock=[Threading.Mutex]::new($false,'Local\BF4NavigationRecorder')
$held=$false
try{
    $held=$lock.WaitOne(0)
    if(!$held){throw 'Another recording is in progress'}
    Assert-FreeOfflineServer
    if((Get-FileHash -LiteralPath $module).Hash -ne $initial){throw 'Server module changed during build'}
    Copy-Item -LiteralPath $module -Destination $prev
    if((Get-FileHash -LiteralPath $prev).Hash -ne $initial){throw 'Backup failed'}
    try{
        Copy-Item -LiteralPath $candidate -Destination $module -Force
        if((Get-FileHash -LiteralPath $module).Hash -ne $trialHash){throw 'Temporary installation failed'}
        & "$PSScriptRoot\..\Evaluate.ps1" -Game $Game -Map $Map -Bots $Bots -Seconds $Seconds -Modes $Mode |
            Tee-Object -FilePath "$Folder\eval.txt"
    }finally{
        Copy-Item -LiteralPath $prev -Destination $module -Force
        if((Get-FileHash -LiteralPath $module).Hash -ne $initial){throw "Restore failed. Backup: $prev"}
        Write-Host "Original server module restored: $initial"
    }
}finally{
    if($held){$lock.ReleaseMutex()}
    $lock.Dispose()
}
$level=Get-Content -LiteralPath "$Folder\trace.map" -Raw
if($level.Trim() -ne "$($Map)_ConquestLarge0" -or !(Test-Path -LiteralPath "$Folder\trace.csv")){
    throw 'Recording missing or wrong map'
}
Write-Host "Recorded $Folder\trace.csv"
