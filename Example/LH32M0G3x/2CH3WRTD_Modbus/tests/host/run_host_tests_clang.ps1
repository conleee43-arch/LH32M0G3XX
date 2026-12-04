param(
    [switch]$KeepObjects
)

$ErrorActionPreference = "Stop"

function Resolve-VsDevCmd {
    # VS 2022
    $path = 'C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\Tools\VsDevCmd.bat'
    if (Test-Path $path) {
        return $path
    }
    # VS 2019
    $path = 'C:\Program Files (x86)\Microsoft Visual Studio\2019\BuildTools\Common7\Tools\VsDevCmd.bat'
    if (Test-Path $path) {
        return $path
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

$repoRoot = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
$outDir = Join-Path $PSScriptRoot "out-clang"
New-Item -ItemType Directory -Force -Path $outDir | Out-Null

$vsDevCmd = Resolve-VsDevCmd
$clangCl = Resolve-ClangCl

# Build command helper function
function Build-Cmd {
    param(
        [string]$Compiler,
        [string]$Output,
        [string[]]$Includes,
        [string[]]$Defines,
        [string[]]$Sources
    )

    $cmd = """$Compiler"" "
    foreach ($inc in $Includes) {
        $cmd += "/I""$inc"" "
    }
    foreach ($def in $Defines) {
        $cmd += "/D$def "
    }
    $cmd += "/clang:-Wno-microsoft-include "
    $cmd += "/Fe:""$Output"" "
    foreach ($src in $Sources) {
        $cmd += """$src"" "
    }

    return $cmd.TrimEnd()
}

# 路径
$modbusPath = Join-Path $repoRoot 'Modbus_port'
$rtdPath = Join-Path $repoRoot 'rtd'
$nvrPath = Join-Path $repoRoot 'nvr'

# 公共选项
$commonIncludes = @($repoRoot, $modbusPath, $rtdPath, $nvrPath)

# === 1. modbus_app_test ===
Write-Host "[1/14] Build modbus_app_test (clang-cl)"
$appExe = Join-Path $outDir "modbus_app_test_clang.exe"
$appSources = @(
    (Join-Path $repoRoot "tests\host\modbus_app_test.c"),
    (Join-Path $repoRoot "Modbus_port\modbus_app.c"),
    (Join-Path $repoRoot "Modbus_port\modbus_rtu.c"),
    (Join-Path $repoRoot "tests\host\modbus_port_stub.c"),
    (Join-Path $repoRoot "rtd\rtd_utils.c"),
    (Join-Path $repoRoot "rtd\rtd_calibrate.c"),
    (Join-Path $repoRoot "nvr\nvr_params.c")
)
$appCmd = Build-Cmd -Compiler $clangCl -Output $appExe -Includes $commonIncludes -Defines @("NVR_HOST_TEST") -Sources $appSources

cmd /c "`"$vsDevCmd`" -arch=x64 >nul && $appCmd"
if ($LASTEXITCODE -ne 0) { throw "modbus_app_test 编译失败" }

Write-Host "[2/14] Run modbus_app_test"
& $appExe
if ($LASTEXITCODE -ne 0) { throw "modbus_app_test 运行失败" }

# === 2. modbus_rtu_test ===
Write-Host "[3/14] Build modbus_rtu_test (clang-cl)"
$rtuExe = Join-Path $outDir "modbus_rtu_test_clang.exe"
$rtuSources = @(
    (Join-Path $repoRoot "tests\host\modbus_rtu_test.c"),
    (Join-Path $repoRoot "Modbus_port\modbus_rtu.c")
)
$rtuCmd = Build-Cmd -Compiler $clangCl -Output $rtuExe -Includes $commonIncludes -Sources $rtuSources

cmd /c "`"$vsDevCmd`" -arch=x64 >nul && $rtuCmd"
if ($LASTEXITCODE -ne 0) { throw "modbus_rtu_test 编译失败" }

Write-Host "[4/14] Run modbus_rtu_test"
& $rtuExe
if ($LASTEXITCODE -ne 0) { throw "modbus_rtu_test 运行失败" }

# === 3. nvr_params_test ===
Write-Host "[5/14] Build nvr_params_test (clang-cl)"
$nvrExe = Join-Path $outDir "nvr_params_test_clang.exe"
$nvrSources = @(
    (Join-Path $repoRoot "tests\host\nvr_params_test.c"),
    (Join-Path $repoRoot "nvr\nvr_params.c")
)
$nvrCmd = Build-Cmd -Compiler $clangCl -Output $nvrExe -Includes $commonIncludes -Defines @("NVR_HOST_TEST") -Sources $nvrSources

cmd /c "`"$vsDevCmd`" -arch=x64 >nul && $nvrCmd"
if ($LASTEXITCODE -ne 0) { throw "nvr_params_test 编译失败" }

Write-Host "[6/14] Run nvr_params_test"
& $nvrExe
if ($LASTEXITCODE -ne 0) { throw "nvr_params_test 运行失败" }

# === 4. rtd_calibrate_test ===
Write-Host "[7/14] Build rtd_calibrate_test (clang-cl)"
$calibExe = Join-Path $outDir "rtd_calibrate_test_clang.exe"
$calibSources = @(
    (Join-Path $repoRoot "tests\host\rtd_calibrate_test.c"),
    (Join-Path $repoRoot "rtd\rtd_calibrate.c"),
    (Join-Path $repoRoot "nvr\nvr_params.c")
)
$calibCmd = Build-Cmd -Compiler $clangCl -Output $calibExe -Includes $commonIncludes -Defines @("NVR_HOST_TEST") -Sources $calibSources

cmd /c "`"$vsDevCmd`" -arch=x64 >nul && $calibCmd"
if ($LASTEXITCODE -ne 0) { throw "rtd_calibrate_test 编译失败" }

Write-Host "[8/14] Run rtd_calibrate_test"
& $calibExe
if ($LASTEXITCODE -ne 0) { throw "rtd_calibrate_test 运行失败" }

# === 5. rtd_measurement_test ===
Write-Host "[9/14] Build rtd_measurement_test (clang-cl)"
$rtdMeasExe = Join-Path $outDir "rtd_measurement_test_clang.exe"
$rtdMeasSources = @(
    (Join-Path $repoRoot "tests\host\rtd_measurement_test.c"),
    (Join-Path $repoRoot "rtd\rtd_measurement.c"),
    (Join-Path $repoRoot "rtd\rtd_calibrate.c"),
    (Join-Path $repoRoot "rtd\pt100.c"),
    (Join-Path $repoRoot "nvr\nvr_params.c")
)
$rtdMeasIncludes = @(
    (Join-Path $repoRoot "tests\host"),
    $repoRoot,
    $rtdPath,
    $nvrPath
)
$rtdMeasCmd = Build-Cmd -Compiler $clangCl -Output $rtdMeasExe -Includes $rtdMeasIncludes -Defines @("NVR_HOST_TEST") -Sources $rtdMeasSources

cmd /c "`"$vsDevCmd`" -arch=x64 >nul && $rtdMeasCmd"
if ($LASTEXITCODE -ne 0) { throw "rtd_measurement_test 编译失败" }

Write-Host "[10/14] Run rtd_measurement_test"
& $rtdMeasExe
if ($LASTEXITCODE -ne 0) { throw "rtd_measurement_test 运行失败" }

# === 6. rtd_protocol_adapter_test ===
Write-Host "[11/14] Build rtd_protocol_adapter_test (clang-cl)"
$adapterExe = Join-Path $outDir "rtd_protocol_adapter_test_clang.exe"
$adapterSources = @(
    (Join-Path $repoRoot "tests\host\rtd_protocol_adapter_test.c"),
    (Join-Path $repoRoot "rtd\rtd_protocol_adapter.c"),
    (Join-Path $repoRoot "rtd\rtd_utils.c"),
    (Join-Path $repoRoot "Modbus_port\modbus_app.c"),
    (Join-Path $repoRoot "Modbus_port\modbus_rtu.c"),
    (Join-Path $repoRoot "tests\host\modbus_port_stub.c"),
    (Join-Path $repoRoot "rtd\rtd_calibrate.c"),
    (Join-Path $repoRoot "nvr\nvr_params.c")
)
$adapterIncludes = @(
    (Join-Path $repoRoot "tests\host"),
    $repoRoot,
    $modbusPath,
    $rtdPath,
    $nvrPath
)
$adapterCmd = Build-Cmd -Compiler $clangCl -Output $adapterExe -Includes $adapterIncludes -Defines @("NVR_HOST_TEST") -Sources $adapterSources

cmd /c "`"$vsDevCmd`" -arch=x64 >nul && $adapterCmd"
if ($LASTEXITCODE -ne 0) { throw "rtd_protocol_adapter_test 编译失败" }

Write-Host "[12/14] Run rtd_protocol_adapter_test"
& $adapterExe
if ($LASTEXITCODE -ne 0) { throw "rtd_protocol_adapter_test 运行失败" }

# === 7. modbus_port_real_test（验证真实 Modbus_port.c 能编译） ===
Write-Host "[13/14] Build modbus_port_real_test (clang-cl)"
$portExe = Join-Path $outDir "modbus_port_real_test_clang.exe"
$portSources = @(
    (Join-Path $repoRoot "tests\host\modbus_port_firmware_shim.c"),
    (Join-Path $repoRoot "Modbus_port\Modbus_port.c"),
    (Join-Path $repoRoot "Modbus_port\modbus_app.c"),
    (Join-Path $repoRoot "Modbus_port\modbus_rtu.c"),
    (Join-Path $repoRoot "rtd\rtd_utils.c"),
    (Join-Path $repoRoot "rtd\rtd_calibrate.c"),
    (Join-Path $repoRoot "nvr\nvr_params.c")
)
$logPath = Join-Path $repoRoot "log"
$portIncludes = @($repoRoot, $modbusPath, $rtdPath, $nvrPath, $logPath)
$portCmd = Build-Cmd -Compiler $clangCl -Output $portExe -Includes $portIncludes -Defines @("NVR_HOST_TEST") -Sources $portSources

cmd /c "`"$vsDevCmd`" -arch=x64 >nul && $portCmd"
if ($LASTEXITCODE -ne 0) { throw "modbus_port_real_test 编译失败" }

Write-Host "[14/14] Run modbus_port_real_test"
& $portExe
if ($LASTEXITCODE -ne 0) { throw "modbus_port_real_test 运行失败" }

# 清理临时文件
if (-not $KeepObjects) {
    Get-ChildItem $outDir -File -Include *.obj,*.ilk,*.pdb -ErrorAction SilentlyContinue | Remove-Item -Force -ErrorAction SilentlyContinue
}

Write-Host ""
Write-Host "All clang host tests passed."
