<#
.SYNOPSIS
    Builds and runs tools\stinger_render.cpp (contact sheets, shader checks, GPU timings) without OBS.
.EXAMPLE
    .\scripts\build-tool.ps1 check
.EXAMPLE
    .\scripts\build-tool.ps1 sheet out.png shatter_strike - "LIVE NOW"
#>
$ErrorActionPreference = "Stop"
$RepoRoot = Split-Path -Parent $PSScriptRoot
$BuildDir = Join-Path $RepoRoot ".build\msvc"
$vswhere = "${env:ProgramFiles(x86)}\Microsoft Visual Studio\Installer\vswhere.exe"
$vsPath = & $vswhere -latest -products * -requires Microsoft.VisualStudio.Component.VC.Tools.x86.x64 -property installationPath
$vsDevCmd = Join-Path $vsPath "Common7\Tools\VsDevCmd.bat"
$cmakeExe = Join-Path $vsPath "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
if (-not (Test-Path $cmakeExe)) { $cmakeExe = "cmake" }
$log = cmd /c "`"$vsDevCmd`" -arch=amd64 -host_arch=amd64 >nul && `"$cmakeExe`" --build `"$BuildDir`" --target stinger_render --parallel 2>&1"
if ($LASTEXITCODE -ne 0) { $log | Select-String "error" | Write-Host; throw "stinger_render build failed (run scripts\build.ps1 once first)" }

$ObsRoot = if ($env:OBS_ROOT) { $env:OBS_ROOT } else { "C:\Program Files\obs-studio" }
$env:PATH = "$ObsRoot\bin\64bit;$env:PATH"
$env:QT_PLUGIN_PATH = "$ObsRoot\bin\64bit"
& (Join-Path $BuildDir "stinger_render.exe") @args
exit $LASTEXITCODE
