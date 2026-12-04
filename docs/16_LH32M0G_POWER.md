# POWER 驱动参考（5 种低功耗模式 / PVD 欠压监测 / 备份域控制）

> **说明**：覆盖 `lh32m0g3x_power.h/.c` 的有效 API、5 种电源模式对比（Sleep / DeepSleep1 / DeepSleep2 / Snooze / Shutdown）、PVD 欠压中断、备份域写保护及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_power.h`、`lib/lh32m0g3x_power.c`、`inc/lh32m0g3x_exti.h`、`Device/LH32M0G3x/lh32m0g3x.h` 及全部 8 个 `PWR_*` 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 电源控制单元 **`pPWR`**（挂 APB1，对应 `RCC_APB1ENR_PWREN_Msk`），联控 Cortex-M0+ 内核 `SCB->SCR` 与 `pFLASH->CTRL` |
| **5 种电源模式** | ① **`PWR_MODE_SLEEP`**：普通睡眠（仅停 CPU 时钟，外设与 SRAM/Flash 正常，任意 NVIC 中断秒醒）；<br>② **`PWR_MODE_DEEP_SLEEP_1`**：深度睡眠 1（`SLEEPDEEP=1, LPDS=0, PDM=0`，Flash 自动关断，唤醒更快，串口唤醒支持 ≤ 19200bps）；<br>③ **`PWR_MODE_DEEP_SLEEP_2`**：深度睡眠 2（`SLEEPDEEP=1, LPDS=1, PDM=0`，更低功耗，串口唤醒支持 ≤ 4800bps）；<br>④ **`PWR_MODE_SNOOZE`**：ADC 小睡模式（`SLEEPDEEP=1, LPDS=1, ADC_MSYS_EN=1`，深度休眠期间保留 ADC 子系统运行并在转换完成/错误时唤醒）；<br>⑤ **`PWR_MODE_SHUTDOWN`**：关断模式（`SLEEPDEEP=1, LPDS=1, PDM=1`，极低功耗，**SRAM 丢失，仅能由 NRST 引脚/上电复位重启**） |
| **PVD 欠压检测** | 支持监测 **`PVD_MODE_IOVDD`**（DVDD）或 **`PVD_MODE_AVDD`**（模拟电源），5 档阈值：`2.6V / 2.8V / 3.0V / 3.6V / 4.5V`，输出挂 **`EXTI_LINE_8`** 与 **`PVD_IRQn`** |
| **备份域控制** | `PWR_BackupAccessCmd(ENABLE/DISABLE)` 控制 `pPWR->CR` 的 `DBP` 位，决定是否允许写 RTC / LSE / AON 备份域寄存器 |
| **能力边界** | ① `PWR_MODE_SHUTDOWN` 无法通过 EXTI/RTC/LPTIM 唤醒，退出即冷复位且 SRAM 数据全部丢失；② 实测例程标注 PVD 硬件**无法可靠实现电压恢复边沿检测**（仅适用于掉电/欠压告警）；③ `PWR_MODE_SPECIAL` 已在 V10 驱动中彻底废弃删除；④ 进入 DeepSleep 前必须加启动保护延时（调试阶段防锁死 SWD） |

---

## 2. 硬依赖与资源清单

| 资源项 | 配置与说明 |
| :--- | :--- |
| **时钟源与使能** | `LHL_PWR_SetPowerMode()` 自动使能 `RCC_APB1ENR_FLASHEN_Msk` 与 `RCC_APB1ENR_PWREN_Msk`，并自动调用 `LHL_RCC_Unlock()`；<br>`LHL_PVD_Init()` 自动使能 `RCC_APB1ENR_PWREN_Msk`；<br>**注意**：单独调用 `PWR_BackupAccessCmd()` 前需确保 `RCC_APB1ENR_PWREN_Msk`（以及访问备份域时的 `RCC_APB1ENR_BKPEN_Msk`）已使能 |
| **深度休眠唤醒源与 EXTI 映射** | - 外部引脚（按键 / LPUART RX）：`EXTI_LINE_0 ~ EXTI_LINE_7` → `EXTI0_1_IRQn`(6) / `EXTI2_3_IRQn`(7) / `EXTI4_7_IRQn`(8)<br>- **PVD 欠压**：**`EXTI_LINE_8`** → **`PVD_IRQn`(1)** → `PVD_IRQHandler`<br>- **RTC 闹钟**：**`EXTI_LINE_9`** → **`RTCAlarm_IRQn`(14)** → `RTCAlarm_IRQHandler`<br>- **LPTIM1 定时**：**`EXTI_LINE_10`** → **`LPTIM1_IRQn`(29)**（须同时配置 `EXTI_LINE_10` 上升沿！）<br>- **LPTIM2 定时**：**`EXTI_LINE_11`** → **`LPTIM2_IRQn`(26)**<br>- **ADC0/ADC1 事件（Snooze）**：**`EXTI_LINE_12`** → `EXTI12_13_IRQn`(25) / `ADC0_IRQn`(18) / `ADC1_IRQn`(19)<br>- **DMA 事件**：**`EXTI_LINE_13`** → `EXTI12_13_IRQn`(25) |
| **休眠前 GPIO 功耗控制** | 进入 DeepSleep/Shutdown 前应调用 `LHL_GPIO_DeInit()` 复位未使用引脚，避免悬空输入漏电，仅保留必要唤醒引脚与受控输出 |
| **休眠执行指令** | `LHL_PWR_EnterSleep()` 内部执行 `__LHL_DSB` + `__WFI()` |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 电源模式与 PVD 枚举 / 结构体

```c
typedef enum {
    PWR_MODE_SLEEP          = 0u,   /* 普通睡眠 */
    PWR_MODE_DEEP_SLEEP_1,          /* 深度睡眠 1 (LPDS=0) */
    PWR_MODE_DEEP_SLEEP_2,          /* 深度睡眠 2 (LPDS=1) */
    PWR_MODE_SNOOZE,                /* ADC 小睡模式 (LPDS=1, ADC_MSYS_EN=1) */
    PWR_MODE_SHUTDOWN,              /* 关断模式 (PDM=1，仅 NRST 复位退出) */
} PWR_POWERMODE_t;

typedef enum {
    PVD_TH_2_6V             = 0u,
    PVD_TH_2_8V             = 1u,
    PVD_TH_3_0V             = 2u,
    PVD_TH_3_6V             = 3u,
    PVD_TH_4_5V             = 4u,
} PVD_THRESHOLD_t;

typedef enum {
    PVD_MODE_IOVDD          = 0u,   /* 监测数字 IO 电源 DVDD/IOVDD */
    PVD_MODE_AVDD           = 1u,   /* 监测模拟电源 AVDD */
} PVD_MODE_t;

typedef struct {
    PVD_MODE_t      DetectionSignal;  /* 低电压检测信号选择 */
    PVD_THRESHOLD_t ThresholdVoltage; /* 低电压检测阈值档位 */
    FunctionalState State;            /* ENABLE / DISABLE */
} PVD_InitTypeDef;
```

### 3.2 5 种电源模式底层寄存器位映射（核对 `lh32m0g3x_power.c`）

| 模式枚举 | `FLASH->CTRL.DEEP_SLEEP_AUTO` | `PWR->CR.LPDS` | `PWR->CR.ADC_MSYS_EN` | `PWR->CR.PDM` | `SCB->SCR.SLEEPDEEP` | 唤醒后程序行为 |
| :--- | :---: | :---: | :---: | :---: | :---: | :--- |
| `PWR_MODE_SLEEP` | 0 | 0 | 0 | 0 | 0 | 执行 ISR 后从 `__WFI()` 下条指令继续 |
| `PWR_MODE_DEEP_SLEEP_1` | 1 | 0 | 0 | 0 | 1 | 执行 ISR 后从 `__WFI()` 下条指令继续 |
| `PWR_MODE_DEEP_SLEEP_2` | 1 | 1 | 0 | 0 | 1 | 执行 ISR 后从 `__WFI()` 下条指令继续 |
| `PWR_MODE_SNOOZE` | 1 | 1 | 1 | 0 | 1 | ADC 事件唤醒，从 `__WFI()` 下条指令继续 |
| `PWR_MODE_SHUTDOWN` | 1 | 1 | 0 | 1 | 1 | 仅 NRST/POR 重启，从复位向量重新启动 |

### 3.3 有效函数清单

```c
/* 低功耗休眠 */
void       LHL_PWR_SetPowerMode(PWR_POWERMODE_t mode);      /* 配置休眠模式并默认置位 DBP */
void       LHL_PWR_EnterSleep(void);                        /* 执行 DSB + WFI 立即进入休眠 */

/* 低电压检测 (PVD) */
void       LHL_PVD_Init(PVD_InitTypeDef *PVD_InitStruct);   /* 配置检测源、阈值与使能 */
FlagStatus LHL_PVD_GetFlag(void);                           /* SET: 电压低于阈值；RESET: 高于阈值 */

/* 备份域写保护控制（注意：函数名无 LHL_ 前缀！） */
void       PWR_BackupAccessCmd(FunctionalState NewState);   /* ENABLE: 允许写 RTC/LSE/BKP；DISABLE: 保护 */
```

> **禁用符号警告**：`PWR_MODE_SPECIAL` 已在 `lh32m0g3x_power.h/.c` 中被注释废弃（`deprecated for V10`），**禁止使用**；备份域函数精确名称为 **`PWR_BackupAccessCmd`**（没有 `LHL_` 前缀）。

---

## 4. 标准初始化流水线

```text
1. [开发阶段必加] LHL_Delay_uS(1000000)        // 上电延时 1s~2s，防止立刻进 DeepSleep 导致 SWD 连不上
2. LHL_IWDG_Stop() 或配置足够长周期并周期唤醒喂狗 // 注意：IWDG 在 DeepSleep 下仍继续计数！
3. LHL_GPIO_DeInit()                           // 复位无用引脚降漏电，再初始化唤醒源引脚
4. 配置唤醒源中断：
   ├─ [EXTI 按键/LPUART] LHL_GPIO_SetEXTILine -> LHL_EXTI_Init -> NVIC_EnableIRQ
   ├─ [LPTIM1 定时唤醒]  LHL_LPTIM_Init(LSI/LSE) + LHL_LPTIM_ITConfig + NVIC_EnableIRQ(LPTIM1_IRQn)
   │                     + LHL_EXTI_Init(EXTI_LINE_10, RISING) -> LHL_LPTIM_Start
   ├─ [RTC 闹钟唤醒]     LHL_RTC_Init + LHL_RTC_ITConfig(RTC_IT_ALRIE) + NVIC_EnableIRQ(RTCAlarm_IRQn)
   └─ [PVD 欠压监控]     LHL_PVD_Init -> LHL_EXTI_Init(EXTI_LINE_8, RISING_FALLING) -> NVIC_EnableIRQ(PVD_IRQn)
5. LHL_PWR_SetPowerMode(mode)                  // 设置目标休眠模式（一次设置可多次复用于 while(1)）
6. 休眠前检查：若串口正在打印，等待 UART_FLAG_TEMT == SET；关闭外置 LED/模拟负载
7. LHL_PWR_EnterSleep()                        // 芯片休眠，等待唤醒后从下一行恢复执行
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：DeepSleep2 + 按键 EXTI3 唤醒（含安全防锁死延时）

```c
void PWR_DeepSleep2_Exti3_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;

    /* P0.3 配置为外部按键输入并映射至 EXTI3 */
    GPIO_InitStructure.Pin            = GPIO_PIN_3;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);

    EXTI_InitStructure.Line    = EXTI_LINE_3;
    EXTI_InitStructure.Mode    = EXTI_MODE_INTERRUPT;
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;
    EXTI_InitStructure.LineCmd = ENABLE;
    LHL_EXTI_Init(&EXTI_InitStructure);

    NVIC_SetPriority(EXTI2_3_IRQn, 0);
    NVIC_EnableIRQ(EXTI2_3_IRQn);

    LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2);
}

/* 放入 lh32m0xx_it.c */
void EXTI2_3_IRQHandler(void)
{
    if (LHL_EXTI_GetPending(EXTI_LINE_3) == SET)
    {
        LHL_EXTI_ClearPending(EXTI_LINE_3);
    }
}

/* 主循环中安全休眠：
 * while (LHL_UART_GetFlag(pUART0, UART_FLAG_TEMT) == RESET) {}
 * LHL_PWR_EnterSleep();
 */
```

### 5.2：DeepSleep2 + LPTIM1 周期定时唤醒（10 秒周期，必须同时配 `EXTI_LINE_10`）

```c
void PWR_DeepSleep2_Lptim1_Config(uint16_t period_ms)
{
    LPTIM_InitTypeDef LPTIM_InitStructure;
    EXTI_InitTypeDef  EXTI_InitStructure;

    /* 1. LPTIM1 使用 32kHz LSI / 32 = 1kHz (1ms/tick) */
    LPTIM_InitStructure.Mode        = LPTIM_MODE_TIMER_COUNTER;
    LPTIM_InitStructure.Clock       = LPTIM_CLOCKSOURCE_LSI;
    LPTIM_InitStructure.Prescaler   = LPTIM_PRESCALER_DIV32;
    LPTIM_InitStructure.FreeRunning = DISABLE;
    LHL_LPTIM_Init(pLPTIM1, &LPTIM_InitStructure);

    LHL_LPTIM_ITConfig(pLPTIM1, ENABLE);
    NVIC_SetPriority(LPTIM1_IRQn, 1);
    NVIC_EnableIRQ(LPTIM1_IRQn);

    /* 2. 关键：必须使能 EXTI_LINE_10 上升沿才能将 DeepSleep 唤醒！ */
    EXTI_InitStructure.Line    = EXTI_LINE_10;
    EXTI_InitStructure.Mode    = EXTI_MODE_INTERRUPT;
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_RISING;
    EXTI_InitStructure.LineCmd = ENABLE;
    LHL_EXTI_Init(&EXTI_InitStructure);

    LHL_LPTIM_Start(pLPTIM1, (uint16_t)(period_ms - 1U));
    LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2);
}

/* 放入 lh32m0xx_it.c */
void LPTIM1_IRQHandler(void)
{
    LHL_LPTIM_ClearPending(pLPTIM1);
    LHL_EXTI_ClearPending(EXTI_LINE_10); /* 必须同时清 EXTI_LINE_10 挂起位 */
}
```

### 5.3：PVD 欠压检测中断（监测 IOVDD < 3.0V 触发紧急保护）

```c
/* 全局标志（在 lh32m0xx_lhl.h 中 extern 声明） */
__RW bool g_pvdLowVoltFlag = false;

void PWR_PVD_Config(PVD_MODE_t signal, PVD_THRESHOLD_t threshold)
{
    PVD_InitTypeDef  PVD_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;

    PVD_InitStructure.DetectionSignal  = signal;     /* PVD_MODE_IOVDD 或 PVD_MODE_AVDD */
    PVD_InitStructure.ThresholdVoltage = threshold;  /* 如 PVD_TH_3_0V */
    PVD_InitStructure.State            = ENABLE;
    LHL_PVD_Init(&PVD_InitStructure);

    /* PVD 硬件连接在 EXTI_LINE_8 */
    EXTI_InitStructure.Line    = EXTI_LINE_8;
    EXTI_InitStructure.Mode    = EXTI_MODE_INTERRUPT;
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_RISING_FALLING;
    EXTI_InitStructure.LineCmd = ENABLE;
    LHL_EXTI_Init(&EXTI_InitStructure);

    NVIC_SetPriority(PVD_IRQn, 0);
    NVIC_EnableIRQ(PVD_IRQn);
}

/* 放入 lh32m0xx_it.c */
void PVD_IRQHandler(void)
{
    LHL_EXTI_ClearPending(EXTI_LINE_8);
    g_pvdLowVoltFlag = (LHL_PVD_GetFlag() == SET);
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接 / 协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **PWR + RTC** | `RTC` + `LSE`/`LSI` | `LHL_RTC_Init()` 自动操作备份域并配置闹钟，唤醒走 `RTCAlarm_IRQn`；ISR 中须同时 `LHL_RTC_ClearPending(RTC_FLAG_ALRF)` 与 `LHL_EXTI_ClearPending(EXTI_LINE_9)` | 需先 `PWR_BackupAccessCmd(ENABLE)`（`LHL_RCC_LSEConfig` 和 `LHL_PWR_SetPowerMode` 内部已置位 `DBP`） |
| **PWR + LPTIM** | `LPTIM1` / `LPTIM2` | 定时源必须选低速时钟 **`LPTIM_CLOCKSOURCE_LSI`** 或 **`LPTIM_CLOCKSOURCE_LSE`**（DeepSleep 下 HCLK 停振），且须额外使能 `EXTI_LINE_10`（LPTIM1）或 `EXTI_LINE_11`（LPTIM2） | 中断里必须清两处标志：`LHL_LPTIM_ClearPending()` + `LHL_EXTI_ClearPending(EXTI_LINE_10/11)` |
| **PWR + UART** | `UART0` + `EXTI` | RX 引脚同步映射为 `EXTI` 下降沿（EXTI 优先级高于 UART），睡眠前必须等 `UART_FLAG_TEMT == SET` | 波特率硬限：**DeepSleep1 ≤ 19200bps，DeepSleep2 ≤ 4800bps** |
| **PWR + IWDG** | `IWDG` | **IWDG 在 Sleep/DeepSleep1/2 下不会自动暂停！** 若开启看门狗，休眠周期必须严格小于 IWDG 超时时间，且由 LPTIM/RTC/EXTI 定期唤醒喂狗 | 详见 `17_LH32M0G_IWDG.md` 与 `PWR_DeepSleep_IWDG` 例程 |
| **PWR + ADC (Snooze)** | `ADC0/1` + `EXTI_LINE_12` | 使用 `PWR_MODE_SNOOZE` 可在低功耗期间由 ADC 完成采样并唤醒 CPU | `LHL_PWR_SetPowerMode(PWR_MODE_SNOOZE)` 未配置 `PWR_CR_ADC_MSYS_TSEL_Msk`，如需指定触发条件须额外配置该位域 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **调试防“变砖”守则（极其重要）**：芯片进入 `DEEP_SLEEP_1/2` 或 `SHUTDOWN` 后调试器可能无法附着。**务必在 `main()` 开头加 `LHL_Delay_uS(1000000)` ~ `LHL_Delay_uS(2000000)`**，留出复位后重烧窗口！
2. **SysTick 唤醒误区**：若开启了 `LHL_SysTick_Init()`（1ms 中断），在 **`PWR_MODE_SLEEP`** 模式下每 1ms 就会被 SysTick 唤醒！进入普通 Sleep 前若不希望被 SysTick 打断，请先调用 `LHL_SuspendTick()`，唤醒后再 `LHL_ResumeTick()`。
3. **`LHL_PWR_SetPowerMode()` 的隐式副作用**：源码 `lh32m0g3x_power.c:79` 和 `176` 行每次调用都会执行 **`LHL_RCC_Unlock()`**（且未重新 Lock）并强制设置 **`pPWR->CR |= PWR_CR_DBP_Msk`**（开启备份域写访问）。若系统对 RCC 或备份域有写保护要求，请在休眠唤醒后按需调用 `LHL_RCC_Lock()` 或 `PWR_BackupAccessCmd(DISABLE)`。
4. **`PWR_PVD` 官方例程 Bug 与硬件限制**：官方 `Example/LH32M0G3x/PWR_PVD/lh32m0xx_it.c:101-108` 的 `if/else` 两个分支都误写成了 `pvd_flag = true;`，且 `main.c:57` 注释明确指出硬件**暂时无法实现电压恢复检测**；工程中若需判断电压是否恢复，应在主循环周期轮询 `LHL_PVD_GetFlag() == RESET`。
5. **串口 `printf` 后立刻休眠会丢尾字节**：`printf` 的 `fputc` 若未等移位完成（或配合 DMA 发送时），立刻执行 `LHL_PWR_EnterSleep()` 会导致最后 1~2 字节乱码截断，休眠前务必等待 `LHL_UART_GetFlag(pUART0, UART_FLAG_TEMT) == SET`。
6. **`PWR_MODE_SNOOZE` 未设置 `ADC_MSYS_TSEL`**：`lh32m0g3x_power.c:132-147` 仅置位了 `LPDS` 和 `ADC_MSYS_EN`，未触及 `pPWR->CR` 的 `PWR_CR_ADC_MSYS_TSEL_Msk` (`0x1c00`) 字段，默认保持为 `0`；若应用需要特定 Snooze 触发条件，需按数据手册手动写入 `PWR_CR_ADC_MSYS_TSEL_Pos`。
7. **`PWR_BackupAccessCmd()` 未自动开 `PWREN` 时钟**：若在未调用 `LHL_PWR_SetPowerMode()` 或 `LHL_PVD_Init()` 之前直接调用 `PWR_BackupAccessCmd(ENABLE)`，必须先自行开启 `RCC_APB1PeriphClockCmd(RCC_APB1ENR_PWREN_Msk, ENABLE)`，否则写 `pPWR->CR` 无效。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `PWR_Sleep` | 普通 Sleep + EXTI3 唤醒 | 最简睡眠与按键唤醒流程 |
| `PWR_DeepSleep_EXTI` | DeepSleep1/2 + EXTI3 唤醒 | 深度睡眠基础示例与 `LHL_GPIO_DeInit()` |
| `PWR_DeepSleep_LPTIM` | DeepSleep2 + LPTIM1 10s 周期唤醒 | **`EXTI_LINE_10`** 映射与双清 Pending 写法 |
| `PWR_DeepSleep_RTC` | DeepSleep2 + LSI 驱动 RTC 5s 闹钟唤醒 | `RTCAlarm_IRQHandler` 与 **`EXTI_LINE_9`** 清除 |
| `PWR_DeepSleep_LSE` | DeepSleep2 + LSE 外部晶振 RTC 10s 唤醒 | `LHL_RCC_LSEConfig(ENABLE)` + RTC 低功耗组合 |
| `PWR_DeepSleep_LPUART` | DeepSleep2 + UART0 RX(EXTI4) 串口唤醒 | 波特率限制与 EXTI/UART 优先级配合 |
| `PWR_DeepSleep_IWDG` | DeepSleep2 + IWDG 10s 监控 + 按键喂狗 | 深度休眠下 IWDG 持续运行与超时复位验证 |
| `PWR_PVD` | PVD IOVDD 4.5V 欠压监控 | `LHL_PVD_Init()` + `EXTI_LINE_8` + `PVD_IRQn` |
| `PWR_Shutdown` | Shutdown 关断模式 | 验证仅能由 NRST 重启且 SRAM 数据丢失 |
