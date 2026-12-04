# Host C Tests with Clang on Windows

## What this uses

- Visual Studio 2022 developer environment (`VsDevCmd.bat`)
- `clang-cl.exe`
- MSVC headers and linker from Visual Studio

This repo currently does **not** use Keil/MDK for `tests/host/*.c`. These tests are desktop executables, not MCU firmware targets.

## Prerequisites

Install one of the following:

1. LLVM for Windows (`clang-cl.exe` in `C:\Program Files\LLVM\bin`)
2. Or Visual Studio component: **C++ Clang tools for Windows**

For Visual Studio 2022, the exact component IDs are:

- `Microsoft.VisualStudio.ComponentGroup.NativeDesktop.Llvm.Clang`
- `Microsoft.VisualStudio.Component.VC.Llvm.Clang`
- `Microsoft.VisualStudio.Component.VC.Llvm.ClangToolset`

On this machine, Visual Studio Community 2022 is installed at:

```text
C:\Program Files\Microsoft Visual Studio\2022\Community
```

The quickest non-GUI install route is:

```powershell
"C:\Program Files (x86)\Microsoft Visual Studio\Installer\setup.exe" modify `
  --installPath "C:\Program Files\Microsoft Visual Studio\2022\Community" `
  --add Microsoft.VisualStudio.ComponentGroup.NativeDesktop.Llvm.Clang `
  --passive --norestart
```

## Run

From repo root:

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\host\run_host_tests_clang.ps1
```

Keep intermediate files:

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\host\run_host_tests_clang.ps1 -KeepObjects
```

## Output

Compiled executables are written to:

```text
tests/host/out-clang/
```

Expected success output:

```text
modbus_app_test: ok
modbus_rtu_test: ok
nvr_params_test: ok
clang host tests passed.
```

## Notes

- Existing `tests/host/*.exe` files may be stale. Always recompile before trusting results.
- If `clang-cl.exe` is not found, verify one of these exists and rerun the script:
  - `C:\Program Files\LLVM\bin\clang-cl.exe`
  - `C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Tools\Llvm\x64\bin\clang-cl.exe`
