# LH32M0G3x 固件开发参考文档总目录

> **适用版本**：`LHL_FW_LH32M0_V4.0.0`（苏州领慧立芯 `LH32M0G3x` / `LH32M0G0` 系列，Cortex-M0+）
> **文档组成**：共 **29 份** Markdown 文档（4 份公共规范与多外设组合方案 + 23 份外设驱动参考 + 1 份代码生成规范与验收用例 + 本目录），可直接本地查阅，也可按需导入各类文档检索或问答工具。

---

## 一、使用方式

1. 日常开发可直接按下方目录查阅对应外设文档，或将本目录下文档整体导入常用的文档检索/知识库工具中。
2. 如需借助文档工具生成单外设或多外设组合例程，可参考 [99_代码生成规范与验收用例.md](99_代码生成规范与验收用例.md) 中的约束说明与输出结构，生成 `lh32m0xx_lhl.h` + `main.c` + `lh32m0xx_it.c`。

---

## 二、文档目录清单

### A. 系统规范、资源表与多外设配合（4 份）

| 序号 | 文件名 | 核心作用 |
| :--- | :--- | :--- |
| 00 | `00_系统底座与编码规范.md` | 编码约束、上电默认 IWDG、工程模板、时钟树、SysTick/Delay/RingBuffer/printf |
| 01 | `01_芯片资源与冲突检查表.md` | 外设时钟域、P0~P2 完整 AF 引脚表、DMA/DMAMUX 路由表、32 路 NVIC 与共享中断 |
| 02 | `02_外设互联胶水层.md` | DMA/DMAMUX 搬运联动、XLINK 硬件触发矩阵、PWR 5 种低功耗模式与唤醒机制 |
| 03 | `03_典型多外设组合配方库.md` | 6 套多外设协同方案（定时采集、串口不定长+ADC并发、多通道定序、低功耗、变送器、MIO扩展） |

### B. 外设驱动参考（23 份）

| 编号 | 文件名 | 对应驱动源码 | 核心能力覆盖 |
| :--- | :--- | :--- | :--- |
| 10 | `10_LH32M0G_UART.md` | `lh32m0g3x_uart.h/.c` | UART0/1、printf、中断+RingBuffer、DMA定长、DMA+BTIM1空闲帧、LPUART唤醒 |
| 11 | `11_LH32M0G_ADC.md` | `lh32m0g3x_adc.h/.c` | REF基准、双路24-bit ADC0/1、同步/硬件触发、激励电流IDAC、偏置、断线、温度、单/双路定序器 |
| 12 | `12_LH32M0G_DAC.md` | `lh32m0g3x_dac.h/.c` | 电压输出模式、4-20mA 电流环模式、HART 滤波、DAC_KEY 刷新机制 |
| 13 | `13_LH32M0G_GPIO.md` | `lh32m0g3x_gpio.h/.c` | P0/P1/P2 端口、驱动电流、上下拉、施密特触发、AFIO、SWD 引脚注意 |
| 14 | `14_LH32M0G_EXTI.md` | `lh32m0g3x_exti.h/.c` | GPIO 线 0~7 与内部唤醒线 8~13、共享中断分发、软件中断、低功耗唤醒 |
| 15 | `15_LH32M0G_RCC.md` | `lh32m0g3x_rcc.h/.c` | HSI/HSE/LSI/LSE、时钟树切换、MCO 输出、复位源检测、HSI 校准 |
| 16 | `16_LH32M0G_POWER.md` | `lh32m0g3x_power.h/.c` | Sleep / DeepSleep1 / DeepSleep2 / Snooze / Shutdown、PVD 欠压检测、备份域访问 |
| 17 | `17_LH32M0G_IWDG.md` | `lh32m0g3x_iwdg.h/.c` | 上电默认20s复位机制、Stop/Resume/Start/Reload、超时计算与低功耗行为 |
| 18 | `18_LH32M0G_TIM.md` | `lh32m0g3x_timer.h/.c` | TIM1/2 时基、PWM、输入捕获、输出比较、单脉冲、门控、触发、TRGO/DMA 互联 |
| 19 | `19_LH32M0G_BTIM.md` | `lh32m0g3x_btim.h/.c` | BTIMER_0/1（TIM5/TIM6）16位独立与32位级联、精确定时、配合串口空闲帧 |
| 20 | `20_LH32M0G_LPTIM.md` | `lh32m0g3x_lptim.h/.c` | LPTIM1/2 低功耗定时、PWM、XLINK 触发 ADC、DeepSleep 唤醒（EXTI 10/11） |
| 21 | `21_LH32M0G_RTC.md` | `lh32m0g3x_rtc.h/.c` | LSI/LSE/HSE_DIV128 时钟、秒中断、闹钟中断、DeepSleep 唤醒（EXTI 9） |
| 22 | `22_LH32M0G_SPI.md` | `lh32m0g3x_spi.h/.c` | SPI0(APB2)/SPI1(APB1) 主从、8/16-bit 轮询/中断、软件/硬件 CS、DMA 寄存器使能 |
| 23 | `23_LH32M0G_I2C.md` | `lh32m0g3x_i2c.h/.c` | I2C1 主从、100k/400kHz、阻塞/中断状态机、EEPROM/AHT30 交互、时钟延展 |
| 24 | `24_LH32M0G_DMA.md` | `lh32m0g3x_dma.h/.c` | 4通道 Direct/Chaining/Scatter-Gather、循环/单次/间隔、双缓冲、CH2/3 共享中断 |
| 25 | `25_LH32M0G_DMAMUX.md` | `lh32m0g3x_dmamux.h/.c` | 27 个有效请求源路由、Periodic_Trigger、动态重映射与链式从通道关闭规则 |
| 26 | `26_LH32M0G_XLINK.md` | `lh32m0g3x_xlink.h/.c` | XLINK0 硬件事件矩阵、XLINK1 逻辑反相、XB_IN/OUT 引脚与模拟/定时互联 |
| 27 | `27_LH32M0G_FLASH.md` | `lh32m0g3x_flash.h/.c` | 页擦除/单字编程/读、写保护、用户区地址边界与多字安全写入封装 |
| 28 | `28_LH32M0G_EEPROM.md` | `lh32m0g3x_eeprom.h/.c` | 双页 Flash 虚拟 EEPROM（24-bit 槽位）、安全初始化绕行与 32-bit/float 存取 |
| 29 | `29_LH32M0G_CRC.md` | `lh32m0g3x_crc.h/.c` | 硬件 CRC-32/MPEG-2（Word 写入）与软件 CRC8(SMBUS)/CRC16(XMODEM) |
| 30 | `30_LH32M0G_MCAL.md` | `lh32m0g3x_mcal.h/.c` | 硬件 MACL 乘加/除法加速器安全封装、`MACL_IRQn` 与 `qfplib-m0-full.a` 软浮点分工 |
| 31 | `31_LH32M0G_MIO.md` | `lh32m0g3x_mio.h/.c` | FlexIO 型可编程外设（Shifter+Timer）：模拟 Timer、第3路 UART、TM1622B LCD 驱动 |
| 32 | `32_LH32M0G_OWI.md` | `lh32m0g3x_owi.h` | `USE_LHL_OWI` 宏、与 AFE/DAC `OWI_OUTPUT` 关联现状及通用 1-Wire GPIO 替代实现 |

### C. 代码生成规范与验收用例（1 份）

| 序号 | 文件名 | 核心作用 |
| :--- | :--- | :--- |
| 99 | `99_代码生成规范与验收用例.md` | 4 步代码生成约束模板与 5 道综合验收用例 |

---

## 三、SDK 已知缺陷与禁用符号汇总

以下均为逐行核查 `LHL_FW_LH32M0_V4.0.0` 全部 `.h/.c` 与启动文件确认的真实缺陷，详情见对应外设文档第 3 节与第 7 节：

| 严重度 | 所属模块 | 源码缺陷 / 禁用符号 | 正确替代方案 |
| :--- | :--- | :--- | :--- |
| **致命** | **EEPROM** | `LHL_EEPROM_Init()` 首次运行把读出的 `0xFFFFFFFF` 内容值当地址写入，**必触发 HardFault** | 使用 `28_LH32M0G_EEPROM.md` 中的 `EEPROM_SafeInit()` |
| **致命** | **FLASH** | `LHL_FLASH_Program()` 在 `while` 循环内提前清 `PROGRAM_EN` 并恢复中断，**`Size > 1` 写入异常** | 循环调 `LHL_FLASH_ProgramWord()` 或用 `FLASH_ProgramWords_Safe()` |
| **严重** | **ADC** | `LHL_ADC_GetPending()` 传非 `ADC_IT_ERR` 时恒返 `SET`，传 `ADC_IT_ERR` 位掩码也不匹配 | 直接读 `pADC->ADC_STATUS_0/1` 位域 |
| **严重** | **ADC** | `ADC_InitTypeDef.Reference` 头文件注释写 V，但 `GetTemperature()` 公式强制要求 **mV**（`2500.0f`） | 始终传 mV 数值；双路定序器须额外手动调 `LHL_ADC_SetSync(ENABLE)` |
| **严重** | **DMA** | `LHL_DMA_ITConfig(..., DISABLE)` 漏写 `~`（`&= DMA_IT`），会误清 CSR 其他控制位 | 用 `NVIC_DisableIRQ` 或直接 `reg->DMA_DESN_CSR &= ~DMA_IT` |
| **严重** | **TIM** | `LHL_TIM_SetInputTrigger()` 漏写 `<< TIMER_TIMX_SMCR_TS_Pos`，把触发源写脏 `SMS` 位 | 禁用该函数，统一用 `LHL_TIM_SMInit()` |
| **严重** | **TIM** | `LHL_TIM_OC_Init()` 配置 `TIM_CHANNEL_2` 时仍硬编码写 `CCR1` | 初始化后补调 `LHL_TIM_OC_SetCompare(TIMx, TIM_CHANNEL_2, pulse)` |
| **严重** | **BTIM** | `LHL_BTIM_Stop(BTIMER)` 把 `&=` 误写成取模赋值 `%=`，无法停掉 `BTIMER_1` | 分别调 `LHL_BTIM_Stop(BTIMER_0)` 与 `LHL_BTIM_Stop(BTIMER_1)` |
| **严重** | **XLINK** | `LHL_XLINK_Init()` 用 `& 0x0F` 截断偏移，导致 `XLINK0_OUTPUT_LPTIM2_CL(0x0010)` 误写 `ED0` | 直接写 `pCROSSLINK->CROSS_LINK0_SEL4`（见 `26_LH32M0G_XLINK.md`） |
| **严重** | **RCC** | `LHL_RCC_GetSystemClockFreq()`/`GetClocksFreq()` 缺少 `>> RCC_CFGR_SWS_Pos`；`CalibrateHSI` 在 32MHz 溢出 | 用 `SystemCoreClockUpdate()`；校准 HSI 请在 16MHz 下执行 |
| **严重** | **MIO** | `LHL_MIO_UARTInit()` 的 `DISABLE` 分支把 `TIMCTL` 误写成 `SHIFTCTL`；`pMIO` 指针指向已删类型无法编译 | 必须用 **`MIO`** 指针；单向 UART 注意未用方向的 Timer 索引避开已用 Shifter |
| **严重** | **SPI** | `LHL_SPI_ITConfig()` 严禁按位或合并多个 `SPI_IT_*`（会丢失 `RXNE`） | 逐个中断源分开调用 `LHL_SPI_ITConfig()` |
| **链接报错** | **多模块** | **`.h` 有声明但 `.c` 未实现/被注释**：`LHL_UART_FlushData`、`LHL_DMA_SGAInit`、`LHL_SPI_Transmit`、`LHL_SPI_Receive`、`LHL_I2C_Config`、`LHL_LPTIM_PWM_Init`、`LHL_RCC_DeInit`、`RCC_BackupResetCmd`、`LHL_BTIM_GetCounter`、`IWDG_GetFlagStatus`、`lh32m0g3x_owi.c`(整个文件缺失) | 严禁调用，按对应外设文档第 3/5 节提供的有效 API 替代 |
| **编译/拼写** | **多模块** | `QSPI_IRQHandlern`（末尾多 `n`）、`DMA1_CH2_3_IRQHandler`（枚举为 `CH2_CH3`）、`LHL_XLINK_InvertSingal`、`DMA_MEMROY_TO_FIFO`、`RCC_APB2ENR_CORSSBAREN_Msk`、`LPTIM_MODE_PLUSE_COUNTER`、`FALSH_FLAG_VERIFYERROR`、`GPIO_Speed_*`（未定义）、`ADDR_MACL_*`（基址错误） | 严格复制对应外设文档中的精确符号 |
