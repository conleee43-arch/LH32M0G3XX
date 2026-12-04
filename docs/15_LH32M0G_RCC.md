# RCC 驱动参考（时钟树 / HSI·HSE·LSI·LSE / MCO / 复位源 / HSI 校准）

> **说明**：覆盖 `lh32m0g3x_rcc.h/.c` 与 `system_lh32m0g3x.c` 的有效 API、4 路时钟源切换、MCO 输出、LSE+LPTIM2+TIM1 自动校准 HSI 方案及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_rcc.h`、`lib/lh32m0g3x_rcc.c`、`Device/LH32M0G3x/system_lh32m0g3x.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及全部 5 个 `RCC_*` 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 时钟与复位控制器 **`pRCC`**，配合 CMSIS 全局主频变量 `SystemCoreClock`、`CoreClockShift`、`HSITrimCode` |
| **4 路系统时钟源** | ① **HSI**：内部高速 RC，标称 `HSI_VALUE = 32MHz`，支持 `DIV1`（32MHz）或 `DIV2`（16MHz）；**上电默认启动频率 `SYS_VALUE = (HSI/2)/8 = 2MHz`**；<br>② **HSE**：外部有源时钟输入（经 `P1.0 / GPIO1_0_AF_EXTCLKIN`，范围 `1MHz ~ 32MHz`，50% 占空比），须在 `lh32m0xx_lhl.h` 同步修改 `HSE_VALUE`；<br>③ **LSI**：内部低速 RC，标称 `LSI_VALUE = 32kHz`（默认给 IWDG，可选给 RTC / LPTIM / SYSCLK）；<br>④ **LSE**：外部低速晶振，标称 `LSE_VALUE = 32768Hz`（位于备份域 `BDCR`，可选给 RTC / LPTIM / SYSCLK） |
| **总线分频层级** | `SYSCLK` → `HPRE`（1/2/4/8/16/64/128/256/512，**无 32 分频**）→ `HCLK` → `PPRE1`（1/2/4/8/16）→ `PCLK1`（APB1）与 `PPRE2`（1/2/4/8/16）→ `PCLK2`（APB2） |
| **MCO 时钟输出** | 支持将 9 种内部时钟（LSI / SYSCLK / HSI / HSE / LSE / PCLK1 / PCLK2 / HCLK / ADC_OUT_CLK）输出至 `ECLKOUT` 复用引脚供示波器/外设使用 |
| **复位源诊断** | 可识别上电/掉电复位 (`POR`)、NRST 引脚复位 (`PIN`)、软件复位 (`SFT`)、独立看门狗复位 (`IWDG`) 及欠压复位 (`PVD`) |
| **HSI 在线校准** | 支持以 LSE 为基准（结合 `LPTIM2 + XLINK + TIM1` 输入捕获）微调 `pRCC->CR` 的 `CAL` / `TRIM` 码（设计校准范围 ±3%），并支持 `LHL_RCC_ResetHSI()` 一键还原出厂值 |
| **能力边界** | ① **无片上 PLL**，最高系统主频受限于 HSI (32MHz) 或外部 HSE (≤ 32MHz)；② 写 `pRCC->CR` 校准码前必须 `LHL_RCC_Unlock()`，写完 `LHL_RCC_Lock()`；③ 源码中 `LHL_RCC_GetSystemClockFreq()`、`LHL_RCC_GetClocksFreq()`、`LHL_RCC_ITConfig()`、`LHL_RCC_CalibrateHSI()` 均存在需严格规避的源码级 Bug（见第 7 节） |

---

## 2. 硬依赖与资源清单

| 资源项 | 详细配置与说明 |
| :--- | :--- |
| **HSE 外部时钟输入引脚** | 固定为 **`P1.0`**，复用宏 **`GPIO1_0_AF_EXTCLKIN`**（`GPIO_MODE_INPUT` + `SchmittTrigger = ENABLE`；调用 `LHL_RCC_ClockConfig` 或 `LHL_RCC_HSEConfig(ENABLE)` 时库函数会自动配置 P1.0） |
| **MCO (`ECLKOUT`) 可选引脚** | 4 个可选复用引脚（需配 `GPIO_MODE_OUTPUT_PP`，高频建议 `GPIO_CURRENT_16mA`）：<br>- `P0.4`：`GPIO0_4_AF_ECLKOUT`（开发板例程默认）<br>- `P1.1`：`GPIO1_1_AF_ECLKOUT`<br>- `P1.3`：`GPIO1_3_AF_ECLKOUT`<br>- `P2.2`：`GPIO2_2_AF_ECLKOUT` |
| **LSE 与备份域依赖** | `LHL_RCC_LSEConfig()` 自动开启 `RCC_APB1ENR_PWREN_Msk`、`RCC_APB1ENR_BKPEN_Msk` 并调用 `PWR_BackupAccessCmd(ENABLE)` |
| **出厂 HSI 校准备份** | `SystemInit()`（`system_lh32m0g3x.c:84`）在进 `main()` 前自动保存 `HSITrimCode = pRCC->CR;`，供 `LHL_RCC_ResetHSI()` 恢复 |
| **工程头文件时钟宏** | 在工程 `lh32m0xx_lhl.h` 中正确定义 `HSE_VALUE`（如 `32000000`）与 `LSE_VALUE`（`32768`）；`HSI_VALUE`（`32000000`）与 `LSI_VALUE`（`32000`）默认在 `lh32m0g3x_lhl_config.h` 定义 |
| **NVIC 中断** | `RCC_IRQn`(5) → `RCC_IRQHandler`（用于 LSI 就绪中断） |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 核心结构体

```c
/* 时钟树配置结构体（LHL_RCC_ClockConfig 入参） */
typedef struct {
    uint32_t SYSCLKSource;     /* RCC_SYSCLK_SRC_HSI_DIV1 / _HSI_DIV2 / _HSE / _LSI / _LSE */
    uint32_t AHBCLKDivider;    /* RCC_SYSCLK_DIV1 / _DIV2 / _DIV4 / _DIV8 / _DIV16 / _DIV64 / _DIV128 / _DIV256 / _DIV512 */
    uint32_t APB1CLKDivider;   /* RCC_HCLK_DIV1 / _DIV2 / _DIV4 / _DIV8 / _DIV16 */
    uint32_t APB2CLKDivider;   /* RCC_HCLK_DIV1 / _DIV2 / _DIV4 / _DIV8 / _DIV16 */
} RCC_ClockInitTypeDef;

/* 时钟树频率回读结构体 */
typedef struct {
    uint32_t SYSCLK_Frequency; /* Hz */
    uint32_t HCLK_Frequency;   /* Hz */
    uint32_t PCLK1_Frequency;  /* Hz */
    uint32_t PCLK2_Frequency;  /* Hz */
} RCC_ClocksTypeDef;

/* 复位源状态结构体（LHL_RCC_GetResetSource 返回值） */
typedef struct {
    FlagStatus PORReset;       /* 上电/掉电复位 */
    FlagStatus PINReset;       /* NRST 引脚复位 */
    FlagStatus SFTReset;       /* 软件复位 (NVIC_SystemReset) */
    FlagStatus IWDGReset;      /* 独立看门狗复位 */
} RCC_ResetSourceTypeDef;
```

### 3.2 关键常量宏速查

| 分类 | 精确宏名 | 说明 |
| :--- | :--- | :--- |
| **`SYSCLKSource` (`ClockConfig`)** | `RCC_SYSCLK_SRC_HSI_DIV1` (`0x0`) / `RCC_SYSCLK_SRC_HSI_DIV2` (`0x4`) | 32MHz HSI / 16MHz (HSI/2) |
| | `RCC_SYSCLK_SRC_HSE` (`0x1`) / `RCC_SYSCLK_SRC_LSI` (`0x2`) / `RCC_SYSCLK_SRC_LSE` (`0x3`) | HSE / LSI / LSE（**注意选 LSE 的源码坑，见 7.1**） |
| **底层单独配源 (`SYSCLKConfig`)** | `RCC_SW_HSI` (`0`) / `RCC_SW_HSE` (`1`) / `RCC_SW_LSI` (`2`) / `RCC_SW_LSE` (`3`) | `LHL_RCC_SYSCLKConfig` 入参 |
| **HSI 预分频 (`HSIConfig`)** | `RCC_HSI_DIV1` (`0`) / `RCC_HSI_DIV2` (`1`) | `LHL_RCC_HSIConfig` 入参 |
| **MCO 输出源 (`MCOConfig`)** | `RCC_MCOSOURCE_LSI`(0) / `SYSCLK`(1) / `HSI`(2) / `HSE`(3) / `LSE`(4) / `PCLK1`(5) / `PCLK2`(6) / `HCLK`(7) / `ADC_OUT_CLK`(8) | 9 路时钟观测源 |
| **RTC 时钟源 (`RTCCLKConfig`)** | `RCC_RTCCLKSource_LSE` / `RCC_RTCCLKSource_LSI` / `RCC_RTCCLKSource_HSE_DIV128` | RTC 计数时钟源 |
| **标志位 (`GetFlag`)** | `RCC_FLAG_LSIRDY` / `RCC_FLAG_PVDRST` / `RCC_FLAG_PINRST` / `RCC_FLAG_PORRST` / `RCC_FLAG_SFTRST` / `RCC_FLAG_IWDGRST` | 查询 `pRCC->CSR` 对应标志 |

### 3.3 有效函数清单

```c
/* 一键配置时钟树（推荐） */
LHL_StatusTypeDef LHL_RCC_ClockConfig(const RCC_ClockInitTypeDef *RCC_Clock_Init, uint32_t timeout);

/* 振荡器与 MCO 控制 */
LHL_StatusTypeDef LHL_RCC_LSEConfig(FunctionalState NewState);   /* 开启时自动等 LSERDY */
LHL_StatusTypeDef LHL_RCC_HSEConfig(FunctionalState NewState);   /* ENABLE: 切 HSE；DISABLE: 切回 HSI */
void              LHL_RCC_HSIConfig(uint32_t RCC_HSI_DIV);
void              LHL_RCC_HSICmd(FunctionalState NewState);
void              LHL_RCC_MCOConfig(uint32_t RCC_MCOSource);

/* 底层分步配置与频率获取（注意：分步修改后须手动调 SystemCoreClockUpdate()） */
void              LHL_RCC_SYSCLKConfig(uint32_t RCC_SYSCLKSource);
void              LHL_RCC_HCLKConfig(uint32_t RCC_SYSCLK);
void              LHL_RCC_PCLK1Config(uint32_t RCC_HCLK);
void              LHL_RCC_PCLK2Config(uint32_t RCC_HCLK);
uint32_t          LHL_RCC_GetHCLKFreq(void);                     /* 返回 SystemCoreClock */
uint32_t          LHL_RCC_GetPCLK1Freq(void);                    /* 基于 SystemCoreClock 计算 */
uint32_t          LHL_RCC_GetPCLK2Freq(void);                    /* 基于 SystemCoreClock 计算 */
uint32_t          LHL_RCC_GetSystemClockFreq(void);              /* 警告：非 HSI 时源有位偏移 Bug！见 7.1 */
void              LHL_RCC_GetClocksFreq(RCC_ClocksTypeDef* RCC_Clocks); /* 警告：非 HSI 时源有位偏移 Bug！见 7.1 */

/* 外设时钟门控与软件复位（注意：无 LHL_ 前缀！） */
void              RCC_AHBPeriphClockCmd(uint32_t RCC_AHBPeriph, FunctionalState NewState);
void              RCC_APB1PeriphClockCmd(uint32_t RCC_APB1Periph, FunctionalState NewState);
void              RCC_APB2PeriphClockCmd(uint32_t RCC_APB2Periph, FunctionalState NewState);
void              RCC_APB1PeriphResetCmd(uint32_t RCC_APB1Periph, FunctionalState NewState);
void              RCC_APB2PeriphResetCmd(uint32_t RCC_APB2Periph, FunctionalState NewState);
void              RCC_RTCCLKConfig(uint32_t RCC_RTCCLKSource);
void              RCC_RTCCLKCmd(FunctionalState NewState);

/* 复位源、标志与中断 */
RCC_ResetSourceTypeDef LHL_RCC_GetResetSource(void);             /* 读完自动写 RMVF 清空所有复位标志 */
FlagStatus        LHL_RCC_GetFlag(uint32_t RCC_FLAG);
void              LHL_RCC_ClearFlag(void);
void              LHL_RCC_ITConfig(uint8_t RCC_IT, FunctionalState NewState); /* 警告：uint8_t 截断 Bug！见 7.1 */
ITStatus          LHL_RCC_GetPending(uint32_t RCC_IT);
void              LHL_RCC_ClearPending(uint32_t RCC_IT);

/* HSI 校准与寄存器解锁 */
void              LHL_RCC_ResetHSI(void);
void              LHL_RCC_CalibrateHSI(uint32_t Measured_Frequency, uint32_t Target_Frequency); /* 警告：禁传 32MHz！见 7.1 */
void              LHL_RCC_Unlock(void);
void              LHL_RCC_Lock(void);
```

> **禁用符号警告**：
> 1. **`LHL_RCC_DeInit()`**（`.h:158`）和 **`RCC_BackupResetCmd()`**（`.h:187`）在 `lh32m0g3x_rcc.h` 中有声明但在 `.c` 中**完全未实现**，**禁止调用**（会导致链接报错 `Undefined symbol`）！
> 2. **`LHL_RCC_ITConfig()`** 第一个参数为 `uint8_t`，传入 `RCC_CIR_LSIRDYIE_Msk (0x100)` 会被截断为 `0` 而完全失效，请改用直接寄存器操作 `pRCC->CIR |= RCC_CIR_LSIRDYIE_Msk;`。

---

## 4. 标准初始化流水线

```text
1. [开机首查复位源] (可选) 先查 LHL_RCC_GetFlag(RCC_FLAG_PVDRST)，再调 LHL_RCC_GetResetSource() 缓存
2. 填充 RCC_ClockInitTypeDef 并调用 LHL_RCC_ClockConfig(&clkInit, LHL_NRM_TIMEOUT)
   ├─ 自动配置 HSIDIV2 / SW / HPRE / PPRE1 / PPRE2
   └─ 自动调用 SystemCoreClockUpdate() 更新 SystemCoreClock 与 CoreClockShift
3. 若工程启用了 SysTick：必须在切时钟后调用 LHL_SysTick_Init() 或 LHL_SetTickReload(SystemCoreClock)
4. 按需扩展：
   ├─ [外部低速晶振] LHL_RCC_LSEConfig(ENABLE)（阻塞等 LSERDY，需检查 LHL_OK）
   ├─ [时钟观测 MCO] LHL_GPIO_Init(P0.4 -> GPIO0_4_AF_ECLKOUT) -> LHL_RCC_MCOConfig(RCC_MCOSOURCE_xxx)
   └─ [HSI 自动校准] LSE + LPTIM2 + XLINK + TIM1(IC) 测频 -> LHL_RCC_CalibrateHSI(measHz, 16000000)
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：标准内部时钟树配置（4MHz 省电 / 8MHz 均衡 / 32MHz 全速）

```c
/* 模式选择：4MHz (HSI/2/4)、8MHz (HSI/2/2)、16MHz (HSI/2/1)、32MHz (HSI/1/1) */
LHL_StatusTypeDef RCC_HSI_Config(uint32_t sysSrc, uint32_t ahbDiv)
{
    RCC_ClockInitTypeDef Clock_InitStructure;

    Clock_InitStructure.SYSCLKSource   = sysSrc;        /* 如 RCC_SYSCLK_SRC_HSI_DIV2 */
    Clock_InitStructure.AHBCLKDivider  = ahbDiv;        /* 如 RCC_SYSCLK_DIV4 -> 4MHz */
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;

    return LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT);
}
```

### 5.2：外部 HSE 切换 + MCO (P0.4) 实时示波器验证

```c
/* 前提：外部 1MHz~32MHz 50%占空比时钟已稳定接入 P1.0，且 lh32m0xx_lhl.h 中 HSE_VALUE 已匹配 */
void RCC_HSE_WithMCO_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    GPIO_InitTypeDef     GPIO_InitStructure;

    Clock_InitStructure.SYSCLKSource   = RCC_SYSCLK_SRC_HSE;
    Clock_InitStructure.AHBCLKDivider  = RCC_SYSCLK_DIV1;
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while (1) {} /* 外部时钟未就绪或丢失 */
    }

    /* 配置 P0.4 为 MCO 输出（高频建议 16mA 驱动） */
    GPIO_InitStructure.Pin            = GPIO_PIN_4;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_16mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIO0_4_AF_ECLKOUT;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    LHL_RCC_MCOConfig(RCC_MCOSOURCE_HCLK);
}
```

### 5.3：上电完整复位源诊断（含 `PVDRST`）

```c
typedef struct {
    RCC_ResetSourceTypeDef base;
    FlagStatus             pvdReset;
} App_ResetDiag_t;

App_ResetDiag_t RCC_DiagnoseResetSource(void)
{
    App_ResetDiag_t diag;

    /* 必须在 LHL_RCC_GetResetSource() 清空标志前先读 PVDRST！ */
    diag.pvdReset = LHL_RCC_GetFlag(RCC_FLAG_PVDRST);
    diag.base     = LHL_RCC_GetResetSource(); /* 内部自动写 RMVF 清除所有复位标志 */
    return diag;
}
```

### 5.4：基于 LSE 的 HSI 精密校准（16MHz `HSI_DIV2` 模式安全防溢出写法）

```c
/* 前提：系统时钟配为 HSI_DIV2=16MHz, HCLK=4MHz (AHB DIV4), PCLK2=4MHz */
/* 原理：LPTIM2(LSE=32768Hz, DIV1, Period=128-1 -> 周期 128/32768 s) 经 XLINK0 触发 TIM1(4MHz, IC1)
 * 捕获值 uICValue 对应 4MHz 时钟数，换算 SYSCLK(HSI/2) = uICValue * 4 * (32768 / 128) = uICValue * 1024 Hz */
void RCC_CalibrateHSI_ByLSE_Setup(void)
{
    LPTIM_InitTypeDef LPTIM_InitStructure;
    XLINK_InitTypeDef XLINK_InitStructure;
    TIM_InitTypeDef   TIM_InitStructure;
    TIM_SMInitTypeDef TIM_SMInitStructure;
    TIM_ICInitTypeDef TIM_ICInitStructure;

    if (LHL_RCC_LSEConfig(ENABLE) != LHL_OK) { while (1) {} }

    LHL_LPTIM_DeInit(pLPTIM2);
    LPTIM_InitStructure.Mode        = LPTIM_MODE_TIMER_COUNTER;
    LPTIM_InitStructure.Clock       = LPTIM_CLOCKSOURCE_LSE;
    LPTIM_InitStructure.Prescaler   = LPTIM_PRESCALER_DIV1;
    LPTIM_InitStructure.FreeRunning = DISABLE;
    LHL_LPTIM_Init(pLPTIM2, &LPTIM_InitStructure);

    XLINK_InitStructure.XLink_0_Input  = XLINK0_INPUT_LPTIM2_INT;
    XLINK_InitStructure.XLink_0_Output = XLINK0_OUTPUT_TIM1_ITR0;
    LHL_XLINK_Init(&XLINK_InitStructure);

    TIM_InitStructure.Period            = 0xFFFFU;
    TIM_InitStructure.Prescaler         = 0U;
    TIM_InitStructure.ClockDivision     = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode       = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);

    TIM_SMInitStructure.SlaveMode       = TIM_SLAVEMODE_TRIGGER;
    TIM_SMInitStructure.TriggerSource   = TIM_TS_ITR0;
    TIM_SMInitStructure.MasterSlaveSync = DISABLE;
    LHL_TIM_SMInit(pTIM1, &TIM_SMInitStructure);

    TIM_ICInitStructure.ICPolarity  = TIM_ICPOLARITY_RISING;
    TIM_ICInitStructure.ICSelection = TIM_ICSELECTION_TRC;
    TIM_ICInitStructure.ICPrescaler = TIM_ICPSC_DIV1;
    TIM_ICInitStructure.ICFilter    = 0U;
    LHL_TIM_IC_Init(pTIM1, &TIM_ICInitStructure, TIM_CHANNEL_1);
    LHL_TIM_SetOnePulseMode(pTIM1, ENABLE);

    LHL_TIM_ITConfig(pTIM1, TIM_IT_CC1, ENABLE);
    NVIC_EnableIRQ(TIM1_IRQn);
}
/* 触发测量：LHL_LPTIM_Start(pLPTIM2, 128U - 1U);
 * 在 TIM1_IRQHandler 中若 uICValue > 1 则 LHL_LPTIM_Stop(pLPTIM2);
 * 主循环执行校准：LHL_RCC_CalibrateHSI(uICValue * 1024UL, 16000000UL); (切勿传 32000000UL!)
 */
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接 / 协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **RCC → UART / SPI / I2C / TIM** | 全部通信与定时外设 | 串口/定时器波特率与分频均动态查询 `LHL_RCC_GetPCLK1Freq()` / `GetPCLK2Freq()` / `SystemCoreClock` | **任何动态切频后**，必须重新初始化或重设波特率（如 `LHL_UART_SetBaudrate()`），并更新 SysTick |
| **RCC + SysTick (`LHL_Delay`)** | `SysTick` | `LHL_Delay_uS()` 依赖 `CoreClockShift`（由 `SystemCoreClockUpdate()` 自动维护）；`LHL_Delay()` 依赖 SysTick 重载值 | `LHL_RCC_ClockConfig()` 注释掉了 `LHL_SetTickReload()`，切频后若使用 `LHL_Delay()` 必须手动调 `LHL_SetTickReload(SystemCoreClock)` |
| **RCC + RTC / LPTIM** | `RTC` / `LPTIM1` / `LPTIM2` | `LHL_RCC_LSEConfig(ENABLE)` 开启 32.768kHz 外部晶振后，通过 `RCC_RTCCLKConfig(RCC_RTCCLKSource_LSE)` 或 LPTIM 时钟源选择供低功耗精准计时 | 切换 RTC 时钟源前需保证备份域写保护已解锁 (`PWR_BackupAccessCmd(ENABLE)`) |
| **RCC + XLINK + TIM1** | `LPTIM2` + `XLINK` + `TIM1` | 硬件捕获 LSE 门控周期，零误差测量 HSI 实际频率并回写 `CAL/TRIM` | 仅在目标频率 ≤ 16MHz 时直接调 `LHL_RCC_CalibrateHSI()`，避开 32MHz 乘法溢出 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **`LHL_RCC_GetSystemClockFreq()` 与 `LHL_RCC_GetClocksFreq()` 存在严重右移遗漏 Bug**：`lh32m0g3x_rcc.c:127` 与 `215` 行写了 `switch (pRCC->CFGR & RCC_CFGR_SWS_Msk)`，**遗漏了 `>> RCC_CFGR_SWS_Pos` (`2`)**！当系统时钟切换到 HSE (`0x04`)、LSI (`0x08`) 或 LSE (`0x0C`) 时，全部会掉进 `default` 分支返回 `HSI_VALUE / 2` (16MHz)，且 `LHL_RCC_GetClocksFreq()` 末尾还会把算错的值**反写覆盖 `SystemCoreClock`**！正确做法：切时钟后信赖 `SystemCoreClockUpdate()`（`system_lh32m0g3x.c:34` 实现正确），通过 `LHL_RCC_GetHCLKFreq()` / `GetPCLK1Freq()` / `GetPCLK2Freq()` 读取。
2. **`LHL_RCC_CalibrateHSI()` 传入 `32000000` 会发生 `uint32_t` 乘法溢出**：`lh32m0g3x_rcc.c:862` 计算 `uint32_t uCalStep = HSI_CAL_STEP * Target_Frequency / 4000;`（`HSI_CAL_STEP = 135`）。若 `Target_Frequency = 32000000`，`135 * 32,000,000 = 4,320,000,000 > UINT32_MAX (4,294,967,295)`，结果回绕出错！校准时必须先用 `HSI_DIV2`（16MHz）或将测得频率与目标频率同比例缩放到 ≤ 16MHz（如 16000000）再调用。
3. **`LHL_RCC_ClockConfig()` 选择 `RCC_SYSCLK_SRC_LSE` 会误改 `P1.0`**：`lh32m0g3x_rcc.c:41` 使用了按位与 `if (RCC_Clock_Init->SYSCLKSource & RCC_SYSCLK_SRC_HSE)`，因 `RCC_SYSCLK_SRC_HSE = 0x1` 且 `RCC_SYSCLK_SRC_LSE = 0x3`，切到 LSE 时也会误把 `P1.0` 初始化成 `EXTCLKIN`！若切 LSE 且 `P1.0` 正用作他途，请改用底层 `LHL_RCC_SYSCLKConfig(RCC_SW_LSE)` + 等 `SWS` + `SystemCoreClockUpdate()`。
4. **`LHL_RCC_ITConfig(uint8_t RCC_IT, ...)` 参数截断导致完全失效**：`RCC_CIR_LSIRDYIE_Msk = 0x100` 超出 `uint8_t` 范围（0~255），传入后变为 `0`；请直接操作 `pRCC->CIR |= RCC_CIR_LSIRDYIE_Msk;`。
5. **未实现断链函数**：`LHL_RCC_DeInit()` 和 `RCC_BackupResetCmd()` 仅在 `.h` 中声明，`.c` 中无定义，严禁调用。
6. **`LHL_RCC_ClockConfig()` 未同步重载 SysTick**：`lh32m0g3x_rcc.c:91` 注释了 `LHL_SetTickReload(SystemCoreClock)`；动态调频后请主动调用 `LHL_SetTickReload(SystemCoreClock)`。
7. **`LHL_RCC_GetResetSource()` 读一次即清空标志且漏了 `PVDRST`**：第二次调用会全返回 `RESET`；且查欠压复位须在调用前先查 `LHL_RCC_GetFlag(RCC_FLAG_PVDRST)`。
8. **Crossbar 宏名官方拼写为 `CORSSBAR`**：`RCC_APB2ENR_CORSSBAREN_Msk` 与 `RCC_APB2RSTR_CORSSBARRST_Msk` 在设备头文件 `lh32m0g3x.h` 中确实拼成 `CORSSBAR`，切勿凭直觉写成 `CROSSBAR` 导致编译失败。
9. **AHB 分频表缺少 `DIV32`**：合法值只有 `1/2/4/8/16/64/128/256/512`，无 `RCC_SYSCLK_DIV32`。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `RCC_HSE` | 外部时钟 HSE 启动与按键动态切 HSE/HSI | `LHL_RCC_HSEConfig()` 与 `P1.0` 外部时钟约束 |
| `RCC_LSE` | 外部 32.768kHz 晶振启停 + MCO 输出 | `LHL_RCC_LSEConfig()` 与备份域依赖 |
| `RCC_MCO` | P0.4 循环输出全部 9 路时钟源 | `GPIO0_4_AF_ECLKOUT` 与 `LHL_RCC_MCOConfig()` |
| `RCC_Reset_Source` | 识别上电 / NRST / 软复位 / IWDG 复位源 | `LHL_RCC_GetResetSource()` + `NVIC_SystemReset()` |
| `RCC_HSI_Calibration` | **LSE + LPTIM2 + XLINK + TIM1 自动校准 HSI** | 完整频率捕获与 `LHL_RCC_CalibrateHSI(uFreq, 16000000)` 示例 |
