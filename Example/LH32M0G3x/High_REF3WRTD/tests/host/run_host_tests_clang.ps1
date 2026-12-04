param(
    [switch]$KeepObjects
)

$ErrorActionPreference = "Stop"

function Resolve-VsDevCmd {
    $candidates = @(
        'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat',
        'C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\Common7\Tools\VsDevCmd.bat'
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            return $candidate
        }
    }
    throw "VsDevCmd.bat not found. Install Visual Studio first."
}

function Resolve-ClangCl {
    $candidates = @(
        'C:\Program Files\LLVM\bin\clang-cl.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-cl.exe',
        'C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\bin\clang-cl.exe',
        'C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Tools\Llvm\x64\bin\clang-cl.exe',
        'C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\VC\Tools\Llvm\bin\clang-cl.exe'
    )
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) {
            return $candidate
        }
    }
    throw "clang-cl.exe not found. Install LLVM/Clang for Windows."
}

$projectRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$outDir = Join-Path $PSScriptRoot "out-clang"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$vsDevCmd = Resolve-VsDevCmd
$clangCl = Resolve-ClangCl
$exe = Join-Path $outDir "high_ref_rtd_measurement_test.exe"

$sources = @(
    (Join-Path $projectRoot "tests\host\high_ref_rtd_measurement_test.c"),
    (Join-Path $projectRoot "rtd\rtd_measurement.c"),
    (Join-Path $projectRoot "rtd\pt100.c")
)

$cmd = """$clangCl"" "
$cmd += "/I""$(Join-Path $projectRoot "tests\host")"" "
$cmd += "/I""$projectRoot"" "
$cmd += "/I""$(Join-Path $projectRoot "rtd")"" "
$cmd += "/DHOST_TEST "
$cmd += "/clang:-Wno-microsoft-include "
$cmd += "/Fe:""$exe"" "
foreach ($src in $sources) {
    $cmd += """$src"" "
}

Write-Host "[1/2] Build high_ref_rtd_measurement_test"
cmd /c "`"$vsDevCmd`" -arch=x64 >nul && $cmd"
if ($LASTEXITCODE -ne 0) {
    throw "high_ref_rtd_measurement_test build failed"
}

Write-Host "[2/2] Run high_ref_rtd_measurement_test"
& $exe
if ($LASTEXITCODE -ne 0) {
    throw "high_ref_rtd_measurement_test run failed"
}

if (-not $KeepObjects) {
    Remove-Item -Force -ErrorAction SilentlyContinue $exe
}
