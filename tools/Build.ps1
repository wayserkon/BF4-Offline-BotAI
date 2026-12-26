# Build the daily client helpers and tactical module without touching the game.
[CmdletBinding()]param(
    [Parameter(Mandatory)][string]$SourceDir,
    [string]$Python='python',
    [string]$Zig='zig',
    [string]$Policy,
    [string]$OutDir
)
$ErrorActionPreference='Stop'
$repo=Split-Path $PSScriptRoot -Parent
if(!$OutDir){$OutDir=Join-Path $repo 'dist'}
if(!$Policy){$Policy=Join-Path $repo 'Learning\spatial-152.npz'}
if(Test-Path -LiteralPath $OutDir){throw 'Choose a new -OutDir. Existing files are never overwritten.'}
$SourceDir=(Resolve-Path -LiteralPath $SourceDir).Path
$Policy=(Resolve-Path -LiteralPath $Policy).Path
$Python=(Get-Command $Python -CommandType Application).Source
$Zig=(Get-Command $Zig -CommandType Application).Source
$csc="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
if(!(Test-Path -LiteralPath $csc)){throw 'Missing .NET Framework 4 x64 C# compiler.'}
$work=Join-Path ([IO.Path]::GetTempPath()) ("BF4-build-"+[guid]::NewGuid())
$null=New-Item -ItemType Directory -Path $work
Write-Host "Build workspace $work"
$cache=Join-Path $env:LOCALAPPDATA 'BF4Offline\build-cache'
$globalCache=$env:ZIG_GLOBAL_CACHE_DIR
$localCache=$env:ZIG_LOCAL_CACHE_DIR
try {
    & "$repo\Learning\BuildSpatial.ps1" -Folder "$work\module" -Policy $Policy -Lab $cache -SourceDir $SourceDir -Python $Python -Zig $Zig
    $files=(Get-ChildItem -LiteralPath "$repo\OfflineLauncher" -File -Filter '*.cs' | Where-Object Name -ne 'FeatureTests.cs').FullName
    & $csc /nologo /optimize+ /platform:x64 /target:winexe /codepage:65001 /main:Launcher /out:"$work\BF4OfflinePad.exe" $files
    if($LASTEXITCODE){throw 'Launcher compilation failed'}
    & $Zig cc -std=gnu11 -O2 "$repo\OfflineLauncher\QuietDetail.c" -lwinmm -lole32 -luuid -o "$work\BF4Quiet.exe"
    if($LASTEXITCODE){throw 'Audio helper compilation failed'}
    $out=New-Item -ItemType Directory -Path $OutDir
    $server=New-Item -ItemType Directory -Path (Join-Path $out.FullName 'OfflineAI\Server') -Force
    Copy-Item -LiteralPath "$work\BF4OfflinePad.exe","$work\BF4Quiet.exe" -Destination $out.FullName
    Copy-Item -LiteralPath "$work\module\BotModCore.dll" -Destination $server.FullName
    Get-ChildItem -LiteralPath $out.FullName -File -Recurse | Get-FileHash | Format-List Path,Hash
} finally {
    $env:ZIG_GLOBAL_CACHE_DIR=$globalCache
    $env:ZIG_LOCAL_CACHE_DIR=$localCache
}
