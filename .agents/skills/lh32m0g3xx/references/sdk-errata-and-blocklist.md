# SDK 源码缺陷、禁用符号与排障速查

> 本文档内容全部核对自 `docs/README.md` 及 `Drivers/LHL/LH32M0G3x/{inc,lib}`、`Device/LH32M0G3x/` 源码。编写或审查代码时，凡命中本表项一律视为缺陷并按替代方案绕行。

---

## 1. 致命缺陷（必引发 HardFault 或数据损坏）

| 模块 | 缺陷符号 / 场景 | 源码根因 | 正确替代方案 |
| :--- | :--- | :--- | :--- |
| **EEPROM** | `LHL_EEPROM_Init()`（全新全擦除芯片首次运行） | `lh32m0g3x_eeprom.c` 在 `EEPROM_STATE_INIT` 分支把读出的 `0xFFFFFFFF` 内容值当成 Flash 地址写入，**必触发 HardFault** | 先用 `docs/28_LH32M0G_EEPROM.md` 中的 `EEPROM_SafeInit()` 检查并格式化 PageA（写 Version 与 Valid Magic），再交由 `LHL_EEPROM_Init()` 接管；禁用虚拟地址 `0xFF` 与哨兵数据 `0x00FFFFFF` |
| **FLASH** | `LHL_FLASH_Program(..., Size > 1, ...)` | `lh32m0g3x_flash.c` 在 `while (LHL_FLASH_GetFlag(FLASH_FLAG_PGDONE) != SET)` 循环内提前清除了 `PROGRAM_EN` 并恢复全局中断，多字写入异常 | 关中断 + `__LHL_FLASH_PROGRAM_ENABLE()` 后循环调用 `LHL_FLASH_ProgramWord()` 逐字等待 `PGDONE`，或直接使用 `docs/27_LH32M0G_FLASH.md` 中的 `FLASH_ProgramWords_Safe()`；写前必须先按页擦除且 4 字节对齐 |

---

## 2. 严重源码 Bug（功能静默失效或写脏寄存器）

| 模块 | 缺陷符号 / 场景 | 源码根因 | 正确替代方案 |
| :--- | :--- | :--- | :--- |
| **ADC** | `LHL_ADC_GetPending(ADCx, flag)` | `lh32m0g3x_adc.c` 对非 `ADC_IT_ERR` 参数直接恒返 `SET`；对 `ADC_IT_ERR(0x2)` 错按 `0x2` 与 `ADC_STATUS_x` 相与（实际错误位是 `ADC_FLAG_ERR = 0x0800`） | 禁用该函数；中断/轮询中直接判断 `(pADC->ADC_STATUS_0 & ADC_FLAG_RDY)` / `ADC_STATUS_1` |
| **ADC** | `ADC_InitTypeDef.Reference` | `.h` 注释误写“单位 V”，但 `LHL_ADC_GetTemperature()` 公式 `3022000.0f / Reference` 强制要求 **mV** | 一律传 **mV**（如 `2500.0f`）；片温测量必须满足 `ADC_1` + `TEMPP/TEMPN` + `ADC_PGA_GAIN_1` + `ADC_CODE_BIPOLAR`；RTD 比例测量填 `Rref` 欧姆值 |
| **ADC** | `LHL_ADC_DualChannelSequencerInit()` | `.c` 内部注释掉了 `LHL_ADC_SetSync(ENABLE)`，且定序器写配置时会把 `INTERRUPT_CONTROL_0` 覆写为 0 | 调用后手动补 `LHL_ADC_SetSync(ENABLE)` + 双路 `LHL_ADC_DMACmd()`；配置与接收数组必须 `__ALIGN(128)`（单路定序器 `__ALIGN(32)`）；依赖 `DMA1_CH1_IRQn` 判完成 |
| **ADC** | `LHL_ADC_StopBurnoutCurrent(ADCx)` | 清除了双路共用的 `BURNOUT_STRENTH_Msk`，停其中一路会把另一路强度也清零 | 双路共用断线检测时，停用一路后须重新配置另一路 |
| **ADC** | `LHL_ADC_StartBiasVoltage()` / 可选辅助 API | `IEXC`/`Burnout`/`Bias`/`TempSensor` 等按需可选辅助函数不自动开 `AFEEN` 时钟；`StartBiasVoltage` 直接整体覆写 `IO_CONTROL_VBIAS` | 仅在业务需要时按需启用；若启用，必须放在 `LHL_REF_Init()` 或 `LHL_ADC_Init()` 之后调用；多脚偏置需按位或一次性传入 |
| **DMA** | `LHL_DMA_ITConfig(h, it, DISABLE)` | `.c` 漏写 `~`（写成 `reg->DMA_DESN_CSR &= DMA_IT;`），会把 `ESG`/`DREQ`/`MAJORELINK` 等全部控制位误清零 | 严禁传 `DISABLE`；改用 `NVIC_DisableIRQ()` 或直接 `((DMA_DES_N_TypeDef *)(DMA_DES_N_BASE + 32u * ch))->DMA_DESN_CSR &= ~DMA_IT;` |
| **TIM** | `LHL_TIM_SetInputTrigger()` | `.c` 漏写 `<< TIMER_TIMX_SMCR_TS_Pos`，把触发源直接写脏了 `SMS` 位 | 禁用该函数，统一使用 `LHL_TIM_SMInit()` |
| **TIM** | `LHL_TIM_OC_Init(..., TIM_CHANNEL_2)` | `.c` 配置 CH2 时仍硬编码写 `TIMx->CCR1 = Pulse` | 配完 CH2 后立即补调 `LHL_TIM_OC_SetCompare(TIMx, TIM_CHANNEL_2, pulse)`，且不要在其后依赖未重设的 CH1 `CCR1` |
| **TIM** | `LHL_TIM_OC_Stop(TIMx, ch)` | 内部会关闭整个定时器计数 `CEN` | 仅需关单通道输出时改用 `LHL_TIM_OC_Cmd(TIMx, ch, DISABLE)` |
| **BTIM** | `LHL_BTIM_Stop(BTIMER)` / `GetPending(BTIMER)` | `Stop(BTIMER)` 把 `&=` 误写成 `%=` 无法停 `BTIMER_1`；`GetPending(BTIMER)` 落入 `else` 分支错读 `TFLG_0` | 停止级联模式分别调 `LHL_BTIM_Stop(BTIMER_0); LHL_BTIM_Stop(BTIMER_1);`；级联中断内传 `BTIMER_1` |
| **XLINK** | `LHL_XLINK_Init()` 配 `XLINK0_OUTPUT_LPTIM2_CL` | 函数内部用 `& 0x0F` 截断偏移，导致 `0x0010` 变成 `0x00`，实际误写 `ED0` | 直接写 `pCROSSLINK->CROSS_LINK0_SEL4 = (pCROSSLINK->CROSS_LINK0_SEL4 & ~0x1FU) | (uint32_t)input;`（见 `docs/26_LH32M0G_XLINK.md` §5.4） |
| **RCC** | `GetSystemClockFreq()` / `GetClocksFreq()` / `CalibrateHSI()` / `ClockConfig(LSE)` | 前两者漏写 `>> RCC_CFGR_SWS_Pos`，切非 HSI 时钟源算错并反写 `SystemCoreClock`；`CalibrateHSI(32000000)` `uint32_t` 乘法溢出；`ClockConfig(LSE)` 按位与误把 `P1.0` 配成 `EXTCLKIN`；`ITConfig(uint8_t)` 截断 `0x100` | 用 `SystemCoreClockUpdate()` + `GetHCLK/PCLK1/PCLK2Freq()`；校准缩放至 `<= 16MHz`；切 LSE 若 `P1.0` 已占用改底层 `SYSCLKConfig`；切频后补 `LHL_SetTickReload(SystemCoreClock)` |
| **MIO** | `LHL_MIO_UARTInit()` / `pMIO` | `DISABLE` 分支把 `TIMCTL` 误写成 `SHIFTCTL`；`lh32m0g3x.h` 的 `pMIO` 指向已删除的 `MIO_TypeDef` 直接编译报错 | 寄存器基址必须用 `lh32m0g3x_mio.h` 的 **`MIO`**；单向模拟 UART 时，禁用方向的 Timer 索引应避开有效 Shifter |
| **SPI** | `LHL_SPI_ITConfig(pSPIx, it1 \| it2, ...)` | 源码用 `==` 匹配单个枚举而非按位与，合并传入会丢失 `RXNE` 等中断 | 逐个中断源分开调用 `LHL_SPI_ITConfig()` |
| **DAC** | `LHL_DAC_Init(&DAC_Init)` | 8 个结构体字段无掩码左移按位或后整字覆写 `pDAC->CTRL`，未初始化栈垃圾会污染控制位，且会原地改写结构体 | 调用前必须 `memset(&DAC_Init, 0, sizeof(DAC_Init))` 并显式赋值全部 8 个字段，不可传 `const` 结构体 |
| **MCAL** | `MACL_*mul*()` | 未开 `MCALEN` 时钟、无返回值、内部调 `printf`、未加 `volatile` | 生产环境使用 `docs/30_LH32M0G_MCAL.md` 安全封装；**禁用** `lh32m0g3x.h` 末尾错误的 `ADDR_MACL_* (0x400234xx)`，正确基址是 `pMACL (0x40024000)` |

---

## 3. 有声明无实现的禁用符号（调用即报错或死链）

以下符号在 `.h` 中有声明/宏但在 `.c` 中未实现或已被 `#if 0`/注释废弃，**严禁调用**：

- **UART**：`LHL_UART_FlushData`（清接收缓冲改用 `while (pUARTx->LSR & UART_FLAG_DR) { (void)LHL_UART_ReadData(pUARTx); }`）
- **ADC**：`LHL_ADC_GetmVoltage`、`LHL_ADC_ChannelSequencer0Init`
- **DMA**：`LHL_DMA_SGAInit`（SGA 直接用 `LHL_DMA_Init`）
- **SPI**：`LHL_SPI_Transmit`、`LHL_SPI_Receive`（用 `LHL_SPI_TransmitReceive` 或寄存器轮询）
- **I2C**：`LHL_I2C_Config`（用 `LHL_I2C_Init(I2C_HandleTypeDef*)`；且勿取消注释 `.c` 里的 `EEPROM_ADDRESS_16_BIT`）
- **TIM**：`LHL_TIM_IC_Start`、`LHL_TIM_OC_Start`、`TIM_SLAVEMODE_EXTERNAL2`、`TIM_PWMIConfig`、`TIM_EncoderInterfaceConfig`、`TIM_ETRClockMode1Config`、`TIM_ETRClockMode2Config`
- **BTIM**：`LHL_BTIM_GetCounter`（直接读 `pBTIM->CVAL_0` / `pBTIM->CVAL_1`）
- **LPTIM**：`LHL_LPTIM_PWM_Init`（改用 `LHL_LPTIM_Init` + `LHL_LPTIM_PWM_Start`）；以及 `lh32m0g3x_lptim.h` 中所有 STM32 残留 `LPTIM_OC_ConfigTypeDef`、`LPTIM_IC_ConfigTypeDef`、`LPTIM_FLAG_*`、`LPTIM_IT_*`、`LPTIM_DMA_*`
- **RCC**：`LHL_RCC_DeInit`、`RCC_BackupResetCmd`
- **IWDG**：`IWDG_GetFlagStatus`（直接读 `pIWDG->SR & IWDG_SR_PVU_Msk / RVU_Msk`）
- **POWER**：`PWR_MODE_SPECIAL`
- **MIO / common**：`MIO_SetShifterConfig`、`MIO_SetTimerConfig`、`MIO_GetShifterBufferAddress`、`MIO_RegisterHandleIRQ`、`MIO_UnregisterHandleIRQ`、`MIO_SetPinConfig`、`SDK_Malloc`、`SDK_Free`、`SDK_DelayAtLeastUs`
- **OWI**：不存在 `lh32m0g3x_owi.c` 与任何 `LHL_OWI_*` 函数
- **GPIO**：`GPIO_Speed_2MHz/25MHz/50MHz/100MHz`（未定义兼容宏）、`GPIO_PIN_8~15`、`GPIO_PIN_All`

---

## 4. 拼写差异与命名陷阱（必须逐字符照抄 SDK 原样）

| 常见误写 | SDK 真实精确符号 | 所在位置 / 后果 |
| :--- | :--- | :--- |
| `QSPI_IRQHandler` | **`QSPI_IRQHandlern`**（Keil 版末尾有 `n`；IAR 版无 `n`） | `startup_lh32m0g3x.s`，写错导致 FLASH 中断永不触发 |
| `DMA1_CH2_3_IRQn` / `DMA1_CH2_CH3_IRQHandler` | 枚举 **`DMA1_CH2_CH3_IRQn`**；ISR **`DMA1_CH2_3_IRQHandler`** | `lh32m0g3x_lhl_config.h` vs `startup_lh32m0g3x.s` |
| `LHL_XLINK_InvertSignal` | **`LHL_XLINK_InvertSingal`** | `lh32m0g3x_xlink.h` |
| `XLINK0_INPUT_LPTIM0_INT` | **`XLINK0_INPUT_LPTIM1_INT`** / `LPTIM2_INT` | 旧例程残留名，V4.0.0 已移除 |
| `RCC_APB2ENR_CROSSBAREN_Msk` | **`RCC_APB2ENR_CORSSBAREN_Msk`** | `lh32m0g3x.h` |
| `DMA_MEMORY_TO_FIFO` | **`DMA_MEMROY_TO_FIFO`** | `lh32m0g3x_dma.h`（且实际按 M2M 处理） |
| `LPTIM_MODE_PULSE_COUNTER` | **`LPTIM_MODE_PLUSE_COUNTER`** | `lh32m0g3x_lptim.h` |
| `FLASH_FLAG_VERIFYERROR` | **`FALSH_FLAG_VERIFYERROR`** | `lh32m0g3x_flash.h` |
| `IWDG_Prescaler_32` | **`IWDG_PRESCALER_32`** | 旧例程残留驼峰名，已改全大写 |
| `USE_LHL_PRINTF` | **`LHL_UART_PRINTF`**（如 `#define LHL_UART_PRINTF pUART0`） | `lh32m0g3x_lhl.c` 实际判断宏 + Keil `Use MicroLIB` |
| `pMIO` | **`MIO`** | `lh32m0g3x_mio.h` |

---

## 5. 常见故障症状快速排障

| 现象 | 首查原因链 |
| :--- | :--- |
| **上电约 20 秒整机自动复位** | `main()` 开头未调用 `LHL_IWDG_Stop()` 或未在 20 秒内喂狗；亦可用 `LHL_RCC_GetResetSource()` 确认 `IWDGReset` |
| **进入 `DeepSleep` 后 SWD 再也连不上** | 芯片刚上电就休眠，需先在 `main()` 最开头保留 `LHL_Delay_uS(1000000)` 留出 SWD 握手窗口，再用复位键配合下载恢复 |
| **刚启动就触发 HardFault** | 1. 新芯片直接调 `LHL_EEPROM_Init()`；2. Flash 写入未 4 字节对齐；3. 访问未开启时钟的 `pMACL` 或引用过期 `ADDR_MACL_*` |
| **调用 `LHL_Delay()` 死循环卡死** | 未调用 `LHL_SysTick_Init()`，或 `SysTick_Handler()` 未调用 `LHL_IncTick()`，或在中断上下文中调用 `LHL_Delay()` |
| **片温传感器读出 `-272°C`** | `ADC_InitTypeDef.Reference` 误填了 `2.5f`（V）而非 `2500.0f`（mV），或未用 `ADC_1` + `GAIN_1` + `BIPOLAR` |
| **辅助模拟控制（IEXC/Bias/Temp/Burnout）完全无效** | 在 `LHL_REF_Init()` / `LHL_ADC_Init()` 之前调用，此时 `RCC_APB2ENR_AFEEN_Msk` 尚未开启 |
| **`printf` 无任何输出** | 1. 误用 `USE_LHL_PRINTF`（应为 `LHL_UART_PRINTF`）；2. Keil 未勾选 `Use MicroLIB`；3. 波特率不满足 `< PCLKx / 16` |
| **RS485 发送最后 1~2 字节丢失/乱码** | 只判断了 `TXE`/`THRE` 就拉低 DE/RE，必须轮询等待 `LHL_UART_GetFlag(pUARTx, UART_FLAG_TEMT) == SET` |
| **链接报错 Undefined symbol `LHL_MIO_*` / `LHL_XLINK_*` / `qfp_*`** | `Template_Minimal.uvprojx` 的 `lhl` 组默认不含 `lh32m0g3x_mio.c`、`lh32m0g3x_xlink.c` 与 `qfplib-m0-full.a`，需手动加入工程组 |
