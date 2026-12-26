# Read-only preflight for the local large conquest launcher.
[CmdletBinding()]param(
    [string]$Game=$env:BF4_GAME,
    [switch]$BeforeInstall
)
$ErrorActionPreference='Stop'
if(!$Game -or !(Test-Path -LiteralPath $Game -PathType Container)){
    throw 'Use -Game or set BF4_GAME to an existing game directory.'
}
$Game=(Resolve-Path -LiteralPath $Game).Path
$required=@(
    'bf4.exe','BF4Launcher.exe','bf4_no_drm.exe','dinput8.dll',
    'Server\BF4BlazeServer.exe','Server\bf4_Server_Final.exe','Server\dinput8.dll',
    'Server\navigation.bf4pack','Server\Instance\Admin\MapList.txt','Server\Instance\Admin\Startup.txt',
    'OfflineAI\Server\bf4_Server_Final.exe','OfflineAI\Server\xinput9_1_0.dll',
    'OfflineAI\Server\xinput9_1_0_orig.dll','OfflineAI\Server\dinput8_bf4hook.ini',
    'OfflineAI\Server\dinput8.dll','OfflineAI\Server\navigation.bf4pack'
)
$version=Join-Path $Game 'version.json'
if((Test-Path -LiteralPath $version -PathType Leaf) -and
   [IO.File]::ReadAllText($version) -cmatch '^\s*\{[^{}]*"build"\s*:\s*(?:"179857"|179857)\s*[,}]'){
    $required+='Server\BF4BlazeServer4901.exe'
}
if(!$BeforeInstall){$required+=@('BF4OfflinePad.exe','BF4Quiet.exe','OfflineAI\Server\BotModCore.dll')}
$issues=@()
foreach($file in $required){
    $path=Join-Path $Game $file
    if(!(Test-Path -LiteralPath $path -PathType Leaf)){$issues+="Missing file $file"}
    elseif((Get-Item -LiteralPath $path).Length -eq 0){$issues+="Empty file $file"}
}
foreach($dir in @('OfflineAI\BotMod','OfflineAI\Server\Data','Server\Data')){
    if(!(Test-Path -LiteralPath (Join-Path $Game $dir) -PathType Container)){$issues+="Missing directory $dir"}
}
$exe=Join-Path $Game 'OfflineAI\Server\bf4_Server_Final.exe'
$expected='160EC988AAD0632946936A21A9AED1C73F5B906161F2D96B2A085EE65CE183BA'
if((Test-Path -LiteralPath $exe -PathType Leaf) -and (Get-FileHash -LiteralPath $exe -Algorithm SHA256).Hash -ne $expected){
    $issues+="Unsupported tactical server. Expected SHA256 $expected"
}
if($issues.Count){
    $issues | ForEach-Object {Write-Host $_}
    throw "Runtime checks failed ($($issues.Count) issues)."
}
Write-Host 'Required paths and tactical server SHA256 verified. No processes launched.'
