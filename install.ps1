<#
.SYNOPSIS
    Installs obs-stinger-studio into C:\ProgramData\obs-studio\plugins\obs-stinger-studio.
#>
[CmdletBinding()]
param(
    [switch]$SkipBuild
)

$ErrorActionPreference = "Stop"
$Root = $PSScriptRoot
$Dll = Join-Path $Root ".build\msvc\obs-stinger-studio.dll"
$TargetDir = "C:\ProgramData\obs-studio\plugins\obs-stinger-studio"

if (Get-Process obs64 -ErrorAction SilentlyContinue) {
    Write-Error "OBS Studio (obs64.exe) is currently running. Please close OBS Studio first and re-run install.ps1."
    exit 1
}

if (-not $SkipBuild -or -not (Test-Path $Dll)) {
    & (Join-Path $Root "scripts\build.ps1")
    if ($LASTEXITCODE -ne 0) { throw "Build failed" }
}

if (Test-Path $TargetDir) {
    Remove-Item -Recurse -Force $TargetDir
}
New-Item -ItemType Directory -Force -Path (Join-Path $TargetDir "bin\64bit") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $TargetDir "data\locale") | Out-Null
New-Item -ItemType Directory -Force -Path (Join-Path $TargetDir "data\effects") | Out-Null

Copy-Item -Path $Dll -Destination (Join-Path $TargetDir "bin\64bit\obs-stinger-studio.dll") -Force
Copy-Item -Path (Join-Path $Root "data\locale\en-US.ini") -Destination (Join-Path $TargetDir "data\locale\en-US.ini") -Force
Copy-Item -Path (Join-Path $Root "data\effects\stinger_studio.effect") -Destination (Join-Path $TargetDir "data\effects\stinger_studio.effect") -Force

Write-Host "[install] Installed OBS Stinger Studio to $TargetDir"
Get-ChildItem -Path $TargetDir -Recurse -File | ForEach-Object {
    Write-Host ("    {0} ({1:N0} bytes)" -f $_.FullName, $_.Length)
}
