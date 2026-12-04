# BTIM 驱动参考（基础定时器 BTIMER_0 / BTIMER_1 / 32 位级联与精确计时）

> **说明**：覆盖 `lh32m0g3x_btim.h/.c` 的有效 API、双 16 位独立模式、32 位级联模式、`LHL_BTIM_GetCycle` 精确打点、配合 UART 空闲帧超时及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_btim.h`、`lib/lh32m0g3x_btim.c` 及 `BTIM_Interrupt`、`BTIM_Chained_Mode`、`BTIM_Precise_Timing`、`UART_DMA_Idle_Interrupt` 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例与通道** | 单个外设控制器 **`pBTIM`**，内含 **2 个 16-bit 递减计数通道**：**`BTIMER_0`** 与 **`BTIMER_1`**；支持硬件级联组合为 1 个 **32-bit 级联定时器 `BTIMER`**（`BTIMER_1` 链接到 `BTIMER_0` 溢出） |
| **时钟与分辨率** | 挂载在 **AHB 总线**，计数时钟固定为 **`HCLK`（无独立预分频器）**；每个 tick 精度等于 1 个 CPU 时钟周期（如 HCLK=4MHz 时分辨率 0.25µs） |
| **计数方向与定时范围** | **向下递减计数**（从 `LDVAL` 减至 0 触发中断并自动重载）：<br>• 16-bit 独立模式最大周期：`65536 / HCLK`（4MHz 下约 16.38ms）<br>• 32-bit 级联模式周期：`(TIMER0_Period + 1) × (TIMER1_Period + 1) / HCLK`（`LHL_BTIM_Start` 实际装入 `LDVAL`，最长可达 `2^32 / HCLK` ≈ 4MHz 下 1073 秒） |
| **特色能力** | ① 极简寄存器布局，适合被 DMA 直接写 `TCTRL_1` 重启（官方 **UART DMA 空闲帧超时**核心构件）；② 32-bit 自由运行级联 + `LHL_BTIM_GetCycle()` 实现无进位撕裂的 CPU 周期级代码耗时测量；③ 输出 `BTIM1_TRIGGER` / `BTIM2_TRIGGER` 至 `XLINK` |
| **能力边界** | ① **无 PWM 输出、无输入捕获、无预分频器**（需要 PWM/IC/OC 请选 `TIM1/TIM2`）；② **不支持 DeepSleep 低功耗唤醒**（AHB 时钟在 DeepSleep 关闭，休眠定时请选 `LPTIM` 或 `RTC`）；③ **通道复用冲突**：若工程已启用 UART DMA 空闲帧接收，则 `BTIMER_1`（`TIM6_IRQn`）已被占用，不可同时开启 32-bit 级联模式 |

---

## 2. 硬依赖与资源清单

| 资源项 | `BTIMER_0` | `BTIMER_1` | `BTIMER`（32-bit 级联） |
| :--- | :--- | :--- | :--- |
| **总线与时钟** | AHB / `HCLK`（`LHL_BTIM_Base_Init` 自动开 `RCC_AHBENR_BTIMEN_Msk`） | 同左 | 同左 |
| **控制/重载/当前值寄存器** | `pBTIM->TCTRL_0` / `LDVAL_0` / `CVAL_0` / `TFLG_0` | `pBTIM->TCTRL_1` / `LDVAL_1` / `CVAL_1` / `TFLG_1` | `TCTRL_1[CHN]=1`，低 16 位 `BTIMER_0` 溢出驱动高 16 位 `BTIMER_1` |
| **NVIC 中断号与 ISR** | **`TIM5_IRQn`** (20) → **`TIM5_IRQHandler`** | **`TIM6_IRQn`** (22) → **`TIM6_IRQHandler`** | 仅开启 **`TIM6_IRQn`**（`TIM6_IRQHandler`），关闭 `TIM5_IRQn` |
| **XLINK 触发信号** | `XLINK0_INPUT_BTIM1_TRIGGER` / `XLINK1_INPUT_BTIM1_TRIGGER` | `XLINK0_INPUT_BTIM2_TRIGGER` / `XLINK1_INPUT_BTIM2_TRIGGER` | — |

> **命名对照提醒**：BTIM 内部通道编号从 0 开始（`BTIMER_0` / `BTIMER_1`），对应中断号为 **`TIM5_IRQn` / `TIM6_IRQn`**，而在 `lh32m0g3x_xlink.h` 中触发源命名为 `BTIM1_TRIGGER` / `BTIM2_TRIGGER`（从 1 开始编号）。

---

## 3. 精确 API、结构体与枚举速查

### 3.1 宏定义、枚举与初始化结构体

```c
#define BTIM_TCTRL_TEN_Msk   (0x1U)  /* 定时器使能位 */
#define BTIM_TCTRL_TIE_Msk   (0x2U)  /* 定时器中断使能位 */
#define BTIM_TCTRL_CHN_Msk   (0x4U)  /* 级联模式位（仅对 TCTRL_1 有效） */
#define BTIM_TFLG_TIF_Msk    (0x1U)  /* 溢出中断标志位（写 1 清除） */

typedef enum {
    BTIMER = 0,   /* 32 位级联模式（TIMER1 链接到 TIMER0） */
    BTIMER_0,     /* 16 位独立通道 0 -> TIM5_IRQn */
    BTIMER_1,     /* 16 位独立通道 1 -> TIM6_IRQn */
} BTIM_ID_t;

typedef struct {
    FunctionalState MDIS;         /* 必须设为 ENABLE 以使能 BTIM 模块（底层清 MCR[MDIS]） */
    FunctionalState ChainedMode;  /* ENABLE: 32 位级联；DISABLE: 双 16 位独立 */
    FunctionalState FreezingMode; /* 调试/待机冻结控制：官方例程均设 DISABLE */
} BTIM_Base_InitTypeDef;
```

### 3.2 有效函数清单

```c
void     LHL_BTIM_Base_Init(BTIM_TypeDef *pBTIMx, BTIM_Base_InitTypeDef* BTIM_Init);
void     LHL_BTIM_Start(BTIM_ID_t BTIMER_x, uint16_t TIMER0_Period, uint16_t TIMER1_Period);
void     LHL_BTIM_Stop(BTIM_ID_t BTIMER_x);       /* 严重 Bug 警告：禁止传入 BTIMER！详见下方与 7.1 */
void     LHL_BTIM_SetPeriod(BTIM_ID_t BTIMER_x, uint16_t Period);
void     LHL_BTIM_ITConfig(BTIM_ID_t BTIMER_x, FunctionalState NewState);
ITStatus LHL_BTIM_GetPending(BTIM_ID_t BTIMER_x); /* 严重 Bug 警告：禁止传入 BTIMER！详见下方与 7.1 */
void     LHL_BTIM_ClearPending(BTIM_ID_t BTIMER_x);
uint32_t LHL_BTIM_GetCycle(void);                 /* 仅用于 32 位级联且双周期均为 0xFFFF 的精确测时 */
```

> **禁用符号与源码 Bug 警告**：
> 1. `LHL_BTIM_GetCounter()` 在 `lh32m0g3x_btim.h` 第 74 行已被注释，**不存在该函数**；需读当前递减计数值时直接访问 `pBTIM->CVAL_0` 或 `pBTIM->CVAL_1`。
> 2. **`LHL_BTIM_Stop(BTIMER)` 存在严重源码 Bug**（`lh32m0g3x_btim.c` 第 132 行将 `&= ` 误写为 `%=`：`pBTIM->TCTRL_1 %= ~BTIM_TCTRL_TEN_Msk;`），**无法停止 `BTIMER_1`**！停止级联模式时请改为分别调用 `LHL_BTIM_Stop(BTIMER_0); LHL_BTIM_Stop(BTIMER_1);`。
> 3. **`LHL_BTIM_GetPending(BTIMER)` 存在严重源码 Bug**（`lh32m0g3x_btim.c` 第 144~151 行），传入 `BTIMER` 会落入 `else` 分支读取 `TFLG_0` 而非 `TFLG_1`！级联模式中断里请传 **`BTIMER_1`**。

---

## 4. 标准初始化流水线

```text
1. SystemClock_Config()                           // 确定 HCLK 频率（BTIM 直接使用 HCLK）
2. 填充 BTIM_Base_InitTypeDef：
   • MDIS = ENABLE（必须 ENABLE 才启动模块时钟！）
   • FreezingMode = DISABLE
   • ChainedMode = DISABLE（独立模式）或 ENABLE（32 位级联/精确测时）
3. LHL_BTIM_Base_Init(pBTIM, &btimInit)           // 自动开 RCC AHB BTIM 时钟并写 MCR / TCTRL_1[CHN]
4. 按工作模式分支：
   ├─ [模式 1: 双 16 位独立中断] LHL_BTIM_ITConfig(BTIMER_0/1, ENABLE) -> NVIC_EnableIRQ(TIM5/TIM6_IRQn) -> LHL_BTIM_Start(BTIMER_0/1, ...)
   ├─ [模式 2: 32 位级联长定时]  LHL_BTIM_ITConfig(BTIMER, ENABLE) -> NVIC_EnableIRQ(TIM6_IRQn) -> LHL_BTIM_Start(BTIMER, p0, p1)
   ├─ [模式 3: 周期级精确测时]   不开中断，直接 LHL_BTIM_Start(BTIMER, 0xFFFF, 0xFFFF) -> LHL_BTIM_GetCycle() 作差
   └─ [模式 4: UART 空闲帧超时]  ChainedMode=DISABLE，仅 LHL_BTIM_SetPeriod(BTIMER_1, idlePeriod) + ITConfig(BTIMER_1) + NVIC(TIM6_IRQn)，由 DMA1 启停
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：双 16 位独立定时中断（`BTIMER_0` 1ms + `BTIMER_1` 10ms，以 HCLK=4MHz 为例）

```c
__RW uint32_t g_btim0Ticks = 0;
__RW uint32_t g_btim1Ticks = 0;

void BTIM_Dual16_Config(void)
{
    BTIM_Base_InitTypeDef BTIM_InitStructure;
    uint32_t hclk = LHL_RCC_GetHCLKFreq();

    BTIM_InitStructure.MDIS         = ENABLE;
    BTIM_InitStructure.FreezingMode = DISABLE;
    BTIM_InitStructure.ChainedMode  = DISABLE;
    LHL_BTIM_Base_Init(pBTIM, &BTIM_InitStructure);

    /* 开启 BTIMER_0(TIM5_IRQn) 与 BTIMER_1(TIM6_IRQn) 中断 */
    LHL_BTIM_ITConfig(BTIMER_0, ENABLE);
    NVIC_SetPriority(TIM5_IRQn, 2);
    NVIC_EnableIRQ(TIM5_IRQn);

    LHL_BTIM_ITConfig(BTIMER_1, ENABLE);
    NVIC_SetPriority(TIM6_IRQn, 2);
    NVIC_EnableIRQ(TIM6_IRQn);

    /* 注意保证 Period <= 65535（4MHz 下 1ms=4000, 10ms=40000） */
    LHL_BTIM_Start(BTIMER_0, (uint16_t)(hclk / 1000UL - 1UL), 0);
    LHL_BTIM_Start(BTIMER_1, 0, (uint16_t)(hclk / 100UL - 1UL));
}

/* 放入 lh32m0xx_it.c */
void TIM5_IRQHandler(void)
{
    if (LHL_BTIM_GetPending(BTIMER_0) == SET)
    {
        LHL_BTIM_ClearPending(BTIMER_0);
        g_btim0Ticks++;
    }
}

void TIM6_IRQHandler(void)
{
    if (LHL_BTIM_GetPending(BTIMER_1) == SET)
    {
        LHL_BTIM_ClearPending(BTIMER_1);
        g_btim1Ticks++;
    }
}
```

### 5.2：32 位级联长周期定时中断（如 1s 定时，并给出安全停止封装）

```c
__RW uint32_t g_btim32Sec = 0;

void BTIM_Chained32_Config(uint16_t msPeriod)
{
    BTIM_Base_InitTypeDef BTIM_InitStructure;
    uint32_t ticksPerMs = LHL_RCC_GetHCLKFreq() / 1000UL; /* 4MHz 时为 4000，须 <= 65536 */

    BTIM_InitStructure.MDIS         = ENABLE;
    BTIM_InitStructure.FreezingMode = DISABLE;
    BTIM_InitStructure.ChainedMode  = ENABLE;
    LHL_BTIM_Base_Init(pBTIM, &BTIM_InitStructure);

    /* 级联模式仅开启 BTIMER_1(TIM6_IRQn)，禁用 BTIMER_0 中断 */
    LHL_BTIM_ITConfig(BTIMER, ENABLE);
    NVIC_SetPriority(TIM6_IRQn, 2);
    NVIC_EnableIRQ(TIM6_IRQn);

    /* 总定时 = (p0 + 1) * (p1 + 1) / HCLK = 1ms * msPeriod */
    LHL_BTIM_Start(BTIMER, (uint16_t)(ticksPerMs - 1UL), (uint16_t)(msPeriod - 1U));
}

/* 安全停止 32 位级联定时器（绕过 LHL_BTIM_Stop(BTIMER) 第 132 行 %= Bug） */
void BTIM_Chained32_SafeStop(void)
{
    LHL_BTIM_Stop(BTIMER_0);
    LHL_BTIM_Stop(BTIMER_1);
}

/* 放入 lh32m0xx_it.c：注意 GetPending 必须传 BTIMER_1，不可传 BTIMER！ */
void TIM6_IRQHandler(void)
{
    if (LHL_BTIM_GetPending(BTIMER_1) == SET)
    {
        LHL_BTIM_ClearPending(BTIMER_1);
        g_btim32Sec++;
    }
}
```

### 5.3：CPU 周期级精确耗时测量（`LHL_BTIM_GetCycle`）

```c
void BTIM_CycleProfiler_Init(void)
{
    BTIM_Base_InitTypeDef BTIM_InitStructure;

    BTIM_InitStructure.MDIS         = ENABLE;
    BTIM_InitStructure.FreezingMode = DISABLE;
    BTIM_InitStructure.ChainedMode  = ENABLE;
    LHL_BTIM_Base_Init(pBTIM, &BTIM_InitStructure);

    /* 硬性要求：使用 LHL_BTIM_GetCycle() 时两个周期必须都是 0xFFFF！ */
    LHL_BTIM_Start(BTIMER, 0xFFFFU, 0xFFFFU);
}

/* 测量任意代码段耗时的 HCLK 周期数（无符号减法自动处理 32-bit 回绕） */
uint32_t BTIM_MeasureExample(void)
{
    uint32_t t0 = LHL_BTIM_GetCycle();
    LHL_Delay_uS(1000);
    uint32_t t1 = LHL_BTIM_GetCycle();
    return (t1 - t0); /* 换算微秒：cycles / (LHL_RCC_GetHCLKFreq() / 1000000UL) */
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **UART + DMA + BTIM** | `UART0/1` + `DMA0/1` | `BTIMER_1` 作硬件空闲帧超时计数器：DMA0 每搬 1 字节链式触发 DMA1（SGA 写 `pBTIM->TCTRL_1` 先 `0` 后 `TEN\|TIE` 重载倒计时），线静默溢出进 `TIM6_IRQHandler` 停 `BTIMER_1` 通知帧完成 | 详见 [10_LH32M0G_UART.md](file:///C:/LH32M0G/LHL_FW_LH32M0_V4.0.0/docs/10_LH32M0G_UART.md) 第 5.4 节；`BTIMER_1` 被占用后不可再用 32-bit 级联模式，`BTIMER_0` 仍可独立使用 |
| **BTIM → XLINK** | `XLINK` → `ADC`/`TIM`/`DAC` | 通过 `XLINK0_INPUT_BTIM1_TRIGGER` / `XLINK0_INPUT_BTIM2_TRIGGER` 输出溢出触发脉冲到交叉开关 | 需配合 `LHL_XLINK_Init()` 指定目标外设端口 |
| **BTIM ⇄ 性能调优** | 任意算法/驱动 | `BTIMER` 32-bit 自由运行 + `LHL_BTIM_GetCycle()` 提供比 SysTick(1ms) 精细数千倍的 HCLK 周期时间戳 | 占用全部 2 个 BTIM 通道，与 UART 空闲帧方案互斥 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **严重源码 Bug：`LHL_BTIM_Stop(BTIMER)` 停不掉 `BTIMER_1`**：`lh32m0g3x_btim.c` 第 132 行写成了 `pBTIM->TCTRL_1 %= ~BTIM_TCTRL_TEN_Msk;`（取模赋值而非按位与赋值 `&= `），导致 `TEN` 位保持为 1。**规避方法**：永远不要调用 `LHL_BTIM_Stop(BTIMER)`，改为连续调用 `LHL_BTIM_Stop(BTIMER_0); LHL_BTIM_Stop(BTIMER_1);`。
2. **严重源码 Bug：`LHL_BTIM_GetPending(BTIMER)` 查错通道**：`lh32m0g3x_btim.c` 第 144~151 行仅判断 `BTIMER_x == BTIMER_1`，传入 `BTIMER` 会走 `else` 读取 `TFLG_0`，而级联模式中断实际置位的是 `TFLG_1`。**规避方法**：在 `TIM6_IRQHandler` 中一律传 `BTIMER_1`。
3. **`MDIS` 字段极性与寄存器名相反**：`MCR[MDIS]` 硬件是“1=禁用，0=使能”，但库函数封装成了 `if (BTIM_Init->MDIS == ENABLE) pBTIMx->MCR &= ~BTIM_MCR_MDIS_Msk;`。因此**要使用 BTIM 必须填 `MDIS = ENABLE`**，填 `DISABLE` 会把整个模块关掉！
4. **`LHL_BTIM_GetCycle()` 强依赖 `0xFFFF, 0xFFFF`**：函数内部用 `(0xFFFF - high) << 16 | (0xFFFF - low)` 计算正向递增周期数，前提是 `LDVAL_0 == 0xFFFF` 且 `LDVAL_1 == 0xFFFF` 且 `ChainedMode == ENABLE`。若用于其他周期值，返回值无意义。
5. **16 位单通道无分频极易溢出**：当 `HCLK = 16MHz` 或 `32MHz` 时，单 16-bit BTIM 最长定时仅 `4.09ms` / `2.04ms`！计算 `LDVAL`（尤其是 UART 空闲帧 `idlePeriod`）前务必先校验结果 `<= 65535`，否则截断成 `uint16_t` 会导致定时严重偏短。
6. **`LHL_BTIM_SetPeriod(BTIMER, Period)` 会把两个通道设为相同值**：若在 32 位级联模式下希望分别修改低/高 16 位周期，应分别调用 `LHL_BTIM_SetPeriod(BTIMER_0, p0)` 和 `LHL_BTIM_SetPeriod(BTIMER_1, p1)`。
7. **`FreezingMode` 逻辑取反提示**：`lh32m0g3x_btim.c` 第 36~43 行 `FreezingMode == ENABLE` 清 `MCR[FRZ]`、`DISABLE` 置 `MCR[FRZ]`，按官方全部例程统一设为 `DISABLE` 即可。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `BTIM_Interrupt` | `BTIMER_0`(1ms) + `BTIMER_1`(10ms) 独立中断 | 双 16 位配置及 `TIM5_IRQHandler`/`TIM6_IRQHandler` 映射 |
| `BTIM_Chained_Mode` | 32 位级联 1s 定时中断 | `ChainedMode = ENABLE` 与 `TIM6_IRQHandler` 配合 |
| `BTIM_Precise_Timing` | 32 位自由运行周期测量 | `LHL_BTIM_Start(BTIMER, 0xFFFF, 0xFFFF)` + `LHL_BTIM_GetCycle()` |
| `UART_DMA_Idle_Interrupt` | `BTIMER_1` 硬件空闲帧超时 | 与 DMA1 Scatter-Gather 联动重装 `pBTIM->TCTRL_1` 的写法 |
