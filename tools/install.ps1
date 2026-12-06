<#
.SYNOPSIS
    Installs SC3K-LiveHUD for SimCity 3000 Unlimited on Windows 10/11.
#>
param(
    [string]$GameDir = "",
    [string]$DllPath = "",
    [switch]$Uninstall
)

$ErrorActionPreference = "Stop"
$RootDir = Split-Path -Parent $PSScriptRoot

function Find-SC3KDir {
    if ($GameDir -and (Test-Path (Join-Path $GameDir "Apps\SC3U.exe"))) {
        return $GameDir
    }
    $candidates = @(
        "C:\Program Files (x86)\Steam\steamapps\common\SimCity 3000 Unlimited",
        "C:\Program Files\Steam\steamapps\common\SimCity 3000 Unlimited",
        "C:\GOG Games\SimCity 3000 Unlimited",
        "C:\Program Files (x86)\GOG Galaxy\Games\SimCity 3000 Unlimited",
        "C:\Program Files\EA Games\SimCity 3000 Unlimited",
        "C:\Program Files (x86)\Maxis\SimCity 3000 Unlimited"
    )
    foreach ($c in $candidates) {
        if (Test-Path (Join-Path $c "Apps\SC3U.exe")) {
            return $c
        }
    }
    return ""
}

$ResolvedDir = Find-SC3KDir
if (-not $ResolvedDir) {
    throw "Could not auto-detect SimCity 3000 Unlimited (Apps\SC3U.exe not found). Pass -GameDir `"C:\path\to\SimCity 3000 Unlimited`"."
}

Write-Host "==> Game directory: $ResolvedDir"

$TargetDll = Join-Path $ResolvedDir "Apps\SC3K-LiveHUD.dll"
if ($Uninstall) {
    if (Test-Path $TargetDll) {
        Remove-Item -Force $TargetDll
        Write-Host "Removed $TargetDll"
    } else {
        Write-Host "SC3K-LiveHUD.dll is not installed."
    }
    exit 0
}

if (-not $DllPath) {
    $dllCandidates = @(
        (Join-Path $RootDir "SC3K-LiveHUD.dll"),
        (Join-Path $RootDir "build\Release\SC3K-LiveHUD.dll"),
        (Join-Path $RootDir "dist\SC3K-LiveHUD.dll")
    )
    foreach ($cand in $dllCandidates) {
        if (Test-Path $cand) {
            $DllPath = $cand
            break
        }
    }
}

if (-not $DllPath -or -not (Test-Path $DllPath)) {
    throw "SC3K-LiveHUD.dll not found. Download a release zip or build with MSVC Win32 first, or pass -DllPath."
}

Copy-Item -Force $DllPath $TargetDll
Write-Host "==> Installed $TargetDll"

$TargetIni = Join-Path $ResolvedDir "Apps\SC3K-LiveHUD.ini"
$ExampleIni = Join-Path $RootDir "config\SC3K-LiveHUD.ini.example"
if (-not (Test-Path $TargetIni) -and (Test-Path $ExampleIni)) {
    Copy-Item $ExampleIni $TargetIni
    Write-Host "==> Created $TargetIni"
}

Write-Host ""
Write-Host "Installation complete!"
Write-Host "  - Plugin DLL:  $TargetDll"
Write-Host "  - Config file: $TargetIni"
Write-Host ""
Write-Host "Launch SimCity 3000 Unlimited and press Alt+H (cycle layouts) or Alt+J (full City Report)!"
