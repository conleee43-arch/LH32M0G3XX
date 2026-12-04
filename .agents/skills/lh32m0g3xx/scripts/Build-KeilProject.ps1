<#
.SYNOPSIS
    Headless Keil MDK (UV4.exe) builder for LH32M0G3x projects.
.DESCRIPTION
    Locates UV4.exe, runs headless build/rebuild writing logs to $env:TEMP by default
    (to avoid polluting the repo before CleanTarget.bat), parses warnings/errors and
    Program Size, and returns Keil's pass/fail status.
#>
[CmdletBinding()]
param(
    [Parameter(Mandatory = $true, Position = 0)]
    [string]$ProjectPath,

    [switch]$Rebuild,

    [string]$Target,

    [string]$Uv4Path,

    [string]$LogPath
)

$ErrorActionPreference = 'Stop'

if (-not (Test-Path $ProjectPath -PathType Leaf)) {
    Write-Error "Keil project file not found: $ProjectPath"
    exit 3
}

$resolvedProj = (Resolve-Path $ProjectPath).Path
$projName = [System.IO.Path]::GetFileNameWithoutExtension($resolvedProj)

function Resolve-Uv4Executable {
    param([string]$ExplicitPath)

    if (-not [string]::IsNullOrWhiteSpace($ExplicitPath)) {
        if (Test-Path $ExplicitPath -PathType Leaf) {
            return (Resolve-Path $ExplicitPath).Path
        }
        throw "Specified UV4.exe not found: $ExplicitPath"
    }

    $cmd = Get-Command 'UV4.exe' -ErrorAction SilentlyContinue
    if ($cmd) {
        return $cmd.Source
    }

    $candidates = @(
        'C:\Keil_v5\UV4\UV4.exe',
        'D:\Keil_v5\UV4\UV4.exe',
        'C:\Keil\UV4\UV4.exe',
        'D:\Keil\UV4\UV4.exe',
        "${env:ProgramFiles(x86)}\Keil_v5\UV4\UV4.exe",
        "${env:ProgramFiles}\Keil_v5\UV4\UV4.exe"
    )

    foreach ($cand in $candidates) {
        if (-not [string]::IsNullOrWhiteSpace($cand) -and (Test-Path $cand -PathType Leaf)) {
            return $cand
        }
    }

    return $null
}

$uv4Exe = Resolve-Uv4Executable -ExplicitPath $Uv4Path
if (-not $uv4Exe) {
    Write-Warning 'UV4.exe not found on this machine. Report project as UNCOMPILED and pass -Uv4Path on PC with Keil MDK.'
    exit 127
}

if ([string]::IsNullOrWhiteSpace($LogPath)) {
    $LogPath = Join-Path $env:TEMP ("lh32_keil_build_{0}.log" -f $projName)
}
else {
    $logDir = Split-Path $LogPath -Parent
    if ($logDir -and -not (Test-Path $logDir)) {
        New-Item -ItemType Directory -Path $logDir -Force | Out-Null
    }
}

if (Test-Path $LogPath) {
    Remove-Item $LogPath -Force -ErrorAction SilentlyContinue
}

$buildFlag = if ($Rebuild) { '-r' } else { '-b' }
$argList = New-Object System.Collections.Generic.List[string]
$argList.Add($buildFlag)
$argList.Add($resolvedProj)
if (-not [string]::IsNullOrWhiteSpace($Target)) {
    $argList.Add('-t')
    $argList.Add($Target)
}
$argList.Add('-j0')
$argList.Add('-o')
$argList.Add($LogPath)

Write-Host "Running Keil build: `"$uv4Exe`" $($argList -join ' ')"
$proc = Start-Process -FilePath $uv4Exe -ArgumentList $argList -Wait -PassThru -NoNewWindow
$exitCode = $proc.ExitCode

Write-Host "UV4 exit code: $exitCode"
Write-Host "Build log: $LogPath"

if (Test-Path $LogPath -PathType Leaf) {
    $lines = Get-Content -Path $LogPath -Encoding Default
    $diagLines = $lines | Where-Object {
        $_ -match '^\s*\.\.?\\|error:|warning:|Error\(s\)|Warning\(s\)|Program Size:|Target not created|FromELF'
    }
    if ($diagLines) {
        Write-Host '=== Build Diagnostics ==='
        $diagLines | ForEach-Object { Write-Host $_ }
    }
    else {
        Write-Host '=== Build Log Tail ==='
        $lines | Select-Object -Last 20 | ForEach-Object { Write-Host $_ }
    }

    $logJoined = $lines -join "`n"
    if ($logJoined -match 'L9511E|CreateProcess failed.*ArmCC') {
        Write-Warning 'Detected Keil/ARMCLANG installation or licensing error (L9511E / ArmCC). Verify local ARMCLANG toolchain (sw/include/lib), MDK license, or <pCCUsed> version; treat this project as UNCOMPILED until built on a valid Keil PC.'
    }
}
else {
    Write-Warning "Keil log file was not created at $LogPath"
}

switch ($exitCode) {
    0 {
        Write-Host '[PASS] Build succeeded with 0 errors and 0 warnings.'
        exit 0
    }
    1 {
        Write-Host '[PASS WITH WARNINGS] Build succeeded with warnings.'
        exit 0
    }
    default {
        Write-Host "[FAIL] Keil build failed (UV4 exit code: $exitCode)."
        exit $exitCode
    }
}
