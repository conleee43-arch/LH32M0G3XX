# 文档、驱动源码与官方工程路由总表

> `LHL_FW_LH32M0_V4.0.0` 仓库内自带源码核对文档与芯片参考手册（`docs/`）、`Drivers/LHL/LH32M0G3x/` 驱动库，以及 `Example/LH32M0G3x/` 和 `Application/LH32M0Gx/` 下对应的 Keil/IAR 具体例程。开发前按本表定位具体文档与最接近的例程实读参考，不凭记忆写代码。

---

## 1. 全局架构与多外设协同文档（优先必读）

| 文档 | 核心内容 | 适用场景 |
| :--- | :--- | :--- |
| `docs/README.md` | 全套文档总览与 SDK 已知缺陷/禁用符号汇总表 | 快速查全库禁区与目录 |
| `docs/00_系统底座与编码规范.md` | 编码红线、`lh32m0xx_lhl.h` 模板、默认时钟、`SysTick`/`Delay`/`RingBuffer`/`printf` | 任何新工程起手、公共工具复用 |
| `docs/01_芯片资源与冲突检查表.md` | 外设实例指针与总线时钟域、P0~P2 完整 AF 复用表、DMAMUX 27 个请求源、32 路 NVIC 与共享中断、EXTI 0~13 | 多外设引脚/DMA/中断冲突核查 |
| `docs/02_外设互联.md` | DMA 4 种传输模式与 SGA TCD 规范、XLINK0/1 硬件路由、PWR 5 种电源模式与 EXTI 唤醒链 | 跨外设零 CPU 联动与低功耗架构 |
| `docs/03_典型多外设组合配方库.md` | 6 套多外设组合配方（定时采集、UART 空闲+ADC 并发、多通道定序、DeepSleep2 唤醒、智能变送器 RTD+DAC+Modbus、MIO+XLINK 扩展） | 复杂系统架构选型 |
| `docs/LHLX-3-RM-001 LH32M0G3XX Reference Manual_CN_PreB.pdf` | 芯片参考手册（PreB 预发布版）：寄存器定义、模拟前端、信号链与硬件原理 | 寄存器直操、硬件原理与手册章节核对 |

---

## 2. 外设驱动文档、头文件与官方例程对应表

| 外设/主题 | `docs/` 文档 | `Drivers/LHL/LH32M0G3x/` | `Example/LH32M0G3x/` 参考例程 |
| :--- | :--- | :--- | :--- |
| **UART** | `10_LH32M0G_UART.md` | `lh32m0g3x_uart.h/.c` | `UART_Printf`、`UART_Interrupt`、`UART_Interrupt _with_Parity_Check`、`UART_DMA`、`UART_DMA_Idle_Interrupt`、`UART_Sleep`、`UART_ADC_TIME_DMA` |
| **ADC / REF / IEXC / RTD** | `11_LH32M0G_ADC.md` | `lh32m0g3x_adc.h/.c` | `ADC_Single_Polling`、`ADC_Dual_Independent_Interrupt`、`ADC_Dual_Synchronous_Interrupt`、`ADC_Dual_Hardware_Trigger`、`ADC_Bias_Voltage`、`ADC_Current_Excitation`、`ADC_Open_Wire_Detection`、`ADC_Temperature_Sensor`、`ADC_DMA_Double_Buffering`、`ADC_DMA_MaxSpeed`、`ADC_DMA_Scatter_Gather`、`ADC_DMA_UART`、`ADC_DMA_Single_Channel_Sequencer`、`ADC_DMA_Dual_Channel_Sequencer`、`High_REF3WRTD`、`2CH3WRTD`、`2CH3WRTD_Modbus`、`CYX19` |
| **DAC / 4-20mA / HART** | `12_LH32M0G_DAC.md` | `lh32m0g3x_dac.h/.c` | `DAC_Voltage_Output`、`DAC_Current_Loop`、`ADC_DMA_Scatter_Gather`、`G314_HART` |
| **GPIO** | `13_LH32M0G_GPIO.md` | `lh32m0g3x_gpio.h/.c` | `GPIO`、`Template_Minimal` |
| **EXTI** | `14_LH32M0G_EXTI.md` | `lh32m0g3x_exti.h/.c` | `GPIO_EXTI`、`PWR_DeepSleep_EXTI` |
| **RCC / 时钟** | `15_LH32M0G_RCC.md` | `lh32m0g3x_rcc.h/.c` | `RCC_HSE`、`RCC_LSE`、`RCC_MCO`、`RCC_HSI_Calibration`、`RCC_Reset_Source` |
| **POWER / PVD** | `16_LH32M0G_POWER.md` | `lh32m0g3x_power.h/.c` | `PWR_Sleep`、`PWR_DeepSleep_EXTI`、`PWR_DeepSleep_IWDG`、`PWR_DeepSleep_LPTIM`、`PWR_DeepSleep_LPUART`、`PWR_DeepSleep_LSE`、`PWR_DeepSleep_RTC`、`PWR_PVD`、`PWR_Shutdown` |
| **IWDG** | `17_LH32M0G_IWDG.md` | `lh32m0g3x_iwdg.h/.c` | `IWDG`、`PWR_DeepSleep_IWDG` |
| **TIM1 / TIM2** | `18_LH32M0G_TIM.md` | `lh32m0g3x_timer.h/.c` | `TIM_Timebase_Interrupt`、`TIM_PWM`、`PWM_P05`、`TIM_InputCapture`、`TIM_OutputCompare`、`TIM_OnePulse`、`TIM_GateMode`、`TIM_TriggerMode` |
| **BTIM (TIM5/6)** | `19_LH32M0G_BTIM.md` | `lh32m0g3x_btim.h/.c` | `BTIM_Interrupt`、`BTIM_Chained_Mode`、`BTIM_Precise_Timing`、`UART_DMA_Idle_Interrupt` |
| **LPTIM1 / 2** | `20_LH32M0G_LPTIM.md` | `lh32m0g3x_lptim.h/.c` | `LPTIM_Interrupt`、`LPTIM_PWM`、`PWR_DeepSleep_LPTIM` |
| **RTC** | `21_LH32M0G_RTC.md` | `lh32m0g3x_rtc.h/.c` | `RTC_Second_Interrupt`、`RTC_Alarm_Interrupt`、`PWR_DeepSleep_RTC` |
| **SPI0 / 1** | `22_LH32M0G_SPI.md` | `lh32m0g3x_spi.h/.c` | `SPI_M_S_Master_Polling`、`SPI_M_S_Master_Interrupt`、`SPI_M_S_Slave_Interrupt` |
| **I2C1** | `23_LH32M0G_I2C.md` | `lh32m0g3x_i2c.h/.c` | `I2C_M_S_Master_Interrupt`、`I2C_M_S_Slave_Interrupt`、`I2C_Master_EEPROM`、`I2C_Master_Temperature_Sensor` |
| **DMA** | `24_LH32M0G_DMA.md` | `lh32m0g3x_dma.h/.c` | `DMA_Memory_Copy`、`ADC_DMA_*`、`UART_DMA*`、`UART_ADC_TIME_DMA` |
| **DMAMUX** | `25_LH32M0G_DMAMUX.md` | `lh32m0g3x_dmamux.h/.c` | 随各 DMA 例程联动 |
| **XLINK** | `26_LH32M0G_XLINK.md` | `lh32m0g3x_xlink.h/.c` | `CROSS_LINK`、`ADC_Dual_Hardware_Trigger`、`RCC_HSI_Calibration` |
| **FLASH** | `27_LH32M0G_FLASH.md` | `lh32m0g3x_flash.h/.c` | `FLASH`、`2CH3WRTD_Modbus` |
| **虚拟 EEPROM** | `28_LH32M0G_EEPROM.md` | `lh32m0g3x_eeprom.h/.c` | `EEPROM`（注意该原生例程直接调 `LHL_EEPROM_Init`，新代码务必按文档改用 `EEPROM_SafeInit`） |
| **CRC** | `29_LH32M0G_CRC.md` | `lh32m0g3x_crc.h/.c` | `CRC` |
| **MCAL / MACL & 软浮点** | `30_LH32M0G_MCAL.md` | `lh32m0g3x_mcal.h/.c`、`qfplib-m0-full.h/.a` | `docs/30_LH32M0G_MCAL.md`（例程仅默认编译未业务调用） |
| **MIO / TM1622B** | `31_LH32M0G_MIO.md` | `lh32m0g3x_mio.h/.c`、`sdk_mio_common.h` | `MIO_Timer_Interrupt`、`MIO_UART`（注：`MIO_TM1622B` 当前为模板空骨架，TM1622B 驱动见 `docs/31_LH32M0G_MIO.md`） |
| **OWI** | `32_LH32M0G_OWI.md` | `lh32m0g3x_owi.h`（无 `.c`） | 无官方例程（外部 1-Wire 传感器请用 GPIO 开漏替代） |

---

## 3. 应用层示范工程与调试辅助

| 目录 | 说明 |
| :--- | :--- |
| `Example/LH32M0G3x/Template_Minimal/` | 标准新工程模板与脚手架复制源（`main.c` + `lh32m0xx_it.c` + `lh32m0xx_lhl.h` + `KEIL/`） |
| `Example/LH32M0G3x/SYSTICK/` | `LHL_SysTick_Init()` / `LHL_Delay()` 基准示例 |
| `Example/LH32M0G3x/RTT_JLINK/` | J-Link SEGGER RTT 无串口日志示例 |
| `Application/LH32M0Gx/FreeRTOS/` | Cortex-M0+ FreeRTOS 移植层（`port/`）与示范工程（`demo/`） |
| `Application/LH32M0Gx/IAP_Bootloader/` | 串口 YModem IAP Bootloader（`Boot/`）+ 双 App 工程（`App1/`、`App2/`）+ `LH32M0G3x 串口IAP升级指南.pdf` |
