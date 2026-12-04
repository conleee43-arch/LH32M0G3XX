# RTC 驱动参考（实时时钟 / 秒中断 / 闹钟中断 / LSE 与 DeepSleep 唤醒）

> **说明**：覆盖 `lh32m0g3x_rtc.h/.c` 全部 API、LSI/LSE/HSE_DIV128 时钟源选择、备份域解锁、双中断通道（`RTC_IRQn` 与 `RTCAlarm_IRQn`）、DeepSleep 唤醒清 `EXTI_LINE_9` 及异步写同步注意事项。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_rtc.h`、`lib/lh32m0g3x_rtc.c`、`lh32m0g3x_rcc.h` 及 `RTC_Second_Interrupt`、`RTC_Alarm_Interrupt`、`PWR_DeepSleep_RTC`、`PWR_DeepSleep_LSE` 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 单实例 **`pRTC`**（位于独立备份电源域，由 `PWR` + `BKP` 保护） |
| **计数器与预分频架构** | 经典 20-bit 预分频器（`PRLH/PRLL`，范围 `0x1` ~ `0xFFFFF`，实际分频为 `Prescaler + 1`）+ **32-bit 递增秒计数器**（`CNTH/CNTL`）+ **32-bit 闹钟比较器**（`ALRH/ALRL`） |
| **可选时钟源** | 3 种时钟源（定义于 `lh32m0g3x_rcc.h`）：<br>• `RCC_RTCCLKSource_LSI`：内部 RC 标称 32kHz（免外围器件，支持 DeepSleep）<br>• `RCC_RTCCLKSource_LSE`：外部 32.768kHz 晶振（高精度走时，支持 DeepSleep，需先起振）<br>• `RCC_RTCCLKSource_HSE_DIV128`：外部高速晶振 128 分频（不支持 DeepSleep2 唤醒） |
| **中断能力** | 3 个中断源分走 **2 个独立 NVIC 向量**：<br>• 秒中断（`RTC_IT_SECIE`）与溢出中断（`RTC_IT_OWIE`） → **`RTC_IRQn`** (3)<br>• 闹钟中断（`RTC_IT_ALRIE`） → 经 **`EXTI_LINE_9`** 走 **`RTCAlarm_IRQn`** (14) |
| **低功耗与互联** | ① DeepSleep1 / DeepSleep2 下仅 **RTC 闹钟（`EXTI_LINE_9`）**支持唤醒 MCU；② 闹钟事件同步输出至 XLINK（`XLINK0_INPUT_RTC_ALARM` / `XLINK1_INPUT_RTC_ALARM`） |
| **能力边界** | ① **硬件无 BCD 日历寄存器**（只有纯 32-bit 线性计数器，年月日时分秒需软件做 Unix 时间戳换算）；② **官方明确不建议同时开启秒中断和闹钟中断**；③ 所有写操作为跨时钟域异步写入，必须等待 `RTOFF=1`（`RTC_WaitForWriteDone`） |

---

## 2. 硬依赖与资源清单

| 资源项 | 配置与硬件说明 |
| :--- | :--- |
| **电源与备份域依赖** | `LHL_RTC_Init()` 内部自动执行：<br>1) `RCC_APB1PeriphClockCmd(RCC_APB1ENR_PWREN_Msk, ENABLE)`<br>2) `RCC_APB1PeriphClockCmd(RCC_APB1ENR_BKPEN_Msk, ENABLE)`<br>3) `PWR_BackupAccessCmd(ENABLE)`（解锁备份域写保护）<br>4) `RCC_RTCCLKConfig(...)` + `RCC_RTCCLKCmd(ENABLE)` |
| **外部晶振前置依赖** | 选 `RCC_RTCCLKSource_LSE` 时，**必须先调用 `LHL_RCC_LSEConfig(ENABLE)` 并检查返回 `LHL_OK`**；选 `HSE_DIV128` 时须先 `LHL_RCC_HSEConfig(ENABLE)`；LSI 默认可用 |
| **NVIC 中断与 EXTI** | • 秒 / 溢出中断：**`RTC_IRQn`** (3) → `RTC_IRQHandler`<br>• 闹钟中断 / 休眠唤醒：**`RTCAlarm_IRQn`** (14) → `RTCAlarm_IRQHandler`，固定绑定 **`EXTI_LINE_9`**（上升沿） |
| **XLINK 触发源** | `XLINK0_INPUT_RTC_ALARM` / `XLINK1_INPUT_RTC_ALARM` |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 初始化结构体与标志/中断宏

```c
/* 时钟源宏（来自 lh32m0g3x_rcc.h） */
#define RCC_RTCCLKSource_LSE        ((uint32_t)0x00000100)
#define RCC_RTCCLKSource_LSI        ((uint32_t)0x00000200)
#define RCC_RTCCLKSource_HSE_DIV128 ((uint32_t)0x00000300)

typedef struct {
    uint32_t ClockSource; /* RCC_RTCCLKSource_LSI / _LSE / _HSE_DIV128 */
    uint32_t Prescaler;   /* 20-bit 预分频（0x1 ~ 0xFFFFF），实际分频系数 = Prescaler + 1 */
    uint32_t Counter;     /* 32-bit 初始计数值 */
    uint32_t Alarm;       /* 32-bit 闹钟比较值（注意：从 0 计 N 秒触发应设 N - 1） */
} RTC_InitTypeDef;

/* 状态标志（用于 LHL_RTC_GetPending / LHL_RTC_ClearPending） */
#define RTC_FLAG_SECF   ((uint32_t)0x1)  /* 秒标志 */
#define RTC_FLAG_ALRF   ((uint32_t)0x2)  /* 闹钟标志 */
#define RTC_FLAG_OWF    ((uint32_t)0x4)  /* 32-bit 溢出标志 */

/* 中断使能位（用于 LHL_RTC_ITConfig） */
#define RTC_IT_SECIE    ((uint32_t)0x1)  /* 秒中断使能 -> RTC_IRQn */
#define RTC_IT_ALRIE    ((uint32_t)0x2)  /* 闹钟中断使能 -> 自动配置 EXTI_LINE_9 -> RTCAlarm_IRQn */
#define RTC_IT_OWIE     ((uint32_t)0x4)  /* 溢出中断使能 -> RTC_IRQn */
```

### 3.2 有效函数清单

```c
/* 初始化与跨时钟域同步等待 */
LHL_StatusTypeDef LHL_RTC_Init(RTC_InitTypeDef* RTC_Init);
LHL_StatusTypeDef RTC_WaitForReadSync(void);   /* 等待 CRL[RSF] == 1 */
LHL_StatusTypeDef RTC_WaitForWriteDone(void);  /* 等待 CRL[RTOFF] == 1 */

/* 计数器、预分频与闹钟动态读写 */
LHL_StatusTypeDef LHL_RTC_GetCounter(uint32_t* cnt); /* 内置 RSF 等待 + CNTH/CNTL/CNTH 防进位撕裂读 */
LHL_StatusTypeDef LHL_RTC_SetCounter(uint32_t cnt);
LHL_StatusTypeDef LHL_RTC_SetPrescaler(uint32_t prl);
LHL_StatusTypeDef LHL_RTC_SetAlarm(uint32_t alarm);

/* 中断配置与标志处理 */
LHL_StatusTypeDef LHL_RTC_ITConfig(uint32_t RTC_IT, FunctionalState NewState); /* 含 ALRIE 自动配/关 EXTI_LINE_9 */
ITStatus          LHL_RTC_GetPending(uint32_t RTC_IT_FLAG);
LHL_StatusTypeDef LHL_RTC_ClearPending(uint32_t RTC_IT_FLAG);                  /* 含 ALRF 自动清 EXTI_LINE_9 */
```

> **禁用/异常符号提示**：本模块全部 10 个 `.h` 函数声明在 `.c` 中均有完整实现，无死链函数。注意 `LHL_RTC_ClearPending()` 注释里写了 `RTC_CRL_SECF_Msk` 等寄存器掩码名，实际与 `RTC_FLAG_SECF` / `RTC_FLAG_ALRF` / `RTC_FLAG_OWF` 数值完全一致（`0x1/0x2/0x4`），统一使用 `RTC_FLAG_*` 即可。

---

## 4. 标准初始化流水线

```text
1. [仅选 LSE / HSE 时] 先调用 LHL_RCC_LSEConfig(ENABLE) 或 LHL_RCC_HSEConfig(ENABLE) 并检查 LHL_OK
2. 填充 RTC_InitTypeDef：
   • ClockSource = RCC_RTCCLKSource_LSI / _LSE / _HSE_DIV128
   • Prescaler   = (RTC_CLK_Hz - 1)（如 LSE 用 32768-1 = 32767；LSI 标称用 32000-1 = 31999）
   • Counter     = 初始秒数（如 0）
   • Alarm       = 首次闹钟值（如 5 秒后触发填 5 - 1 = 4）
3. LHL_RTC_Init(&rtcInit)                        // 自动开 PWR/BKP 时钟、解锁备份域、配时钟源并写入 PRL/CNT/ALR
4. RTC_WaitForWriteDone()                        // 推荐：确保初始化配置落盘到 RTC 域
5. 按工作模式分支（切勿同时开启秒中断和闹钟中断）：
   ├─ [模式 1: 每秒周期中断] LHL_RTC_ITConfig(RTC_IT_SECIE, ENABLE) -> NVIC_EnableIRQ(RTC_IRQn)
   ├─ [模式 2: 周期闹钟中断] LHL_RTC_ITConfig(RTC_IT_ALRIE, ENABLE) -> NVIC_EnableIRQ(RTCAlarm_IRQn)
   └─ [模式 3: DeepSleep 唤醒] 同模式 2（ITConfig 已自动配 EXTI_LINE_9 上升沿）-> LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2) -> LHL_PWR_EnterSleep()
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：RTC 秒中断（LSI 1Hz 节拍）

```c
__RW uint32_t g_rtcSecNow  = 0;
__RW bool     g_rtcSecFlag = false;

LHL_StatusTypeDef RTC_Second_Config(void)
{
    RTC_InitTypeDef RTC_InitStructure;

    RTC_InitStructure.ClockSource = RCC_RTCCLKSource_LSI;
    RTC_InitStructure.Prescaler   = LSI_VALUE - 1U; /* 32000 - 1 = 31999 -> 约 1Hz */
    RTC_InitStructure.Counter     = 0U;
    RTC_InitStructure.Alarm       = 0xFFFFFFFFU;

    if (LHL_RTC_Init(&RTC_InitStructure) != LHL_OK)
    {
        return LHL_ERROR;
    }
    if (LHL_RTC_ITConfig(RTC_IT_SECIE, ENABLE) != LHL_OK)
    {
        return LHL_ERROR;
    }

    NVIC_SetPriority(RTC_IRQn, 2);
    NVIC_EnableIRQ(RTC_IRQn);
    return LHL_OK;
}

/* 放入 lh32m0xx_it.c：秒中断走 RTC_IRQHandler */
void RTC_IRQHandler(void)
{
    if (LHL_RTC_GetPending(RTC_FLAG_SECF) == SET)
    {
        LHL_RTC_ClearPending(RTC_FLAG_SECF);
        (void)LHL_RTC_GetCounter((uint32_t *)&g_rtcSecNow);
        g_rtcSecFlag = true;
    }
}
```

### 5.2：RTC 周期闹钟中断（递增式重设闹钟，保持连续计时）

```c
#define RTC_ALARM_STEP_SEC  5U

__RW uint32_t g_rtcAlarmCnt = 0;

LHL_StatusTypeDef RTC_Alarm_Config(void)
{
    RTC_InitTypeDef RTC_InitStructure;

    RTC_InitStructure.ClockSource = RCC_RTCCLKSource_LSI;
    RTC_InitStructure.Prescaler   = LSI_VALUE - 1U;
    RTC_InitStructure.Counter     = 0U;
    RTC_InitStructure.Alarm       = RTC_ALARM_STEP_SEC - 1U; /* 5 秒后首次触发 */

    if (LHL_RTC_Init(&RTC_InitStructure) != LHL_OK)
    {
        return LHL_ERROR;
    }
    /* LHL_RTC_ITConfig(RTC_IT_ALRIE, ENABLE) 内部自动使能 EXTI_LINE_9 上升沿 */
    if (LHL_RTC_ITConfig(RTC_IT_ALRIE, ENABLE) != LHL_OK)
    {
        return LHL_ERROR;
    }

    NVIC_SetPriority(RTCAlarm_IRQn, 1);
    NVIC_EnableIRQ(RTCAlarm_IRQn);
    return LHL_OK;
}

/* 放入 lh32m0xx_it.c：闹钟中断走 RTCAlarm_IRQHandler */
void RTCAlarm_IRQHandler(void)
{
    uint32_t now = 0U;

    if (LHL_RTC_GetPending(RTC_FLAG_ALRF) == SET)
    {
        /* 清除 RTC 闹钟标志（内部同步清 EXTI_LINE_9） */
        LHL_RTC_ClearPending(RTC_FLAG_ALRF);
        LHL_EXTI_ClearPending(EXTI_LINE_9);

        if (LHL_RTC_GetCounter(&now) == LHL_OK)
        {
            /* 递增重设下一次闹钟（保留完整连续时间戳）；注意 + (STEP - 1) */
            LHL_RTC_SetAlarm(now + (RTC_ALARM_STEP_SEC - 1U));
        }
        g_rtcAlarmCnt++;
    }
}
```

### 5.3：外部 32.768kHz 晶振（LSE）高精度 RTC + DeepSleep2 周期唤醒

```c
#define RTC_WAKEUP_PERIOD_SEC  10U

__RW bool g_rtcWokeUp = false;

LHL_StatusTypeDef RTC_LSE_DeepSleep_Config(void)
{
    RTC_InitTypeDef RTC_InitStructure;

    /* 1. 必须先起振外部 32.768kHz LSE 晶振 */
    if (LHL_RCC_LSEConfig(ENABLE) != LHL_OK)
    {
        return LHL_ERROR; /* 检查外部晶振/匹配电容焊接 */
    }

    /* 2. 初始化 RTC：32768 / (32767 + 1) = 精确 1Hz */
    RTC_InitStructure.ClockSource = RCC_RTCCLKSource_LSE;
    RTC_InitStructure.Prescaler   = LSE_VALUE - 1U;
    RTC_InitStructure.Counter     = 0U;
    RTC_InitStructure.Alarm       = RTC_WAKEUP_PERIOD_SEC - 1U;
    if (LHL_RTC_Init(&RTC_InitStructure) != LHL_OK)
    {
        return LHL_ERROR;
    }

    /* 3. 开启闹钟中断与 DeepSleep2 模式 */
    if (LHL_RTC_ITConfig(RTC_IT_ALRIE, ENABLE) != LHL_OK)
    {
        return LHL_ERROR;
    }
    NVIC_SetPriority(RTCAlarm_IRQn, 1);
    NVIC_EnableIRQ(RTCAlarm_IRQn);

    LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2);
    return LHL_OK;
}

/* 进入休眠前封装：确保异步写入落盘到 RTC 域再睡！ */
void RTC_SafeEnterDeepSleep(void)
{
    (void)RTC_WaitForWriteDone();
    LHL_PWR_EnterSleep();
}

/* 放入 lh32m0xx_it.c */
void RTCAlarm_IRQHandler(void)
{
    LHL_RTC_ClearPending(RTC_FLAG_ALRF);
    LHL_EXTI_ClearPending(EXTI_LINE_9);

    /* 方案 A（周期定长唤醒）：清零计数器下次同周期唤醒；若需维持绝对时间请改用第 5.2 节的 SetAlarm */
    LHL_RTC_SetCounter(0U);
    g_rtcWokeUp = true;
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **RTC + PWR + EXTI** | `PWR` + `EXTI_LINE_9` | `LHL_RTC_ITConfig(RTC_IT_ALRIE, ENABLE)` 自动开启 `EXTI_LINE_9` 上升沿中断，实现 DeepSleep1/2 定时唤醒 | ① **只有闹钟中断能唤醒 DeepSleep，秒中断不能**；② 唤醒后若在 ISR 中修改了 `Counter`/`Alarm`，再次调用 `LHL_PWR_EnterSleep()` 前必须调 `RTC_WaitForWriteDone()` 确保写入完成 |
| **RTC + RCC (LSE/HSE)** | `RCC` | 依赖 `LHL_RCC_LSEConfig(ENABLE)` 或 `LHL_RCC_HSEConfig(ENABLE)` 提供外部时钟源 | `LHL_RTC_Init()` 仅做时钟源选择与开关，**不负责起振外部晶振**；若 LSE 未起振即调 `LHL_RTC_Init`，会死等 `RTOFF` 直到返回 `LHL_ERROR` |
| **RTC → XLINK** | `XLINK` → `ADC`/`DAC` | `XLINK0_INPUT_RTC_ALARM` / `XLINK1_INPUT_RTC_ALARM` 可将闹钟脉冲直接送给片上外设 | 适合极低频（秒级/分钟级）无 CPU 触发采样 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **双中断入口千万别写混**：秒中断和溢出中断进 **`RTC_IRQHandler` (`RTC_IRQn`)**，闹钟中断进 **`RTCAlarm_IRQHandler` (`RTCAlarm_IRQn`)**；且官方例程明确提示 **“不建议同时开启秒中断和闹钟中断”**（`RTC_Alarm_Interrupt/lh32m0xx_it.c` 第 111 行）。
2. **闹钟比较存在 +1 周期偏移**：当 `Counter = 0` 且 `Alarm = N - 1` 时，实际经过 **`N` 个 RTC 时钟周期**触发闹钟（例程 `RTC_Alarm_Interrupt` 5 秒闹钟配 `Alarm = 5 - 1`，重设时写 `LHL_RTC_SetAlarm(Time_Count + 4)`）。
3. **写操作后未等 `RTOFF` 就进休眠导致闹钟丢失**：`LHL_RTC_Init()`、`LHL_RTC_SetCounter()`、`LHL_RTC_SetAlarm()` 都是在函数**开头**调 `RTC_WaitForWriteDone()`，退出配置模式（清 `CNF`）后**立刻返回**，不等待本次写入真正同步到 32kHz 域！如果在 ISR 调完 `LHL_RTC_SetCounter(0)` 或 `LHL_RTC_SetAlarm()` 后主循环立刻 `LHL_PWR_EnterSleep()`，可能尚未落盘就切进休眠。**务必在休眠前调用一次 `RTC_WaitForWriteDone()`**！
4. **选 LSE 忘记先调用 `LHL_RCC_LSEConfig(ENABLE)`**：`LHL_RTC_Init()` 不起振 LSE；若直接把 `ClockSource` 设为 `RCC_RTCCLKSource_LSE` 而未先起振 LSE，RTC 域无时钟，后续所有 `WaitForWriteDone()` / `WaitForReadSync()` 都会超时返回 `LHL_ERROR`。
5. **`RTC_WaitForReadSync()` 依赖 `RSF` 标志**：源码 `lh32m0g3x_rtc.c` 第 250 行仅轮询 `RSF == 1` 而未主动先清 `RSF`。在刚从低功耗唤醒或 APB1 刚重开时，如需确保读到最新同步值，可先清 `pRTC->CRL &= ~RTC_CRL_RSF_Msk;` 再调 `LHL_RTC_GetCounter()`（注意须先等 `RTOFF == 1`）。
6. **在 ISR 内调用 `LHL_RTC_SetCounter`/`SetAlarm`/`ClearPending` 耗时注意**：这些函数内部都要跨 32kHz 域等待 `RTOFF`/`RSF`（最长可达数个 32kHz 周期 ≈ 100µs），高实时性系统请将 `RTCAlarm_IRQn` 优先级设为低于 UART/SPI/ADC 等高速外设，且切勿在 ISR 里 `printf`（官方演示代码仅为直观打印）。
7. **LSI vs LSE 分频值差异**：`LSI_VALUE = 32000`、`LSE_VALUE = 32768`。官方 `RTC_Second_Interrupt` 例程给 LSI 填了 `32767`，而 `PWR_DeepSleep_RTC` 填了 `32000 - 1`；实际工程用 LSI 建议填 `32000 - 1`（并留意内部 RC 温漂），精准走时务必使用 LSE + `32768 - 1`。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `RTC_Second_Interrupt` | LSI 1s 秒中断打印计数 | `RTC_IT_SECIE` + `RTC_IRQHandler` + `LHL_RTC_GetCounter` |
| `RTC_Alarm_Interrupt` | LSI 5s 递增闹钟中断 | `RTC_IT_ALRIE` + `RTCAlarm_IRQHandler` + `Alarm = N - 1` 递增重设 |
| `PWR_DeepSleep_RTC` | DeepSleep2 下 LSI RTC 闹钟 + 按键双唤醒 | `LHL_RTC_ClearPending` + `LHL_EXTI_ClearPending(EXTI_LINE_9)` + 休眠复位计数 |
| `PWR_DeepSleep_LSE` | DeepSleep2 下 LSE 32.768kHz 精准 10s 唤醒 | `LHL_RCC_LSEConfig(ENABLE)` 前置起振与高精度 1Hz 定时 |
| `RCC_LSE` | 外部 32.768kHz 晶振独立验证 | 硬件 LSE 起振排查参考 |
