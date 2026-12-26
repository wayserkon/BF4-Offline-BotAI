# Compile the WinForms tests with a synthetic server configuration.
[CmdletBinding()]param()
$ErrorActionPreference='Stop'
$repo=Split-Path $PSScriptRoot -Parent
$test=Join-Path ([IO.Path]::GetTempPath()) ("BF4-launcher-test-"+[guid]::NewGuid())
$admin=New-Item -ItemType Directory -Path "$test\Server\Instance\Admin" -Force
@'
vars.serverType RANKED
vars.unlockMode stats
vars.playerRespawnTime 100
vars.playerManDownTime 100
vars.vehicleSpawnDelay 100
vars.killCam true
'@ | Set-Content -LiteralPath "$($admin.FullName)\Startup.txt" -Encoding Ascii
$csc="$env:WINDIR\Microsoft.NET\Framework64\v4.0.30319\csc.exe"
$files=(Get-ChildItem -LiteralPath "$repo\OfflineLauncher" -File -Filter '*.cs').FullName
& $csc /nologo /target:exe /optimize+ /codepage:65001 /platform:x64 /main:FeatureTests /out:"$test\FeatureTests.exe" $files
if($LASTEXITCODE){throw 'Cannot compile launcher tests'}
Write-Host "Test files $test"
& "$test\FeatureTests.exe" "$test\OfflinePlay" "$test\controls.png"
if($LASTEXITCODE){throw 'Launcher test failed'}
