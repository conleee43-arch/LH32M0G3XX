# LPTIM 驱动参考（低功耗定时器 LPTIM1 / LPTIM2 / PWM / XLINK 触发与 DeepSleep 唤醒）

> **说明**：覆盖 `lh32m0g3x_lptim.h/.c` 的有效 API（剔除头文件中未实现的残留宏）、时钟源与 1~65536 分频、PWM 极性、XLINK 触发 ADC 及 DeepSleep + EXTI 10/11 唤醒机制。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_lptim.h`、`lib/lh32m0g3x_lptim.c`、`lh32m0g3x_xlink.h` 及 `LPTIM_Interrupt`、`LPTIM_PWM`、`PWR_DeepSleep_LPTIM`、`ADC_Dual_Hardware_Trigger` 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 2 个独立 16-bit 低功耗定时器：**`pLPTIM1`**、**`pLPTIM2`**（均挂在 APB1 配置总线） |
| **可选时钟源** | 4 种独立计数时钟：`LPTIM_CLOCKSOURCE_PCLK1`、`LPTIM_CLOCKSOURCE_HCLK`、`LPTIM_CLOCKSOURCE_LSI`（标称 32kHz）、`LPTIM_CLOCKSOURCE_LSE`（外部 32.768kHz 晶振） |
| **超宽预分频** | 支持 **17 档 2 的幂次分频**：`DIV1`（旁路分频器 `PBYP=1`）以及 `DIV2` ~ `DIV65536`；配合 16-bit `CMR` 比较寄存器，LSI/LSE 下单次定时跨度可达 **数小时~数十天** |
| **工作模式** | ① 定时比较中断模式（`LPTIM_MODE_TIMER_COUNTER`）；② 外部脉冲计数模式（`LPTIM_MODE_PLUSE_COUNTER`，注意源码拼写）；③ 低功耗 PWM 输出模式（`LHL_LPTIM_PWM_Start`）；④ 自由运行溢出模式（`FreeRunning = ENABLE` 时匹配 `CMR` 后不归零，继续计至 `0xFFFF`） |
| **低功耗与互联能力** | ① 选 `LSI`/`LSE` 时可在 **DeepSleep1 / DeepSleep2** 下继续运行，配合 `EXTI_LINE_10`(LPTIM1) / `EXTI_LINE_11`(LPTIM2) 定时唤醒 MCU；② 中断事件可直连 **XLINK**（`XLINK0_INPUT_LPTIM1_INT` / `XLINK0_INPUT_LPTIM2_INT`）免 CPU 周期触发 ADC/DAC |
| **能力边界** | ① **LHL 库仅实现了单通道 PWM 与基础定时/重置/读计数**，头文件中残留的输入捕获/双通道 OC 宏均无硬件和库实现；② 同步读 `CNR` 计数值时，**APB 总线时钟必须 ≥ 2 倍 LPTIM 计数频率**；③ 选 `LSE` 时需先由用户调用 `LHL_RCC_LSEConfig(ENABLE)` 起振 |

---

## 2. 硬依赖与资源清单

| 资源项 | `pLPTIM1` | `pLPTIM2` |
| :--- | :--- | :--- |
| **APB1 接口时钟** | `RCC_APB1ENR_LPT1EN_Msk`（`LHL_LPTIM_Init` 自动开启） | `RCC_APB1ENR_LPT2EN_Msk`（`LHL_LPTIM_Init` 自动开启） |
| **PWM / 外部通道引脚复用** | `LPTIM_CH1`：<br>`P1.6`（`GPIO1_6_AF_LPTIM_CH1`, AF1，推荐）<br>`P0.0` / `P0.2` / `P0.6` / `P2.0` / `P2.2` / `P2.4`（AF5） | `LPTIM_CH2`：<br>`P1.7`（`GPIO1_7_AF_LPTIM_CH2`, AF1，推荐）<br>`P0.1` / `P0.3` / `P0.7` / `P2.1` / `P2.3`（AF5） |
| **NVIC 中断号与 ISR** | **`LPTIM1_IRQn`** (29) → **`LPTIM1_IRQHandler`** | **`LPTIM2_IRQn`** (26) → **`LPTIM2_IRQHandler`** |
| **DeepSleep 唤醒 EXTI 线** | **`EXTI_LINE_10`**（`EXTI_TRIGGER_RISING`，共享 `EXTI10_11_IRQn`） | **`EXTI_LINE_11`**（`EXTI_TRIGGER_RISING`，共享 `EXTI10_11_IRQn`） |
| **XLINK 触发源** | `XLINK0_INPUT_LPTIM1_INT` / `XLINK1_INPUT_LPTIM1_INT` | `XLINK0_INPUT_LPTIM2_INT` / `XLINK1_INPUT_LPTIM2_INT` |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 真实有效的枚举与初始化结构体

```c
typedef enum {
    LPTIM_MODE_TIMER_COUNTER = 0u, /* 时间计数器模式（定时中断 / PWM） */
    LPTIM_MODE_PLUSE_COUNTER = 1u, /* 脉冲计数器模式（注意官方源码拼写为 PLUSE 而非 PULSE！） */
} LPTIM_MODE_t;

typedef enum {
    LPTIM_CLOCKSOURCE_PCLK1  = 0u,
    LPTIM_CLOCKSOURCE_HCLK   = 1u,
    LPTIM_CLOCKSOURCE_LSI    = 2u, /* 内部低速时钟（标称 32kHz，支持 DeepSleep） */
    LPTIM_CLOCKSOURCE_LSE    = 3u, /* 外部 32.768kHz 晶振（支持 DeepSleep，需先起振 LSE） */
} LPTIM_CLOCKSOURCE_t;

typedef enum {
    LPTIM_PRESCALER_DIV1     = 0x10u, /* 旁路预分频器（PBYP=1） */
    LPTIM_PRESCALER_DIV2     = 0x00u,
    LPTIM_PRESCALER_DIV4     = 0x01u,
    LPTIM_PRESCALER_DIV8     = 0x02u,
    LPTIM_PRESCALER_DIV16    = 0x03u,
    LPTIM_PRESCALER_DIV32    = 0x04u,
    LPTIM_PRESCALER_DIV64    = 0x05u,
    LPTIM_PRESCALER_DIV128   = 0x06u,
    LPTIM_PRESCALER_DIV256   = 0x07u,
    LPTIM_PRESCALER_DIV512   = 0x08u,
    LPTIM_PRESCALER_DIV1024  = 0x09u,
    LPTIM_PRESCALER_DIV2048  = 0x0Au,
    LPTIM_PRESCALER_DIV4096  = 0x0Bu,
    LPTIM_PRESCALER_DIV8192  = 0x0Cu,
    LPTIM_PRESCALER_DIV16384 = 0x0Du,
    LPTIM_PRESCALER_DIV32768 = 0x0Eu,
    LPTIM_PRESCALER_DIV65536 = 0x0Fu,
} LPTIM_PRESCALER_t;

typedef struct {
    LPTIM_MODE_t        Mode;        /* 定时模式 / 脉冲计数模式 */
    LPTIM_CLOCKSOURCE_t Clock;       /* 时钟源 */
    LPTIM_PRESCALER_t   Prescaler;   /* 定时模式为预分频；脉冲模式为毛刺滤波宽度 */
    FunctionalState     FreeRunning; /* DISABLE: 到达 CMR 归零重载；ENABLE: 自由计数至 0xFFFF */
} LPTIM_InitTypeDef;
```

### 3.2 有效函数清单

```c
void     LHL_LPTIM_DeInit(LPTIM_TypeDef* pLPTIMx);
void     LHL_LPTIM_Init(LPTIM_TypeDef* pLPTIMx, LPTIM_InitTypeDef* LPTIM_Init);
void     LHL_LPTIM_ITConfig(LPTIM_TypeDef* pLPTIMx, FunctionalState NewState);
void     LHL_LPTIM_ClearPending(LPTIM_TypeDef* pLPTIMx);           /* 写 1 清除 CSR[TCF] */
void     LHL_LPTIM_Start(LPTIM_TypeDef* pLPTIMx, uint16_t Period); /* 写 CMR=Period 并置 TEN|TCF */
void     LHL_LPTIM_Stop(LPTIM_TypeDef* pLPTIMx);                   /* 清 CSR[TEN] */
void     LHL_LPTIM_Reset(LPTIM_TypeDef* pLPTIMx);                  /* 先清 TEN 再置 TEN，重启计数 */
void     LHL_LPTIM_PWM_Start(LPTIM_TypeDef* pLPTIMx, uint16_t Period, uint16_t Duty); /* ARR=Period, CMR=Duty(低电平脉宽) */
uint16_t LHL_LPTIM_GetCounter(LPTIM_TypeDef* pLPTIMx);             /* 先写 CNR 锁存再读回 */
```

> **禁用符号警告（极重要！）**：
> 1. **`LHL_LPTIM_PWM_Init()` 在 `.h` 第 374 行有声明，但在 `.c` 中完全未实现**，调用必报链接错误！配置 PWM 只需调用 `LHL_LPTIM_Init()` + `LHL_LPTIM_PWM_Start()`。
> 2. **`lh32m0g3x_lptim.h` 第 96~358 行的全部 STM32 残留结构体与宏均不可用**：包括 `LPTIM_OC_ConfigTypeDef`、`LPTIM_IC_ConfigTypeDef`、`LPTIM_FLAG_*`、`LPTIM_IT_*`、`LPTIM_DMA_*`、`LPTIM_CHANNEL_*`、`LPTIM_TRIGSOURCE_*`、`LPTIM_IC*` 等，这些宏引用的 `LPTIM_CFGR_*`/`LPTIM_ISR_*`/`LPTIM_DIER_*` 并不属于本芯片的 `CSR/PSR/CMR/CNR/ARR` 寄存器体系，**严禁引用**！
> 3. **缺少 `LHL_LPTIM_GetPending()`**：如需轮询查询比较溢出标志，请直接检查 `(pLPTIMx->CSR & LPTIM_CSR_TCF_Msk) != 0U`。

---

## 4. 标准初始化流水线

```text
1. [仅当选 LSE 时] LHL_RCC_LSEConfig(ENABLE) 等待外部 32.768kHz 晶振稳定
2. [仅当用 PWM 时] LHL_GPIO_Init() 配输出引脚为 OUTPUT_PP + GPIOx_y_AF_LPTIM_CH1/2
3. LHL_LPTIM_Init(pLPTIMx, &lptimInit)            // 自动开 APB1 时钟、停计数器、写 Mode/FreeRunning/Clock/Prescaler
4. 按工作模式分支：
   ├─ [模式 1: 常规周期中断] LHL_LPTIM_ITConfig(pLPTIMx, ENABLE) -> NVIC_EnableIRQ(LPTIM1/2_IRQn) -> LHL_LPTIM_Start(pLPTIMx, Period)
   ├─ [模式 2: PWM 波形输出] LHL_LPTIM_PWM_Start(pLPTIMx, Period, Duty)（无需调未实现的 PWM_Init）
   ├─ [模式 3: XLINK 触发 ADC] 不开或按需开中断 -> LHL_XLINK_Init(XLINK0_INPUT_LPTIM1/2_INT -> XLINK0_OUTPUT_ADCx_TRIG) -> LHL_LPTIM_Start
   └─ [模式 4: DeepSleep 唤醒] 时钟选 LSI/LSE -> ITConfig + NVIC_EnableIRQ(LPTIM1/2_IRQn) -> LHL_EXTI_Init(EXTI_LINE_10/11, RISING) -> Start -> LHL_PWR_SetPowerMode -> EnterSleep
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：常规周期定时中断（`LPTIM1` LSI 1s 中断 + `LPTIM2` HCLK 定时）

```c
__RW uint32_t g_lptim1Ticks = 0;

void LPTIM1_Timer1s_Config(void)
{
    LPTIM_InitTypeDef LPTIM_InitStructure;

    LPTIM_InitStructure.Mode        = LPTIM_MODE_TIMER_COUNTER;
    LPTIM_InitStructure.Clock       = LPTIM_CLOCKSOURCE_LSI;   /* 标称 32kHz */
    LPTIM_InitStructure.Prescaler   = LPTIM_PRESCALER_DIV32;   /* 32kHz / 32 = 1kHz */
    LPTIM_InitStructure.FreeRunning = DISABLE;
    LHL_LPTIM_Init(pLPTIM1, &LPTIM_InitStructure);

    LHL_LPTIM_ITConfig(pLPTIM1, ENABLE);
    NVIC_SetPriority(LPTIM1_IRQn, 2);
    NVIC_EnableIRQ(LPTIM1_IRQn);

    /* 定时周期 = (Period + 1) / (32000 / 32) = 1000 / 1000 = 1s */
    LHL_LPTIM_Start(pLPTIM1, 1000U - 1U);
}

/* 放入 lh32m0xx_it.c */
void LPTIM1_IRQHandler(void)
{
    LHL_LPTIM_ClearPending(pLPTIM1);
    g_lptim1Ticks++;
}
```

### 5.2：低功耗 PWM 输出（`P1.6` 输出周期 100ms、低电平脉宽 1ms）

```c
void LPTIM1_PWM_Config(uint16_t period, uint16_t lowDuty)
{
    GPIO_InitTypeDef  GPIO_InitStructure;
    LPTIM_InitTypeDef LPTIM_InitStructure;

    /* 1. P1.6 -> LPTIM_CH1 (AF1) */
    GPIO_InitStructure.Pin            = GPIO_PIN_6;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIO1_6_AF_LPTIM_CH1;
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);

    /* 2. 配置 LPTIM1 时基（LSI 32kHz / 1 = 32kHz） */
    LPTIM_InitStructure.Mode        = LPTIM_MODE_TIMER_COUNTER;
    LPTIM_InitStructure.Clock       = LPTIM_CLOCKSOURCE_LSI;
    LPTIM_InitStructure.Prescaler   = LPTIM_PRESCALER_DIV1;
    LPTIM_InitStructure.FreeRunning = DISABLE;
    LHL_LPTIM_Init(pLPTIM1, &LPTIM_InitStructure);

    /* 3. 启动 PWM：ARR = period，CMR = lowDuty（注意：Duty 控制低电平宽度！）
     * 示例：period = 3199 (100ms)，lowDuty = 32 (1ms 低电平、99ms 高电平) */
    LHL_LPTIM_PWM_Start(pLPTIM1, period, lowDuty);
}
```

### 5.3：DeepSleep2 周期唤醒（`LPTIM1` + `EXTI_LINE_10` 双清标志写法）

```c
__RW bool g_lptimWakeFlag = false;

void LPTIM1_DeepSleepWakeup_Config(uint16_t wakeupSec)
{
    LPTIM_InitTypeDef LPTIM_InitStructure;
    EXTI_InitTypeDef  EXTI_InitStructure;

    /* 1. LPTIM1 使用 LSI / 32 = 1kHz（DeepSleep 下保持运行） */
    LPTIM_InitStructure.Mode        = LPTIM_MODE_TIMER_COUNTER;
    LPTIM_InitStructure.Clock       = LPTIM_CLOCKSOURCE_LSI;
    LPTIM_InitStructure.Prescaler   = LPTIM_PRESCALER_DIV32;
    LPTIM_InitStructure.FreeRunning = DISABLE;
    LHL_LPTIM_Init(pLPTIM1, &LPTIM_InitStructure);

    /* 2. 开启 LPTIM1 外设中断与 NVIC（LPTIM2 对应 LPTIM2_IRQn + EXTI_LINE_11） */
    LHL_LPTIM_ITConfig(pLPTIM1, ENABLE);
    NVIC_SetPriority(LPTIM1_IRQn, 1);
    NVIC_EnableIRQ(LPTIM1_IRQn);

    /* 3. 必须同步使能 EXTI_LINE_10 上升沿作为 DeepSleep 唤醒通道 */
    EXTI_InitStructure.Line    = EXTI_LINE_10;
    EXTI_InitStructure.Mode    = EXTI_MODE_INTERRUPT;
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_RISING;
    EXTI_InitStructure.LineCmd = ENABLE;
    LHL_EXTI_Init(&EXTI_InitStructure);
    LHL_EXTI_ClearPending(EXTI_LINE_10);

    /* 4. 启动定时并设置 DeepSleep2（wakeupSec <= 65 秒，更长周期请增大 Prescaler） */
    LHL_LPTIM_Start(pLPTIM1, (uint16_t)(wakeupSec * 1000U - 1U));
    LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2);
}

/* 放入 lh32m0xx_it.c：必须同时清除 LPTIM 与 EXTI 两个标志！ */
void LPTIM1_IRQHandler(void)
{
    LHL_LPTIM_ClearPending(pLPTIM1);
    LHL_EXTI_ClearPending(EXTI_LINE_10);
    g_lptimWakeFlag = true;
}
```

### 5.4：LPTIM1 通过 XLINK 周期硬件触发 ADC0 单次采样

```c
void LPTIM1_XLink_TriggerADC0_Config(void)
{
    LPTIM_InitTypeDef LPTIM_InitStructure;
    XLINK_InitTypeDef XLINK_InitStructure;

    /* 1. 配置 LPTIM1：HCLK(4MHz) / 256 = 15625Hz */
    LPTIM_InitStructure.Mode        = LPTIM_MODE_TIMER_COUNTER;
    LPTIM_InitStructure.Clock       = LPTIM_CLOCKSOURCE_HCLK;
    LPTIM_InitStructure.Prescaler   = LPTIM_PRESCALER_DIV256;
    LPTIM_InitStructure.FreeRunning = DISABLE;
    LHL_LPTIM_Init(pLPTIM1, &LPTIM_InitStructure);

    /* 2. XLINK 互联：注意 V4.0.0 精确枚举为 XLINK0_INPUT_LPTIM1_INT（非旧例程的 LPTIM0_INT） */
    XLINK_InitStructure.XLink_0_Input  = XLINK0_INPUT_LPTIM1_INT;
    XLINK_InitStructure.XLink_0_Output = XLINK0_OUTPUT_ADC0_TRIG;
    LHL_XLINK_Init(&XLINK_InitStructure);

    /* 3. 启动 1Hz 周期触发（前提：ADC0 已配为 ADC_MODE_SINGLE_CONVERSION + ADC_TRIGGER_HARDWARE） */
    LHL_LPTIM_Start(pLPTIM1, 15624U);
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **LPTIM + EXTI + PWR** | `EXTI` + `PWR` | `LPTIM1` 绑定 `EXTI_LINE_10`，`LPTIM2` 绑定 `EXTI_LINE_11`（均配 `EXTI_TRIGGER_RISING`），计数时钟选 `LSI` 或 `LSE` | 休眠唤醒进入 `LPTIM1/2_IRQHandler`，**必须同时清 `LHL_LPTIM_ClearPending()` 和 `LHL_EXTI_ClearPending()`**；若外部按键也唤醒且希望重新计时，可在按键 ISR 中调 `LHL_LPTIM_Reset(pLPTIM1)` |
| **LPTIM → XLINK → ADC/DAC** | `XLINK` + `ADC0/1` / `DAC` | `XLINK0_INPUT_LPTIM1_INT` / `LPTIM2_INT` 路由至 `XLINK0_OUTPUT_ADC0_TRIG` / `ADC1_TRIG` / `DAC_SYNC` | 硬件周期触发采样零 CPU 抖动；无需开启 `LPTIMx_IRQn` 即可触发外设 |
| **XLINK → LPTIM** | `XLINK` | 交叉开关输出端提供 `XLINK0_OUTPUT_LPTIM1_CL` / `XLINK0_OUTPUT_LPTIM2_CL` | 用于将外部/片上信号送入 LPTIM 计数/门控输入 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **老例程残留宏名不匹配（`ADC_Dual_Hardware_Trigger` 坑点）**：`Example/LH32M0G3x/ADC_Dual_Hardware_Trigger/main.c` 第 84 行写了 `XLINK0_INPUT_LPTIM0_INT`，而 V4.0.0 头文件 `lh32m0g3x_xlink.h` 已更名为 **`XLINK0_INPUT_LPTIM1_INT`** 和 **`XLINK0_INPUT_LPTIM2_INT`**，直接照抄老例程会编译报错！
2. **禁止调用未实现的 `LHL_LPTIM_PWM_Init()`**：`.h` 有原型但 `.c` 无定义；启动 PWM 直接用 `LHL_LPTIM_Init()` + `LHL_LPTIM_PWM_Start()`。
3. **头文件中大量 STM32 宏是无效死代码**：`lh32m0g3x_lptim.h` 第 96~358 行的 `LPTIM_OC_ConfigTypeDef`、`LPTIM_FLAG_*`、`LPTIM_IT_*` 等与本芯片寄存器体系不兼容，严禁使用。
4. **`LPTIM_PWM_Start` 的 `Duty` 是低电平时间**：源码明确注明 `Duty: 16bit 占空比（低电平输出）`，且 `LPTIM_PWM` 例程传 `(3199, 32)` 产生的是 **1ms 低电平 + 99ms 高电平**。如需高电平占空比 `D`，请传入 `Period - D`（注意边界 `0 < Duty < Period`）。
5. **DeepSleep 唤醒只配 `LPTIM1_IRQn` 不配 `EXTI_LINE_10` 无法唤醒**：常规运行模式下只需 `LPTIM1_IRQn`；但进入 DeepSleep 后，必须额外用 `LHL_EXTI_Init()` 开启 `EXTI_LINE_10`（LPTIM2 为 `EXTI_LINE_11`）上升沿，且在 `LPTIM1_IRQHandler` 中**双清** `LHL_LPTIM_ClearPending()` 与 `LHL_EXTI_ClearPending()`，否则下次休眠立刻误唤醒或卡死。
6. **枚举拼写陷阱**：脉冲计数模式精确拼写为 **`LPTIM_MODE_PLUSE_COUNTER`**（不是 `PULSE`）。
7. **LSI 频率与精度注意**：`LSI_VALUE = 32000`（32kHz，非 32768Hz；`LPTIM_Interrupt` 例程注释按 32768 算略有偏差），且内部 RC 随温压有漂移；高精度长定时请外接 32.768kHz 晶振并选用 `LPTIM_CLOCKSOURCE_LSE`（先调 `LHL_RCC_LSEConfig(ENABLE)`）。
8. **读取 `LHL_LPTIM_GetCounter()` 的时钟频率约束**：硬件要求总线时钟频率至少为 LPTIM 计数频率的 2 倍，如果选 `LPTIM_CLOCKSOURCE_HCLK` + `DIV1`，读回的 `CNR` 可能不准确。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `LPTIM_Interrupt` | `LPTIM1`(LSI) + `LPTIM2`(HCLK) 双路定时中断 | 基础初始化、时钟源与 `LPTIM1/2_IRQHandler` 写法 |
| `LPTIM_PWM` | `P1.6` 输出 100ms 周期 / 1ms 低电平 PWM | `GPIO1_6_AF_LPTIM_CH1` + `LHL_LPTIM_PWM_Start` 极性验证 |
| `PWR_DeepSleep_LPTIM` | DeepSleep2 下 `LPTIM1` 10s 定时唤醒 + 按键复位计时 | `EXTI_LINE_10` 唤醒、双清标志与 `LHL_LPTIM_Reset` 用法 |
| `ADC_Dual_Hardware_Trigger` | `LPTIM1` 经 XLINK 1Hz 触发 `ADC0` | LPTIM 联动 XLINK + ADC 硬件触发（注意替换过时的 `LPTIM0_INT` 为 `LPTIM1_INT`） |
