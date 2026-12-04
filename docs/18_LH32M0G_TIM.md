# TIM 驱动参考（通用定时器 TIM1 / TIM2 / PWM / 输入捕获 / 输出比较 / 从模式与互联）

> **说明**：覆盖 `lh32m0g3x_timer.h/.c` 的有效 API、7 种核心工作模式（时基中断、PWM、输入捕获、输出比较、单脉冲、门控、触发）、TRGO 与 XLINK/DMA 互联及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_timer.h`、`lib/lh32m0g3x_timer.c`、`lh32m0g3x_dmamux.h`、`lh32m0g3x_xlink.h` 及 `TIM_*` 全套 7 个例程与 `PWM_P05`。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 2 个独立 16-bit 通用定时器：**`pTIM1`**（APB2 / `PCLK2`）、**`pTIM2`**（APB1 / `PCLK1`），各自具备 **2 个独立捕获/比较通道（`TIM_CHANNEL_1`、`TIM_CHANNEL_2`）** |
| **计数与预分频** | 16-bit 预分频器（`PSC`，实际分频 `PSC + 1`）+ 16-bit 计数器（`CNT`）+ 16-bit 自动重载（`ARR`，支持 `ARPE` 影子预装载）；支持向上、向下及 3 种中央对齐计数模式 |
| **7 大核心模式** | ① 周期时基中断（Update）；② 2 通道独立 PWM 输出（PWM1 / PWM2，极性与预装载可配）；③ 输入捕获（上升/下降/双边沿、4 档预分频、0~15 数字滤波）；④ 输出比较（Timing / Active / Inactive / Toggle / Forced）；⑤ 单脉冲模式（`OPM`，一次 UEV 后自动清 `CEN` 停止）；⑥ 门控从模式（`GATED`，外部电平门控计数）；⑦ 触发从模式（`TRIGGER`，外部信号启动计数并可并发输入捕获） |
| **主从与片上互联** | 支持 `TRGO` 主输出触发（Reset/Enable/Update/OC1/OC1REF/OC2REF）接入 **XLINK** 触发 ADC/DAC 或另一定时器；支持 `UPDATE`/`CC1`/`CC2`/`TRIGGER` 触发 **DMA**（含 Burst 传输） |
| **能力边界** | ① **不支持 DeepSleep 低功耗唤醒**（APB 时钟在 DeepSleep 关闭，休眠定时请选 `LPTIM` 或 `RTC`）；② 每个定时器仅有 **CH1/CH2 两路**（无 CH3/CH4，无互补死区输出库接口）；③ `DMAMUX` 中 `TIM1` 仅支持 `CH1`/`CH2` 请求（无 `TIM1_UP` 枚举），`TIM2` 支持 `CH1`/`CH2`/`UP` 请求；④ **存在多处 LHL 源码 Bug**（见第 3 节与 7.1 节，尤其是 `LHL_TIM_OC_Init` 写 CH2、`LHL_TIM_SetInputTrigger` 漏移位） |

---

## 2. 硬依赖与资源清单

| 资源项 | `pTIM1` | `pTIM2` |
| :--- | :--- | :--- |
| **总线与时钟** | **APB2 / `PCLK2`**（`LHL_TIM_Init` 自动开启 `RCC_APB2ENR_TIM1EN_Msk`） | **APB1 / `PCLK1`**（`LHL_TIM_Init` 自动开启 `RCC_APB1ENR_TIM2EN_Msk`） |
| **通道引脚复用（CH1 / CH2）** | `CH1`：`P0.5`（`GPIO0_5_AF_TIM1_CH1`, AF5）或 `P1.2`（`GPIO1_2_AF_TIM1_CH1`, AF1）<br>`CH2`：`P1.3`（`GPIO1_3_AF_TIM1_CH2`, AF1，注意部分小封装可能未引出） | `CH1`：`P1.4`（`GPIO1_4_AF_TIM2_CH1`, AF1）<br>`CH2`：`P1.5`（`GPIO1_5_AF_TIM2_CH2`, AF1） |
| **外部触发引脚（ETR）** | `P1.0`（`GPIO1_0_AF_TIM1_ETR`, AF1） | `P1.1`（`GPIO1_1_AF_TIM2_ETR`, AF1） |
| **GPIO 模式约定** | PWM / OC 输出：`GPIO_MODE_OUTPUT_PP` + 高驱动（如 `16mA`）；IC / ETR 输入：`GPIO_MODE_INPUT` + `SchmittTrigger = ENABLE` | 同左 |
| **NVIC 中断号与 ISR** | **`TIM1_IRQn`** (27) → **`TIM1_IRQHandler`** | **`TIM2_IRQn`** (28) → **`TIM2_IRQHandler`** |
| **DMAMUX 请求源** | `REQUEST_SOURCE_TIM1_CH1` (1)<br>`REQUEST_SOURCE_TIM1_CH2` (2) | `REQUEST_SOURCE_TIM2_CH1` (9)<br>`REQUEST_SOURCE_TIM2_CH2` (10)<br>`REQUEST_SOURCE_TIM2_UP` (13) |
| **XLINK 互联端口** | 输入源：`XLINK0/1_INPUT_TIM1_TRGO`、`XLINK0/1_INPUT_TIM1_INT`<br>输出至 TIM：`XLINK0_OUTPUT_TIM1_ITR0` | 输入源：`XLINK0/1_INPUT_TIM2_TRGO`、`XLINK0/1_INPUT_TIM2_INT`<br>输出至 TIM：`XLINK0_OUTPUT_TIM2_ITR0` |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 核心初始化结构体

```c
/* 1. 时基初始化 */
typedef struct {
    uint16_t          Prescaler;         /* 0~65535，CK_CNT = PCLKx / (Prescaler + 1) */
    uint16_t          Period;            /* ARR 值 0~65535，定时周期 = (Period + 1) / CK_CNT */
    TIM_COUNTERMODE_t CounterMode;       /* TIM_COUNTERMODE_UP / _DOWN / _CENTERALIGNED1~3 */
    FunctionalState   AutoReloadPreload; /* ENABLE: 开启 ARR 预装载(推荐)；DISABLE: 立即生效 */
    TIM_CKD_DIV_t     ClockDivision;     /* 数字滤波采样分频：TIM_CKD_DIV1 / _DIV2 / _DIV4 */
} TIM_InitTypeDef;

/* 2. PWM 通道初始化 */
typedef struct {
    TIM_PWMMODE_t     PWMMode;      /* TIM_PWMMODE_PWM1 / TIM_PWMMODE_PWM2 */
    TIM_PWMPOLARITY_t PWMPolarity;  /* TIM_PWMPOLARITY_ACTIVE_HIGH / _ACTIVE_LOW */
    FunctionalState   PWMFastMode;  /* ENABLE / DISABLE */
    FunctionalState   PWMPreload;   /* ENABLE: CCR 预装载(推荐)；DISABLE: 立即更新 */
    uint16_t          Pulse;        /* 原始 CCR 比较值（非百分比！） */
} TIM_PWMInitTypeDef;

/* 3. 输出比较初始化 */
typedef struct {
    TIM_OCMODE_t      OCMode;       /* TIMING / ACTIVE / INACTIVE / TOGGLE / FORCED_INACTIVE / FORCED_ACTIVE */
    TIM_OCPOLARITY_t  OCPolarity;   /* TIM_OCPOLARITY_ACTIVE_HIGH / _ACTIVE_LOW */
    FunctionalState   OCPinState;   /* ENABLE / DISABLE（控制 CCxE） */
    FunctionalState   OCPreload;    /* ENABLE / DISABLE（控制 OCxPE） */
    uint16_t          Pulse;        /* 警告：CH2 在 LHL_TIM_OC_Init 中有 Bug，见 7.1！ */
} TIM_OCInitTypeDef;

/* 4. 输入捕获初始化 */
typedef struct {
    uint16_t          ICFilter;     /* 0x0 ~ 0xF 数字滤波参数 */
    TIM_ICPRESCALER_t ICPrescaler;  /* TIM_ICPSC_DIV1 / _DIV2 / _DIV4 / _DIV8 */
    TIM_ICPOLARITY_t  ICPolarity;   /* TIM_ICPOLARITY_RISING / _FALLING / _BOTHEDGE */
    TIM_ICSELECTION_t ICSelection;  /* DIRECTTI / INDIRECTTI / TRC */
    uint8_t           Reserved;
} TIM_ICInitTypeDef;

/* 5. 从模式与 ETR 外部触发初始化 */
typedef struct {
    TIM_SLAVEMODE_t   SlaveMode;       /* DISABLED / ENCODER1~3 / RESET / GATED / TRIGGER / EXTERNAL1 */
    TIM_TS_t          TriggerSource;   /* ITR0~3 / TI1F_ED / TI1FP1 / TI2FP2 / ETRF */
    FunctionalState   MasterSlaveSync; /* ENABLE / DISABLE（SMCR[MSM]） */
    TIM_ETPOL_t       ETRPolarity;     /* 仅 ETRF 有效：TIM_ETR_POLARITY_NONINVERTED / _INVERTED */
    TIM_ETPSC_t       ETRPrescaler;    /* 仅 ETRF 有效：TIM_ETR_PRESCALER_DISABLE / _DIV2 / _DIV4 / _DIV8 */
    TIM_ETF_t         ETRFilter;       /* 仅 ETRF 有效：TIM_ETF_DISABLE ~ TIM_ETF_FDTS_D32_N8 */
} TIM_SMInitTypeDef;
```

### 3.2 中断源、标志、TRGO 与 DMA 源速查

| 分类 | 精确宏/枚举 | 说明 |
| :--- | :--- | :--- |
| **通道标识（`TIM_CHANNEL_t`）** | `TIM_CHANNEL_1` (`0x0000`)、`TIM_CHANNEL_2` (`0x0004`) | 仅 2 路通道 |
| **中断源（`ITConfig` / `GetPending` / `ClearPending`）** | `TIM_IT_UPDATE` (`0x0001`)、`TIM_IT_CC1` (`0x0002`)、`TIM_IT_CC2` (`0x0004`)、`TIM_IT_TRIGGER` (`0x0040`) | 可按位或组合传入 `LHL_TIM_ITConfig()` |
| **状态标志（`GetFlag` / `ClearFlag`）** | `TIM_FLAG_UIF`、`TIM_FLAG_CC1IF`、`TIM_FLAG_CC2IF`、`TIM_FLAG_TIF`、`TIM_FLAG_CC1OF`、`TIM_FLAG_CC2OF` | 含输入捕获溢出标志 `CC1OF`/`CC2OF` |
| **软件事件（`TIM_EVENTSOURCE_t`）** | `TIM_EVENTSRC_UPDATE`、`TIM_EVENTSRC_CC1`、`TIM_EVENTSRC_CC2`、`TIM_EVENTSRC_TRIGGER` | 用于 `LHL_TIM_GenerateEvent()` |
| **TRGO 主触发源（`TIM_TRGOSOURCE_t`）** | `TIM_TRGOSOURCE_RESET` / `ENABLE` / `UPDATE` / `OC1` / `OC1REF` / `OC2REF` | 用于 `LHL_TIM_SetOutputTrigger()` |
| **DMA 请求使能（`TIM_DMASOURCE_t`）** | `TIM_DMA_UPDATE` (`0x0100`)、`TIM_DMA_CC1` (`0x0200`)、`TIM_DMA_CC2` (`0x0400`)、`TIM_DMA_TRIGGER` (`0x4000`) | 用于 `LHL_TIM_DMACmd()` |

### 3.3 有效函数清单

```c
/* 复位、时基与启停 */
void              LHL_TIM_DeInit(TIM_TypeDef* TIMx);
void              LHL_TIM_Init(TIM_TypeDef* TIMx, TIM_InitTypeDef* TIM_InitStruct);
void              LHL_TIM_Start(TIM_TypeDef* TIMx);
void              LHL_TIM_Stop(TIM_TypeDef* TIMx);

/* 中断与标志 */
void              LHL_TIM_ITConfig(TIM_TypeDef* TIMx, uint16_t TIM_ITs, FunctionalState NewState);
ITStatus          LHL_TIM_GetPending(TIM_TypeDef* TIMx, uint16_t TIM_IT);
void              LHL_TIM_ClearPending(TIM_TypeDef* TIMx, uint16_t TIM_IT);
FlagStatus        LHL_TIM_GetFlag(TIM_TypeDef* TIMx, TIM_FLAG_t TIM_FLAG);
void              LHL_TIM_ClearFlag(TIM_TypeDef* TIMx, TIM_FLAG_t TIM_FLAG);

/* PWM 与输出比较 */
void              LHL_TIM_PWM_Init(TIM_TypeDef* TIMx, TIM_PWMInitTypeDef* TIM_PWMInitStruct, TIM_CHANNEL_t TIM_CHx);
void              LHL_TIM_PWM_SetDutyCycle(TIM_TypeDef* TIMx, uint16_t DutyCyle, TIM_CHANNEL_t TIM_CHx);
void              LHL_TIM_OC_Init(TIM_TypeDef* TIMx, TIM_OCInitTypeDef* TIM_OCInitStruct, TIM_CHANNEL_t TIM_CHx); /* CH2 Bug 见 7.1 */
void              LHL_TIM_OC_Cmd(TIM_TypeDef* TIMx, TIM_CHANNEL_t TIM_CHx, FunctionalState NewState);
void              LHL_TIM_OC_SetCompare(TIM_TypeDef* TIMx, TIM_CHANNEL_t TIM_CHx, uint16_t Compare);
void              LHL_TIM_OC_Stop(TIM_TypeDef* TIMx, TIM_CHANNEL_t TIM_CHx); /* 警告：会停掉整个 CEN！ */

/* 输入捕获 */
void              LHL_TIM_IC_Init(TIM_TypeDef* TIMx, TIM_ICInitTypeDef* TIM_ICInitStruct, TIM_CHANNEL_t TIM_CHx);
void              LHL_TIM_IC_Cmd(TIM_TypeDef* TIMx, TIM_CHANNEL_t TIM_CHx, FunctionalState NewState);
void              LHL_TIM_IC_SetPrescaler(TIM_TypeDef* TIMx, TIM_ICPRESCALER_t TIM_ICPSC, TIM_CHANNEL_t TIM_CHx);
void              LHL_TIM_IC_Stop(TIM_TypeDef* TIMx, TIM_CHANNEL_t TIM_CHx); /* 警告：会停掉整个 CEN！ */
uint16_t          LHL_TIM_IC_GetCapture(TIM_TypeDef* TIMx, TIM_CHANNEL_t TIM_CHx);

/* 从模式、主输出、单脉冲与动态调参 */
LHL_StatusTypeDef LHL_TIM_SMInit(TIM_TypeDef* TIMx, TIM_SMInitTypeDef *smInit); /* 推荐用此函数配触发源 */
void              LHL_TIM_SetSlaveMode(TIM_TypeDef* TIMx, TIM_SLAVEMODE_t TIM_SlaveMode);
void              LHL_TIM_SetInputTrigger(TIM_TypeDef* TIMx, TIM_TS_t TIM_InputTriggerSource); /* 严重 Bug，禁止调用！ */
void              LHL_TIM_SetOutputTrigger(TIM_TypeDef* TIMx, TIM_TRGOSOURCE_t TIM_TRGOSource);
void              LHL_TIM_SetMasterSlaveMode(TIM_TypeDef* TIMx, FunctionalState NewState);
void              LHL_TIM_SetOnePulseMode(TIM_TypeDef* TIMx, FunctionalState NewState);
void              LHL_TIM_GenerateEvent(TIM_TypeDef* TIMx, TIM_EVENTSOURCE_t TIM_EventSource);
void              LHL_TIM_SetAutoreload(TIM_TypeDef* TIMx, uint16_t Autoreload);
void              LHL_TIM_SetPrescaler(TIM_TypeDef* TIMx, uint16_t Prescaler); /* 需 GenerateEvent(UPDATE) 才立即生效 */
void              LHL_TIM_SetCounter(TIM_TypeDef* TIMx, uint16_t Counter);
void              LHL_TIM_SetCounterMode(TIM_TypeDef* TIMx, TIM_COUNTERMODE_t TIM_CounterMode);
void              LHL_TIM_SetClockDivision(TIM_TypeDef* TIMx, TIM_CKD_DIV_t TIM_CKD);
void              LHL_TIM_SetARRPreload(TIM_TypeDef* TIMx, FunctionalState NewState);
void              LHL_TIM_SetUpdateEvent(TIM_TypeDef* TIMx, FunctionalState NewState); /* 极性陷阱：ENABLE=禁止更新！ */
void              LHL_TIM_SetUpdateRequest(TIM_TypeDef* TIMx, TIM_UPDATESOURCE_t TIM_UpdateSource);
uint16_t          LHL_TIM_GetCounter(TIM_TypeDef* TIMx);
uint16_t          LHL_TIM_GetPrescaler(TIM_TypeDef* TIMx);

/* DMA 控制 */
void              LHL_TIM_DMACmd(TIM_TypeDef* TIMx, uint16_t TIM_DMASource, FunctionalState NewState);
void              LHL_TIM_SetCCDMA(TIM_TypeDef* TIMx, FunctionalState NewState);
void              LHL_TIM_DMAConfig(TIM_TypeDef* TIMx, TIM_DMABASE_t TIM_DMABase, TIM_DMABURSTLENGTH_t TIM_DMABurstLength);
```

> **禁用符号与源码 Bug 警告（极重要！）**：
> 1. **`LHL_TIM_SetInputTrigger()` 存在严重移位 Bug**（`lh32m0g3x_timer.c` 第 1074 行直接 `tmpsmcr |= TIM_InputTriggerSource;`，漏写 `<< TIMER_TIMX_SMCR_TS_Pos`，把触发源写进了 `SMS` 位！），**严禁调用**，请一律改用 `LHL_TIM_SMInit()`！
> 2. **`LHL_TIM_OC_Init()` 对 `TIM_CHANNEL_2` 有硬编码 Bug**（`lh32m0g3x_timer.c` 第 332 行固定写 `TIMx->CCR1 = Pulse`，未写 `CCR2`！），配置 CH2 后务必补调 `LHL_TIM_OC_SetCompare(TIMx, TIM_CHANNEL_2, pulse)`（并注意不要先配 CH1 再被 CH2 覆盖 `CCR1`）。
> 3. **已注释/未实现符号**：`LHL_TIM_IC_Start()`、`LHL_TIM_OC_Start()`、`TIM_SLAVEMODE_EXTERNAL2`、`TIM_PWMIConfig()`、`TIM_EncoderInterfaceConfig()`、`TIM_ETRClockMode1/2Config()` 均在源码中被注释，**不可调用**。

---

## 4. 标准初始化流水线

```text
1. SystemClock_Config()                           // 确定 PCLK2(TIM1) 或 PCLK1(TIM2) 频率
2. [需引脚输入/输出时] LHL_GPIO_Init() 配 CH1/CH2/ETR 复用引脚
3. LHL_TIM_Init(pTIMx, &timInit)                  // 自动开 RCC 时钟、配 PSC/ARR/CR1、发 UG 装载并清 SR=0
4. 按工作模式分支（必须在开 ITConfig 之前完成通道 Init，避免软件 UG 误触发中断）：
   ├─ [模式 1: 时基中断]   LHL_TIM_ITConfig(pTIMx, TIM_IT_UPDATE, ENABLE) -> NVIC -> LHL_TIM_Start(pTIMx)
   ├─ [模式 2: PWM 输出]   LHL_TIM_PWM_Init(pTIMx, &pwmInit, ch) -> LHL_TIM_Start(pTIMx) -> 运行期 LHL_TIM_PWM_SetDutyCycle()
   ├─ [模式 3: 输入捕获]   LHL_TIM_IC_Init(pTIMx, &icInit, ch) -> ITConfig(TIM_IT_CCx) -> NVIC -> LHL_TIM_Start(pTIMx)
   ├─ [模式 4: 输出比较]   LHL_TIM_OC_Init(pTIMx, &ocInit, ch) -> [CH2 补 SetCompare] -> ITConfig(CCx|UPDATE) -> NVIC -> Start
   ├─ [模式 5: 单脉冲 OPM] LHL_TIM_PWM_Init(...) -> LHL_TIM_SetOnePulseMode(pTIMx, ENABLE) -> [可选 ITConfig(UPDATE)] -> 每次 Start 输出 1 脉冲
   ├─ [模式 6: 门控 GATED] LHL_TIM_SMInit(GATED + ETRF) -> LHL_TIM_Start(pTIMx) -> ClearFlag(TIF) -> ITConfig(TIM_IT_TRIGGER)
   ├─ [模式 7: 触发 TRIGGER] LHL_TIM_SMInit(TRIGGER + TI1FP1/ETRF) -> [IC_Init] -> [可选 OPM] -> ITConfig(CC1|UPDATE)（无需调 Start，由硬件边沿启动）
   └─ [模式 8: TRGO/DMA]   LHL_TIM_SetOutputTrigger(pTIMx, TRGO) + LHL_XLINK_Init()，或 LHL_TIM_DMACmd() + DMAMUX/DMA
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：周期时基中断（`TIM1` 1ms 节拍，自动适配 `PCLK2`）

```c
__RW uint32_t g_tim1MsTicks = 0;

void TIM1_Timebase_Config(void)
{
    TIM_InitTypeDef TIM_InitStructure;
    uint32_t pclk2 = LHL_RCC_GetPCLK2Freq();

    /* 分频至 10kHz 计数，Period = 10 - 1 -> 1ms 周期 */
    TIM_InitStructure.Prescaler         = (uint16_t)(pclk2 / 10000UL - 1UL);
    TIM_InitStructure.Period            = 10U - 1U;
    TIM_InitStructure.ClockDivision     = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode       = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);

    LHL_TIM_ITConfig(pTIM1, TIM_IT_UPDATE, ENABLE);
    NVIC_SetPriority(TIM1_IRQn, 1);
    NVIC_EnableIRQ(TIM1_IRQn);

    LHL_TIM_Start(pTIM1);
}

/* 放入 lh32m0xx_it.c */
void TIM1_IRQHandler(void)
{
    if (LHL_TIM_GetPending(pTIM1, TIM_IT_UPDATE) == SET)
    {
        LHL_TIM_ClearPending(pTIM1, TIM_IT_UPDATE);
        g_tim1MsTicks++;
    }
}
```

### 5.2：高精度 PWM 输出与动态调占空比（`P0.5` = `TIM1_CH1`，10kHz）

```c
void TIM1_PWM_P05_Config(uint32_t freqHz, uint8_t dutyPercent)
{
    GPIO_InitTypeDef   GPIO_InitStructure;
    TIM_InitTypeDef    TIM_InitStructure;
    TIM_PWMInitTypeDef TIM_PWMInitStructure;
    uint32_t           pclk2 = LHL_RCC_GetPCLK2Freq();
    uint16_t           periodCnt;

    /* 1. P0.5 -> TIM1_CH1 (AF5) */
    GPIO_InitStructure.Pin            = GPIO_PIN_5;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_16mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIO0_5_AF_TIM1_CH1;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    /* 2. 时基：1MHz 计数时钟，periodCnt = 1MHz / freqHz（10kHz -> 100） */
    periodCnt = (uint16_t)(1000000UL / freqHz);
    TIM_InitStructure.Prescaler         = (uint16_t)(pclk2 / 1000000UL - 1UL);
    TIM_InitStructure.Period            = periodCnt - 1U;
    TIM_InitStructure.ClockDivision     = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode       = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);

    /* 3. PWM1 高有效，开启 CCR 预装载避免毛刺 */
    TIM_PWMInitStructure.PWMMode     = TIM_PWMMODE_PWM1;
    TIM_PWMInitStructure.PWMPolarity = TIM_PWMPOLARITY_ACTIVE_HIGH;
    TIM_PWMInitStructure.PWMPreload  = ENABLE;
    TIM_PWMInitStructure.PWMFastMode = DISABLE;
    TIM_PWMInitStructure.Pulse       = (uint16_t)((uint32_t)periodCnt * dutyPercent / 100UL);
    LHL_TIM_PWM_Init(pTIM1, &TIM_PWMInitStructure, TIM_CHANNEL_1);

    LHL_TIM_Start(pTIM1);
}
/* 运行期平滑调占空比（传原始计数值，非百分比）：
 * LHL_TIM_PWM_SetDutyCycle(pTIM1, newCompareVal, TIM_CHANNEL_1);
 */
```

### 5.3：输入捕获测频率/周期（`P0.5` = `TIM1_CH1`，两次上升沿作差）

```c
__RW uint16_t g_icLastCap   = 0;
__RW uint16_t g_icDiffTicks = 0;
__RW bool     g_icReady     = false;

void TIM1_InputCapture_Config(void)
{
    GPIO_InitTypeDef  GPIO_InitStructure;
    TIM_InitTypeDef   TIM_InitStructure;
    TIM_ICInitTypeDef TIM_ICInitStructure;
    uint32_t          pclk2 = LHL_RCC_GetPCLK2Freq();

    /* 1. P0.5 -> TIM1_CH1 输入 */
    GPIO_InitStructure.Pin            = GPIO_PIN_5;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_2mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate      = GPIO0_5_AF_TIM1_CH1;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    /* 2. 1MHz 自由向上计数（每 tick = 1us，满量程 65.535ms） */
    TIM_InitStructure.Prescaler         = (uint16_t)(pclk2 / 1000000UL - 1UL);
    TIM_InitStructure.Period            = 0xFFFFU;
    TIM_InitStructure.ClockDivision     = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode       = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);

    /* 3. 上升沿直接捕获 + 滤波 */
    TIM_ICInitStructure.ICPolarity  = TIM_ICPOLARITY_RISING;
    TIM_ICInitStructure.ICSelection = TIM_ICSELECTION_DIRECTTI;
    TIM_ICInitStructure.ICPrescaler = TIM_ICPSC_DIV1;
    TIM_ICInitStructure.ICFilter    = 0x04U;
    LHL_TIM_IC_Init(pTIM1, &TIM_ICInitStructure, TIM_CHANNEL_1);

    LHL_TIM_ITConfig(pTIM1, TIM_IT_CC1, ENABLE);
    NVIC_SetPriority(TIM1_IRQn, 1);
    NVIC_EnableIRQ(TIM1_IRQn);

    LHL_TIM_Start(pTIM1);
}

/* 放入 lh32m0xx_it.c：uint16_t 无符号差值自动处理单次 0xFFFF 回绕 */
void TIM1_IRQHandler(void)
{
    if (LHL_TIM_GetPending(pTIM1, TIM_IT_CC1) == SET)
    {
        uint16_t cur = LHL_TIM_IC_GetCapture(pTIM1, TIM_CHANNEL_1);
        LHL_TIM_ClearPending(pTIM1, TIM_IT_CC1);
        g_icDiffTicks = (uint16_t)(cur - g_icLastCap);
        g_icLastCap   = cur;
        g_icReady     = true;
    }
}
```

### 5.4：单脉冲（One-Pulse）精准延时脉冲输出（延时 `delayUs`，高脉宽 `pulseUs`）

```c
void TIM1_OnePulse_Config(uint16_t delayUs, uint16_t pulseUs)
{
    GPIO_InitTypeDef   GPIO_InitStructure;
    TIM_InitTypeDef    TIM_InitStructure;
    TIM_PWMInitTypeDef TIM_PWMInitStructure;
    uint32_t           pclk2 = LHL_RCC_GetPCLK2Freq();

    GPIO_InitStructure.Pin            = GPIO_PIN_5;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_16mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIO0_5_AF_TIM1_CH1;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    /* 1MHz 时钟：总周期 = delayUs + pulseUs */
    TIM_InitStructure.Prescaler         = (uint16_t)(pclk2 / 1000000UL - 1UL);
    TIM_InitStructure.Period            = (uint16_t)(delayUs + pulseUs - 1U);
    TIM_InitStructure.ClockDivision     = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode       = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);

    /* PWM1 + ACTIVE_LOW：CNT < delayUs 输出低电平(延时)，CNT >= delayUs 输出高电平(脉宽)，UEV 自动停 */
    TIM_PWMInitStructure.PWMMode     = TIM_PWMMODE_PWM1;
    TIM_PWMInitStructure.PWMPolarity = TIM_PWMPOLARITY_ACTIVE_LOW;
    TIM_PWMInitStructure.PWMPreload  = ENABLE;
    TIM_PWMInitStructure.PWMFastMode = DISABLE;
    TIM_PWMInitStructure.Pulse       = delayUs;
    LHL_TIM_PWM_Init(pTIM1, &TIM_PWMInitStructure, TIM_CHANNEL_1);

    LHL_TIM_SetOnePulseMode(pTIM1, ENABLE);
}
/* 每次需要发射 1 个单脉冲时直接调用：LHL_TIM_Start(pTIM1); */
```

### 5.5：输出比较翻转（OC Toggle，动态生成不等宽脉冲序列）

```c
/* 演示 CH1 翻转；若改用 CH2，务必在 LHL_TIM_OC_Init 后补调 LHL_TIM_OC_SetCompare(pTIM1, TIM_CHANNEL_2, pulse) */
void TIM1_OCToggle_Config(uint16_t firstPulse)
{
    GPIO_InitTypeDef  GPIO_InitStructure;
    TIM_InitTypeDef   TIM_InitStructure;
    TIM_OCInitTypeDef TIM_OCInitStructure;
    uint32_t          pclk2 = LHL_RCC_GetPCLK2Freq();

    GPIO_InitStructure.Pin            = GPIO_PIN_5;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_16mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIO0_5_AF_TIM1_CH1;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    TIM_InitStructure.Prescaler         = (uint16_t)(pclk2 / 10000UL - 1UL); /* 10kHz */
    TIM_InitStructure.Period            = 10000U - 1U;                       /* 1s 总周期 */
    TIM_InitStructure.ClockDivision     = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode       = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);

    TIM_OCInitStructure.OCMode     = TIM_OCMODE_TOGGLE;
    TIM_OCInitStructure.OCPolarity = TIM_OCPOLARITY_ACTIVE_HIGH;
    TIM_OCInitStructure.OCPinState = ENABLE;
    TIM_OCInitStructure.OCPreload  = DISABLE; /* 立即生效，便于在 CC1 ISR 中递增更新下一翻转点 */
    TIM_OCInitStructure.Pulse      = firstPulse;
    LHL_TIM_OC_Init(pTIM1, &TIM_OCInitStructure, TIM_CHANNEL_1);

    LHL_TIM_ITConfig(pTIM1, TIM_IT_CC1 | TIM_IT_UPDATE, ENABLE);
    NVIC_SetPriority(TIM1_IRQn, 1);
    NVIC_EnableIRQ(TIM1_IRQn);
    LHL_TIM_Start(pTIM1);
}
```

### 5.6：ETR 门控模式（`P1.0` = `TIM1_ETR` 低电平期间自动计数测量脉宽）

```c
void TIM1_GateMode_ETR_Config(void)
{
    GPIO_InitTypeDef  GPIO_InitStructure;
    TIM_InitTypeDef   TIM_InitStructure;
    TIM_SMInitTypeDef TIM_SMInitStructure;
    uint32_t          pclk2 = LHL_RCC_GetPCLK2Freq();

    /* 1. P1.0 -> TIM1_ETR (AF1) */
    GPIO_InitStructure.Pin            = GPIO_PIN_0;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_2mA;
    GPIO_InitStructure.Pull           = GPIO_PULLUP;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate      = GPIO1_0_AF_TIM1_ETR;
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);

    /* 2. 1kHz 时基（1ms 分辨率） */
    TIM_InitStructure.Prescaler         = (uint16_t)(pclk2 / 1000UL - 1UL);
    TIM_InitStructure.Period            = 0xFFFFU;
    TIM_InitStructure.ClockDivision     = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode       = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);

    /* 3. 门控从模式：ETR 低电平有效时允许计数，高电平时暂停 */
    TIM_SMInitStructure.SlaveMode       = TIM_SLAVEMODE_GATED;
    TIM_SMInitStructure.TriggerSource   = TIM_TS_ETRF;
    TIM_SMInitStructure.MasterSlaveSync = DISABLE;
    TIM_SMInitStructure.ETRPolarity     = TIM_ETR_POLARITY_INVERTED;    /* 低电平门控 */
    TIM_SMInitStructure.ETRPrescaler    = TIM_ETR_PRESCALER_DISABLE;
    TIM_SMInitStructure.ETRFilter       = TIM_ETF_FCK_N2;
    LHL_TIM_SMInit(pTIM1, &TIM_SMInitStructure);

    /* 4. 门控模式必须先 Start 使能 CEN，再清 TIF 后开 Trigger 中断 */
    LHL_TIM_Start(pTIM1);
    LHL_TIM_ClearFlag(pTIM1, TIM_FLAG_TIF);
    LHL_TIM_ITConfig(pTIM1, TIM_IT_TRIGGER, ENABLE);
    NVIC_SetPriority(TIM1_IRQn, 1);
    NVIC_EnableIRQ(TIM1_IRQn);
}
```

### 5.7：硬件触发模式 + TRGO 经 XLINK 联动（如 `TIM1` TRGO 周期触发 `ADC0`）

```c
/* 方案 A：TIM1 Update 经 TRGO -> XLINK 硬件周期触发 ADC0 */
void TIM1_TRGO_XLink_ADC0_Config(uint32_t sampleHz)
{
    TIM_InitTypeDef   TIM_InitStructure;
    XLINK_InitTypeDef XLINK_InitStructure;
    uint32_t          pclk2 = LHL_RCC_GetPCLK2Freq();

    TIM_InitStructure.Prescaler         = (uint16_t)(pclk2 / 100000UL - 1UL); /* 100kHz */
    TIM_InitStructure.Period            = (uint16_t)(100000UL / sampleHz - 1UL);
    TIM_InitStructure.ClockDivision     = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode       = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);

    /* 选择 Update 事件作为 TRGO 输出 */
    LHL_TIM_SetOutputTrigger(pTIM1, TIM_TRGOSOURCE_UPDATE);

    /* XLINK 路由：TIM1_TRGO -> ADC0_TRIG */
    XLINK_InitStructure.XLink_0_Input  = XLINK0_INPUT_TIM1_TRGO;
    XLINK_InitStructure.XLink_0_Output = XLINK0_OUTPUT_ADC0_TRIG;
    LHL_XLINK_Init(&XLINK_InitStructure);

    LHL_TIM_Start(pTIM1);
}

/* 方案 B：外部 TI1FP1 边沿硬件启动计数（Trigger Mode，无需软件调 Start） */
void TIM1_TriggerStart_Config(void)
{
    TIM_SMInitTypeDef TIM_SMInitStructure;
    TIM_ICInitTypeDef TIM_ICInitStructure;

    /* 前提：已完成 P0.5(TIM1_CH1) 输入配置及 LHL_TIM_Init() */
    TIM_SMInitStructure.SlaveMode       = TIM_SLAVEMODE_TRIGGER;
    TIM_SMInitStructure.TriggerSource   = TIM_TS_TI1FP1; /* 由 IC1Polarity 决定触发沿 */
    TIM_SMInitStructure.MasterSlaveSync = DISABLE;
    LHL_TIM_SMInit(pTIM1, &TIM_SMInitStructure);

    TIM_ICInitStructure.ICPolarity  = TIM_ICPOLARITY_FALLING;
    TIM_ICInitStructure.ICSelection = TIM_ICSELECTION_DIRECTTI;
    TIM_ICInitStructure.ICPrescaler = TIM_ICPSC_DIV1;
    TIM_ICInitStructure.ICFilter    = 0x01U;
    LHL_TIM_IC_Init(pTIM1, &TIM_ICInitStructure, TIM_CHANNEL_1);
    /* 可选叠加 LHL_TIM_SetOnePulseMode(pTIM1, ENABLE) 实现“触发后限时窗口采集” */
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **TIM → XLINK → ADC / DAC / TIM** | `XLINK` + `ADC0/1` / `DAC` / 另一 `TIM` | `LHL_TIM_SetOutputTrigger(pTIMx, TIM_TRGOSOURCE_UPDATE/OC1REF...)` 将 TRGO 接到 `XLINK0_INPUT_TIM1/2_TRGO`，输出至 `ADC0/1_TRIG`、`DAC_SYNC` 或 `TIM2/1_ITR0` | 定时器级联同步时，从定时器配 `LHL_TIM_SMInit()` 选 `TriggerSource = TIM_TS_ITR0`，主定时器设 `MasterSlaveSync = ENABLE` |
| **TIM → DMAMUX → DMA** | `DMAMUX` + `DMA` | `LHL_TIM_DMACmd(pTIMx, TIM_DMA_CC1/CC2/UPDATE, ENABLE)` 配合 `DMAMUX` 请求源（`TIM1_CH1/2`、`TIM2_CH1/2/UP`）实现无 CPU 波形查表（写 `CCR1/2`）或连续捕获（读 `CCR1/2`） | `TIM1` 在 `DMAMUX` 中无 `TIM1_UP` 请求源，需要 Update 触发 DMA 时应优先选 **`pTIM2`** (`REQUEST_SOURCE_TIM2_UP`)；多寄存器突发搬运可配 `LHL_TIM_DMAConfig()` 指向 `DMAR` |
| **EXTI + TIM** | `EXTI` | 外部按键/事件触发 `LHL_TIM_Start()` / `LHL_TIM_Stop()`，或触发单脉冲发射、动态改 `LHL_TIM_PWM_SetDutyCycle()` | 若只是测量脉冲或外部启停，优先用硬件 **Gated / Trigger 从模式**消除软件 ISR 延迟 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **严重源码 Bug：`LHL_TIM_SetInputTrigger()` 漏写移位**：`lh32m0g3x_timer.c` 第 1074 行写成 `tmpsmcr |= TIM_InputTriggerSource;`（未左移 `<< TIMER_TIMX_SMCR_TS_Pos`），会把触发源值写进 `SMS` 从模式位导致从模式错乱。**规避方法**：严禁调用 `LHL_TIM_SetInputTrigger()`，一律使用 `LHL_TIM_SMInit()` 配置从模式与触发源。
2. **严重源码 Bug：`LHL_TIM_OC_Init()` 对 `TIM_CHANNEL_2` 硬编码写 `CCR1`**：`lh32m0g3x_timer.c` 第 332 行固定执行 `TIMx->CCR1 = TIM_OCInitStruct->Pulse;`，既写错了 `CCR1` 又没写 `CCR2`。**规避方法**：使用 CH2 输出比较时，先配 CH2 再配 CH1（或在 `LHL_TIM_OC_Init` 后立即调 `LHL_TIM_OC_SetCompare(TIMx, TIM_CHANNEL_2, pulse)` 并检查 `CCR1`）。
3. **极性反直觉：`LHL_TIM_SetUpdateEvent(TIMx, ENABLE)` 实际是“禁止更新事件”**：`lh32m0g3x_timer.c` 第 1195~1204 行将 `ENABLE` 映射到置位 `CR1[UDIS]`（Update Disable），`DISABLE` 映射到清 `UDIS`。要屏蔽更新传 `ENABLE`，恢复更新传 `DISABLE`。
4. **`LHL_TIM_OC_Stop()` 与 `LHL_TIM_IC_Stop()` 会关停整个定时器 `CEN`**：源码直接清了 `CR1[CEN]`；当同一 TIM 的 CH1 与 CH2 同时工作时，若只想关闭单个通道，请改用 `LHL_TIM_OC_Cmd(TIMx, ch, DISABLE)` 或 `LHL_TIM_IC_Cmd(TIMx, ch, DISABLE)`。
5. **双边沿捕获切换回单边沿残留 `CCxNP` 位**：`TI1_Config`/`TI2_Config` 清极性时只清了 `CC1P`/`CC2P`，未清 `CC1NP`/`CC2NP`（bit3/bit7）。若运行期从 `TIM_ICPOLARITY_BOTHEDGE` 动态切回 `RISING`/`FALLING`，需先手动清 `TIMx->CCER &= ~(0x000AU << TIM_CHx);`。
6. **`TIM1` 与 `TIM2` 时钟域不同**：`pTIM1` 在 **APB2 (`PCLK2`)**，`pTIM2` 在 **APB1 (`PCLK1`)**。计算预分频值时请分别调用 `LHL_RCC_GetPCLK2Freq()` / `LHL_RCC_GetPCLK1Freq()`，不要一律拿 `SystemCoreClock` 当计数时钟（APB 分频不为 1 时会算错！）。
7. **初始化顺序防虚假首中断**：`LHL_TIM_Init()`、`LHL_TIM_OC_Init()`、`LHL_TIM_PWM_Init()` 末尾都会主动发软件 `UG` 装载阴影寄存器并清 `SR = 0`。务必在所有 `Init` 完成后再调用 `LHL_TIM_ITConfig()` + `NVIC_EnableIRQ()`。另外动态调 `LHL_TIM_SetPrescaler()` 不会立即生效，需等到下一个 UEV 或手动调用 `LHL_TIM_GenerateEvent(TIMx, TIM_EVENTSRC_UPDATE)`。
8. **`LHL_TIM_PWM_SetDutyCycle()` 传原始 CCR 值，非百分比**：例如 `Period = 99`（计数 100 步）时，传 `50` 才是 50% 占空比；若 `Period = 999`，传 `50` 只是 5%。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `TIM_Timebase_Interrupt` | `TIM1` 1s 时基更新中断翻转 LED | 最简时基 + `TIM_IT_UPDATE` + `TIM1_IRQHandler` 示例 |
| `TIM_PWM` | `P0.5`(`TIM1_CH1`) + `P1.3`(`TIM1_CH2`) 10kHz PWM + 按键步进调占空比 | 双通道 PWM1/PWM2、CCR 预装载与 `LHL_TIM_PWM_SetDutyCycle` 实操 |
| `TIM_InputCapture` | `P0.5`(`TIM1_CH1`) 上升沿捕获测按键按住时长 | `LHL_TIM_IC_Init`、`LHL_TIM_IC_GetCapture` 与 `GenerateEvent(UPDATE)` 清零 |
| `TIM_OutputCompare` | `P0.5`(`TIM1_CH1`) OC Toggle 输出 100/200/300/400ms 不等宽脉冲 | `TIM_OCMODE_TOGGLE` + ISR 动态 `LHL_TIM_OC_SetCompare` |
| `TIM_OnePulse` | `P0.5`(`TIM1_CH1`) 单脉冲（900µs 低 + 100µs 高） | `LHL_TIM_SetOnePulseMode(pTIM1, ENABLE)` + `ACTIVE_LOW` 延时脉宽组合 |
| `TIM_GateMode` | `P1.0`(`TIM1_ETR`) 低电平门控测脉宽 | `LHL_TIM_SMInit(GATED + ETRF)` + `TIM_IT_TRIGGER` 示例 |
| `TIM_TriggerMode` | `P0.5`(`TIM1_CH1`) 边沿硬件启动 + 10s 单脉冲窗口多次捕获 | `LHL_TIM_SMInit(TRIGGER + TI1FP1)` + `IC` + `OPM` 复合应用 |
| `PWM_P05` | 工程占位模板（当前目录内容与 `Template_Minimal` 一致，尚未写入 PWM 代码） | P0.5 PWM 实际完整实现请以 `TIM_PWM` 与第 5.2 节为准 |
