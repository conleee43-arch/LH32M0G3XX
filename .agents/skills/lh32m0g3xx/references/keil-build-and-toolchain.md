# 工程组织、例程布局参考与 Keil/IAR 构建指南

> **使用原则**：新建或改造工程时，应直接实读 `Example/LH32M0G3x/` 与 `Application/LH32M0Gx/` 下与目标外设或业务形态最接近的具体例程目录（包含对应 `KEIL/*.uvprojx` 与 `IAR/*.ewp`），不要局限于单一模板；仓库例程列表动态增减时，以目录下实际存在的工程为准。

---

## 1. 工程目录层级与布局规律

### 1.1 标准目录层级与相对路径深度

- **基础例程层（`Example/LH32M0G3x/<Name>/`，4 级回溯 `..\..\..\..\`）**：
  - 必备 3 件套：`main.c`、`lh32m0xx_it.c`、`lh32m0xx_lhl.h`，配套 `KEIL/<Name>.uvprojx`（部分例程同时提供 `IAR/*.ewp`）。
  - IncludePath：`..\..\..\..\Device\LH32M0G3X;..\..\..\..\Drivers\CMSIS\Core\Include;..\..\..\..\Drivers\LHL\LH32M0G3x\inc;..\`（若有子模块目录如 `rtd/`、`log/`、`nvr/`、`Modbus_port/`，按需加 `..\` 或子路径）。
- **应用工程层（`Application/LH32M0Gx/<App>/.../`，5 级回溯 `..\..\..\..\..\`）**：
  - `FreeRTOS/demo`：组 `user, startup, lhl, freertos/src, freertos/port`；`IROM = 0x08000000 / 0x1D000`；IncludePath 追加 FreeRTOS 头路径与 `..\..\port`。
  - `IAP_Bootloader/{Boot,App1,App2}`：`Boot` 使用 `IROM = 0x08000000 / 0x4000` 并增加 `ymodem` 组；`App1` / `App2` 使用 `IROM = 0x08004000 / 0x10000`。

### 1.2 `.uvprojx` 与 `IAR` 常见配置规律

| 配置项 | 工程常见配置 | 说明与参考样本 |
| :--- | :--- | :--- |
| **编译器 (`uAC6`)** | 绝大多数例程使用 `uAC6 = 1`（ARMCLANG v6，工程中常见 `V6.21` / `V6.24`） | 仅个别旧工程如 `PWR_DeepSleep_LSE` 仍为 AC5（`uAC6 = 0`）；注意 `pCCUsed` 须与本机安装的 ARMCLANG 版本兼容 |
| **MicroLIB (`useUlib`)** | 统一开启 `useUlib = 1` | 支撑 `lh32m0g3x_lhl.c` 中的 `LHL_UART_PRINTF` 重定向 |
| **预处理 `Define`** | 通常为空 | 芯片封装宏（`QFN48_PKG` / `QFN40_PKG` / `QFN32_PKG`）统一写在各工程 `lh32m0xx_lhl.h` 中 |
| **`PackID`** | `LegendSemi.LH32M0G3x_DFP.1.0.2`（部分旧例程为 `1.0.0`） | 新工程建议安装 `Patch/Keil/LegendSemi.LH32M0G3x_DFP.1.0.2.pack` |
| **IAR 并行工程** | 多数基础例程附带 `IAR/*.ewp` | 使用 IAR 时注意中断向量表以 `Device/LH32M0G3x/IAR/startup_lh32m0g3x.s` 为准（无尾 `n` 的 `QSPI_IRQHandler`） |

### 1.3 文件组（Groups）组织方式：单模块 vs 多模块业务工程

| 工程规模 | 文件组形态 | 代表参考例程 |
| :--- | :--- | :--- |
| **标准单模块 / 组合例程** | `user` + `lhl` + `startup` | `Template_Minimal`、`ADC_DMA_Dual_Channel_Sequencer`、`DAC_Current_Loop`、`UART_ADC_TIME_DMA` |
| **工业多模块业务工程** | 按业务模块拆组：`log`、`rtd`、`modbus`、`nvr`、`SEGGER_RTT` 等 | • `2CH3WRTD` (`user, lhl, startup, log`)<br>• `High_REF3WRTD` (`user, rtd, log, lhl, startup`)<br>• `2CH3WRTD_Modbus` (`user, modbus, rtd, lhl, startup, nvr`)<br>• `RTT_JLINK` (`user, SEGGER_RTT, lhl, startup`) |

---

## 2. `lhl` 驱动文件组覆盖与全量超集样本

`Drivers/LHL/LH32M0G3x/lib/` 包含各外设 `.c` 驱动与软浮点库 `qfplib-m0-full.a`，但不同例程的 `.uvprojx` 按需收录：

1. **基础例程默认配置（参考 `Template_Minimal`）**：
   包含常见 21 个 `.c`（`adc`、`btim`、`crc`、`dac`、`dma`、`dmamux`、`eeprom`、`exti`、`flash`、`gpio`、`i2c`、`iwdg`、`lhl`、`lptim`、`mcal`、`power`、`rcc`、`rtc`、`spi`、`timer`、`uart`）。
2. **模板默认未包含、按需手动补充的 3 个组件**：
   - `lh32m0g3x_mio.c`：参考已加入该文件的 `MIO_Timer_Interrupt`、`MIO_UART`、`RCC_HSI_Calibration`、`UART_DMA_Idle_Interrupt`。
   - `lh32m0g3x_xlink.c`：参考已加入该文件的 `2CH3WRTD`、`ADC_Dual_Hardware_Trigger`、`CROSS_LINK`、`DMA_Memory_Copy`、`RCC_HSI_Calibration`、`TIM_*`、`UART_DMA`、`UART_DMA_Idle_Interrupt`。
   - `qfplib-m0-full.a`：例程默认未链接；用到 `qfplib-m0-full.h` 时需手动以 `FileType = 4` 加入工程。
3. **全量驱动超集参考样本**：
   - 同时包含 `mio.c` 与 `xlink.c` 等全部外设 `.c` 的现成 `.uvprojx` 样本可参考 **`RCC_HSI_Calibration`** 与 **`UART_DMA_Idle_Interrupt`**。
   - *注*：当前仓库中的 `Example/LH32M0G3x/MIO_TM1622B/` 仅为尚未填入业务代码的 `Template_Minimal` 空骨架（无 `mio.c`），MIO 驱动开发请直接参考 `MIO_Timer_Interrupt`、`MIO_UART` 及 `docs/31_LH32M0G_MIO.md`。

---

## 3. 使用官方脚手架新建工程

仓库根目录提供 `tools/New-ExampleFromTemplate.ps1`，从 `Example/LH32M0G3x/Template_Minimal` 复制标准结构到 `Example/LH32M0G3x/<Name>` 并自动改写 `.uvprojx` 的 `<OutputName>`（UTF-8 无 BOM）：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\tools\New-ExampleFromTemplate.ps1 -Name MyProject
```

- **命名约束**：`Name` 仅允许英文字母、数字和下划线（`^[A-Za-z0-9_]+$`），不可与现有目录重名。
- **建完即补**：若新工程使用 `LHL_MIO_*`、`LHL_XLINK_*` 或 `qfplib-m0-full.h`，务必向 `<Name>.uvprojx` 的 `lhl` 组补充对应 `.c`/`.a`（或直接比照 `RCC_HSI_Calibration` / `UART_DMA_Idle_Interrupt` / `2CH3WRTD_Modbus` 调整文件组）。

---

## 4. Keil 命令行编译与退出码

优先通过 Skill 脚本编译并自动汇总诊断信息：

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\.agents\skills\lh32m0g3xx\scripts\Build-KeilProject.ps1 -ProjectPath Example\LH32M0G3x\<Name>\KEIL\<Name>.uvprojx
```

`UV4.exe -b <uvprojx> -j0 -o <logfile>` 标准退出码含义：
- `0`：0 Errors, 0 Warnings（通过）
- `1`：0 Errors, >=1 Warnings（编译生成成功，带警告）
- `2`：>=1 Errors（编译失败）
- `3`：命令行/工程路径/配置错误（失败）
- 若目标机器未安装 Keil MDK（找不到 `UV4.exe`），脚本返回退出码 `127`，此时必须在交付中明确声明“未经 Keil 编译验证”。
- **常见工具链环境报错排障**：若编译日志出现 `Error: L9511E: Your installation could be misconfigured or corrupted` 或 `CreateProcess failed, Command: '...\ARMCLANG\bin\\ArmCC'`，通常表示本机 Keil MDK / ARMCLANG 安装残缺（如缺少 `ARM\ARMCLANG\sw`、`include`、`lib` 目录）、License 未配置，或工程 `<pCCUsed>`（如 V6.24）与本机已安装版本（如 V6.21）不一致。出现此情况时须修复 PC 端 Keil 安装或补全编译后再上板，交付中应标注“受本机工具链环境限制，当前工程未经编译验证”。

---

## 5. `Patch/` 与仓库清理规则

- **Keil Pack / SVD / J-Link / IAR 补丁**位于 `Patch/`：
  - Keil：`Patch/Keil/LegendSemi.LH32M0G3x_DFP.1.0.2.pack`（安装包路径勿含中文/空格），寄存器视图见 `Patch/Keil/Arm/如果无法在KEIL中查看外设寄存器.txt`。
  - J-Link：`Patch/JLink/JLink_V7.62_and_Above/JLinkDevices/` 复制到 `%APPDATA%\SEGGER`。
  - IAR：`Patch/IAR/arm/` 器件/调试/Flashloader/icf 文件及 `Device/LH32M0G3x/IAR/startup_lh32m0g3x.s`（注意 IAR 启动文件为无尾 `n` 的 `QSPI_IRQHandler`）。
- **清理脚本 `CleanTarget.bat` 警告**：根目录 `CleanTarget.bat` 会递归删除 `Objects/`、`Listings/` 及 **`*.py`、`*.log`、`*.bak`、`*.o`、`*.axf`、`*.hex`** 等产物。因此**不要在仓库内创建 `.py` 脚本**，临时编译日志请写到 `$env:TEMP`。
