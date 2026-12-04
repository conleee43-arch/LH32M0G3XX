# EXTI 驱动参考（外部中断 / 事件控制器与低功耗唤醒路由）

> **说明**：覆盖 `lh32m0g3x_exti.h/.c` 全部 API、外部线 0~7 与内部唤醒线 8~13 映射、NVIC 共享中断分组、软件中断及 DeepSleep 唤醒清标志流程。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_exti.h`、`lib/lh32m0g3x_exti.c`、`lh32m0g3x_lhl_config.h` 及 `GPIO_EXTI`、`PWR_DeepSleep_EXTI`、`PWR_PVD`、`PWR_DeepSleep_LPUART` 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 单实例 **`pEXTI`**（配合 `pINT_SEL` 端口选择寄存器） |
| **中断/事件线总数** | 共 **14 条独立线（`EXTI_LINE_0` ~ `EXTI_LINE_13`）**：<br>• **Line 0~7**：映射自 GPIO 引脚 `P0.n / P1.n / P2.n`（每条线三选一）<br>• **Line 8~13**：固定连接片上内部低功耗唤醒事件源（PVD、RTC 闹钟、LPTIM1/2、ADC0/1、DMA） |
| **输出模式** | 2 种模式：`EXTI_MODE_INTERRUPT`（写 `IMR`，产生 NVIC 中断请求）与 `EXTI_MODE_EVENT`（写 `EMR`，产生 CPU 事件唤醒 `WFE`） |
| **边沿触发方式** | 上升沿（`EXTI_TRIGGER_RISING`）、下降沿（`EXTI_TRIGGER_FALLING`）、双边沿（`EXTI_TRIGGER_RISING_FALLING`） |
| **软件触发能力** | 支持 `LHL_EXTI_GenerateSWI()` 写 `SWIER` 寄存器软件置位中断挂起（需对应 `IMR`/`EMR` 已使能） |
| **低功耗能力** | **核心唤醒网关**：DeepSleep1 / DeepSleep2 模式下，外部 GPIO 边沿、UART RX 起始位、PVD、RTC 闹钟、LPTIM1/2 均需通过对应 EXTI 线唤醒内核 |
| **能力边界** | ① **无电平触发模式**（仅支持边沿触发）；② **无硬件消抖滤波器**（机械按键必须配合施密特触发器 + 软件/定时器消抖）；③ 同一编号的 GPIO 线在 `P0`/`P1`/`P2` 间互斥（如不能同时用 `P0.3` 和 `P1.3` 触发 `EXTI_LINE_3`）；④ 多数 EXTI 线共享 NVIC 入口，ISR 中必须逐一判别 `LHL_EXTI_GetPending()` |

---

## 2. 硬依赖与资源清单

### 2.1 EXTI 全 14 条线映射与 NVIC 共享分组表

| EXTI 线枚举（位掩码） | 触发源 | 对应 NVIC 中断号（IRQn） | 中断服务函数（ISR） | 备注 |
| :--- | :--- | :--- | :--- | :--- |
| `EXTI_LINE_0` (`0x0001`)<br>`EXTI_LINE_1` (`0x0002`) | `P0.0/P1.0/P2.0`<br>`P0.1/P1.1/P2.1` | `EXTI0_1_IRQn` (6) | `EXTI0_1_IRQHandler` | 2 线共享，需先调 `LHL_GPIO_SetEXTILine` |
| `EXTI_LINE_2` (`0x0004`)<br>`EXTI_LINE_3` (`0x0008`) | `P0.2/P1.2/P2.2`<br>`P0.3/P1.3/P2.3` | `EXTI2_3_IRQn` (7) | `EXTI2_3_IRQHandler` | 2 线共享；`P2.3` 默认 SWCLK 慎用 |
| `EXTI_LINE_4` (`0x0010`)<br>`EXTI_LINE_5` (`0x0020`)<br>`EXTI_LINE_6` (`0x0040`)<br>`EXTI_LINE_7` (`0x0080`) | `P0.4/P1.4/P2.4`<br>`P0.5/P1.5`<br>`P0.6/P1.6`<br>`P0.7/P1.7` | `EXTI4_7_IRQn` (8) | `EXTI4_7_IRQHandler` | 4 线共享；`P2.4` 默认 SWDIO 慎用；`P2` 无 Pin 5~7 |
| `EXTI_LINE_8` (`0x0100`) | **PVD** 电压低于阈值输出 | `PVD_IRQn` (1) | `PVD_IRQHandler` | 需配合 `LHL_PVD_Init()` |
| `EXTI_LINE_9` (`0x0200`) | **RTC 闹钟事件** | `RTCAlarm_IRQn` (14) | `RTCAlarm_IRQHandler` | DeepSleep RTC 闹钟唤醒必配（上升沿） |
| `EXTI_LINE_10` (`0x0400`)<br>`EXTI_LINE_11` (`0x0800`) | **LPTIM1 触发事件**<br>**LPTIM2 触发事件** | `EXTI10_11_IRQn` (24) | `EXTI10_11_IRQHandler` | DeepSleep LPTIM 唤醒必配（与 `LPTIM1/2_IRQn` 区分） |
| `EXTI_LINE_12` (`0x1000`)<br>`EXTI_LINE_13` (`0x2000`) | **ADC0/ADC1 错误或数据就绪**<br>**DMA 所有通道中断逻辑或** | `EXTI12_13_IRQn` (25) | `EXTI12_13_IRQHandler` | 2 线共享内部事件 |

### 2.2 硬件依赖

| 资源项 | 依赖说明 |
| :--- | :--- |
| **外设时钟** | `pEXTI` 寄存器常驻系统总线，`LHL_EXTI_Init()` 无需单独开 RCC 外设时钟；使用 GPIO 线 0~7 时需先通过 `LHL_GPIO_Init()` 开启 GPIO AHB 时钟 |
| **GPIO 端口选择器** | 使用 `EXTI_LINE_0`~`7` 必须调用 `LHL_GPIO_SetEXTILine(pGPIOx, GPIO_PIN_n)` 写入 `pINT_SEL->INT_SEL`（默认全 0 指向 `pGPIO0`） |
| **NVIC 优先级位宽** | Cortex-M0+ 仅实现 **2-bit 优先级**（`__NVIC_PRIO_BITS = 2`，有效优先级数值 `0`~`3`，`0` 为最高优先级） |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 枚举与初始化结构体

```c
typedef enum {
    EXTI_LINE_0  = 0x0001u,  /* GPIO Pin 0 */
    EXTI_LINE_1  = 0x0002u,  /* GPIO Pin 1 */
    EXTI_LINE_2  = 0x0004u,  /* GPIO Pin 2 */
    EXTI_LINE_3  = 0x0008u,  /* GPIO Pin 3 */
    EXTI_LINE_4  = 0x0010u,  /* GPIO Pin 4 */
    EXTI_LINE_5  = 0x0020u,  /* GPIO Pin 5 */
    EXTI_LINE_6  = 0x0040u,  /* GPIO Pin 6 */
    EXTI_LINE_7  = 0x0080u,  /* GPIO Pin 7 */
    EXTI_LINE_8  = 0x0100u,  /* PVD 电压低于阈值输出 */
    EXTI_LINE_9  = 0x0200u,  /* RTC 闹钟事件 */
    EXTI_LINE_10 = 0x0400u,  /* LPTIMER1 触发事件输出 */
    EXTI_LINE_11 = 0x0800u,  /* LPTIMER2 触发事件输出 */
    EXTI_LINE_12 = 0x1000u,  /* ADC0/ADC1 错误或数据就绪输出 */
    EXTI_LINE_13 = 0x2000u,  /* DMA 所有通道中断逻辑或 */
} EXTI_LINE_t;

typedef enum {
    EXTI_MODE_INTERRUPT         = 0x00u,  /* 映射至 IMR 偏移 */
    EXTI_MODE_EVENT             = 0x04u,  /* 映射至 EMR 偏移 */
} EXTI_Mode_t;

typedef enum {
    EXTI_TRIGGER_RISING         = 0x08u,  /* 映射至 RTSR 偏移 */
    EXTI_TRIGGER_FALLING        = 0x0Cu,  /* 映射至 FTSR 偏移 */
    EXTI_TRIGGER_RISING_FALLING = 0x10u,  /* 同时写 RTSR 与 FTSR */
} EXTI_TRIGGER_t;

typedef struct {
    EXTI_LINE_t     Line;      /* EXTI_LINE_0 ~ EXTI_LINE_13（底层按位操作，也可强转后按位或） */
    EXTI_Mode_t     Mode;      /* EXTI_MODE_INTERRUPT / EXTI_MODE_EVENT */
    EXTI_TRIGGER_t  Trigger;   /* 上升沿 / 下降沿 / 双边沿 */
    FunctionalState LineCmd;   /* ENABLE / DISABLE */
    uint8_t         Reserved;
} EXTI_InitTypeDef;
```

### 3.2 有效函数清单

```c
void     LHL_EXTI_DeInit(void);                         /* 清零 IMR/EMR/RTSR/FTSR，并写 0xFFFF 清全部 PR */
void     LHL_EXTI_Init(EXTI_InitTypeDef* EXTI_Init);    /* 配置指定线的模式、触发沿和使能状态 */
void     LHL_EXTI_GenerateSWI(EXTI_LINE_t EXTI_LINE_x); /* 写 SWIER 产生软件触发中断/事件 */
ITStatus LHL_EXTI_GetPending(EXTI_LINE_t EXTI_LINE_x);  /* 读 PR 挂起状态（.c 返回 FlagStatus，同源别名） */
void     LHL_EXTI_ClearPending(EXTI_LINE_t EXTI_LINE_x);/* 写 1 清除 PR 挂起位（切勿用 |= 操作 PR！） */
```

> **禁用/异常符号提示**：本模块全部 5 个 `.h` 声明均已在 `.c` 中完整实现，无死链函数。注意 `LHL_EXTI_GetPending` 在 `.h` 声明返回 `ITStatus`、`.c` 定义返回 `FlagStatus`，因 `lh32m0g3x_lhl_config.h` 将两者定义在同一匿名枚举的 `typedef` 中，编译完全等价。

---

## 4. 标准初始化流水线

```text
[分支 A：GPIO 外部引脚中断（EXTI_LINE_0 ~ 7）]
1. LHL_GPIO_Init() 配引脚为 GPIO_MODE_INPUT + SchmittTrigger = ENABLE + 合适 Pull（或带输入缓冲的复用脚）
2. LHL_GPIO_SetEXTILine(pGPIOx, GPIO_PIN_n)         // 将该端口 Pin n 路由到 EXTI_LINE_n
3. LHL_EXTI_Init(&extiInit)                         // 配置 Line / Mode / Trigger / ENABLE
4. LHL_EXTI_ClearPending(EXTI_LINE_n)               // 推荐：开 NVIC 前清掉初始化/切换引脚产生的毛刺挂起位
5. NVIC_SetPriority(EXTIx_y_IRQn, prio) -> NVIC_EnableIRQ(EXTIx_y_IRQn)

[分支 B：内部低功耗唤醒源（EXTI_LINE_8 ~ 13）]
1. 先初始化源外设（PVD / RTC / LPTIM1 / LPTIM2 / ADC / DMA）并开启其输出事件/中断
2. 无需调用 LHL_GPIO_SetEXTILine()！直接 LHL_EXTI_Init() 配置 EXTI_LINE_8~13（通常配 EXTI_TRIGGER_RISING）
3. LHL_EXTI_ClearPending(EXTI_LINE_x) -> 配置对应 NVIC 中断（PVD_IRQn / RTCAlarm_IRQn / EXTI10_11_IRQn / EXTI12_13_IRQn）
4. [休眠唤醒场景] LHL_PWR_SetPowerMode(...) -> LHL_PWR_EnterSleep()，在 ISR 中同时清除 EXTI PR 与源外设标志！
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：双按键共享中断线（`P0.2` + `P1.3` 共享 `EXTI2_3_IRQn`）

```c
__RW uint32_t g_key2Cnt = 0;
__RW uint32_t g_key3Cnt = 0;

void EXTI_DualKey_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;

    /* 1. 配置 P0.2 -> EXTI_LINE_2 */
    GPIO_InitStructure.Pin            = GPIO_PIN_2;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_2mA;
    GPIO_InitStructure.Pull           = GPIO_PULLUP;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_2);

    /* 2. 配置 P1.3 -> EXTI_LINE_3（不同 Pin 编号，可与 P0.2 共存） */
    GPIO_InitStructure.Pin            = GPIO_PIN_3;
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);
    LHL_GPIO_SetEXTILine(pGPIO1, GPIO_PIN_3);

    /* 3. 配置 EXTI 下降沿中断 */
    EXTI_InitStructure.Mode    = EXTI_MODE_INTERRUPT;
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;
    EXTI_InitStructure.LineCmd = ENABLE;

    EXTI_InitStructure.Line = EXTI_LINE_2;
    LHL_EXTI_Init(&EXTI_InitStructure);
    EXTI_InitStructure.Line = EXTI_LINE_3;
    LHL_EXTI_Init(&EXTI_InitStructure);

    /* 4. 清除配置期毛刺挂起位再开 NVIC */
    LHL_EXTI_ClearPending(EXTI_LINE_2);
    LHL_EXTI_ClearPending(EXTI_LINE_3);
    NVIC_SetPriority(EXTI2_3_IRQn, 2);
    NVIC_EnableIRQ(EXTI2_3_IRQn);
}

/* 放入 lh32m0xx_it.c：共享中断必须逐线判断、逐线清除 */
void EXTI2_3_IRQHandler(void)
{
    if (LHL_EXTI_GetPending(EXTI_LINE_2) == SET)
    {
        LHL_EXTI_ClearPending(EXTI_LINE_2);
        g_key2Cnt++;
    }
    if (LHL_EXTI_GetPending(EXTI_LINE_3) == SET)
    {
        LHL_EXTI_ClearPending(EXTI_LINE_3);
        g_key3Cnt++;
    }
}
```

### 5.2：DeepSleep2 外部按键唤醒（带防锁死上电延时与清标志）

```c
__RW bool g_extiWokeUp = false;

void EXTI_DeepSleepWakeup_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;

    /* P0.3 作为唤醒源 */
    GPIO_InitStructure.Pin            = GPIO_PIN_3;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_2mA;
    GPIO_InitStructure.Pull           = GPIO_PULLUP;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);

    EXTI_InitStructure.Line    = EXTI_LINE_3;
    EXTI_InitStructure.Mode    = EXTI_MODE_INTERRUPT;
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;
    EXTI_InitStructure.LineCmd = ENABLE;
    LHL_EXTI_Init(&EXTI_InitStructure);
    LHL_EXTI_ClearPending(EXTI_LINE_3);

    NVIC_SetPriority(EXTI2_3_IRQn, 0);
    NVIC_EnableIRQ(EXTI2_3_IRQn);

    /* 预设休眠模式（DeepSleep2 功耗最低，支持 EXTI 唤醒） */
    LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2);
}

/* 休眠调用序列（注意：main() 上电初期应加 LHL_Delay_uS(1000000) 防 SWD 连不上）：
 * g_extiWokeUp = false;
 * while (LHL_UART_GetFlag(pUART0, UART_FLAG_TEMT) == RESET); // 若刚打过日志先等发完
 * LHL_PWR_EnterSleep();                                      // 唤醒后先执行 ISR，再回到此处继续
 */

/* 放入 lh32m0xx_it.c */
void EXTI2_3_IRQHandler(void)
{
    if (LHL_EXTI_GetPending(EXTI_LINE_3) == SET)
    {
        LHL_EXTI_ClearPending(EXTI_LINE_3); /* 必须清除，否则会反复进 ISR 且无法再休眠 */
        g_extiWokeUp = true;
    }
}
```

### 5.3：软件触发 EXTI 中断（可用于从高优先级任务派发低优先级软件中断）

```c
void EXTI_SoftTrigger_Init(void)
{
    EXTI_InitTypeDef EXTI_InitStructure;

    /* 选用未绑定物理按键的 EXTI_LINE_0 作为软件中断通道 */
    EXTI_InitStructure.Line    = EXTI_LINE_0;
    EXTI_InitStructure.Mode    = EXTI_MODE_INTERRUPT;
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_RISING;
    EXTI_InitStructure.LineCmd = ENABLE;
    LHL_EXTI_Init(&EXTI_InitStructure);
    LHL_EXTI_ClearPending(EXTI_LINE_0);

    NVIC_SetPriority(EXTI0_1_IRQn, 3); /* 最低优先级，适合延迟下半部处理 */
    NVIC_EnableIRQ(EXTI0_1_IRQn);
}

/* 触发方式：LHL_EXTI_GenerateSWI(EXTI_LINE_0);
 * 注意：EXTI0_1_IRQHandler 中同样必须调用 LHL_EXTI_ClearPending(EXTI_LINE_0)！
 */
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **EXTI + PWR** | `PWR`（DeepSleep1/2） | `EXTI_LINE_0~7` 负责引脚唤醒，`EXTI_LINE_8~11` 负责 PVD/RTC/LPTIM 唤醒 | 唤醒后 **必须清 `EXTI` PR 标志**；若带串口打印，进 `LHL_PWR_EnterSleep()` 前必须等 `UART_FLAG_TEMT == SET` |
| **EXTI + UART (LPUART)** | `UART0` + `PWR` | UART RX 引脚（如 `P1.4`）同时复用 `SIN0` 并绑定 `EXTI_LINE_4` 下降沿，EXTI 优先级设高于 UART（0 vs 1）；唤醒 ISR 中先 `NVIC_DisableIRQ(EXTI4_7_IRQn)` 屏蔽数据帧边沿干扰，帧收完后再清 EXTI 挂起 + 清 NVIC 挂起 + 重新使能 | 详见 [10_LH32M0G_UART.md](file:///C:/LH32M0G/LHL_FW_LH32M0_V4.0.0/docs/10_LH32M0G_UART.md) 与 `PWR_DeepSleep_LPUART` 例程 |
| **EXTI + PVD** | `PWR(PVD)` | 固定走 `EXTI_LINE_8` → `PVD_IRQn` (`PVD_IRQHandler`) | ISR 中必须调用 `LHL_EXTI_ClearPending(EXTI_LINE_8)` 清除中断挂起 |
| **EXTI + RTC** | `RTC` | RTC 闹钟事件固定走 `EXTI_LINE_9`（上升沿）→ `RTCAlarm_IRQn`（`LHL_RTC_ITConfig(RTC_IT_ALRIE, ENABLE)` 内部会自动置位 `EXTI_LINE_9` 的 `RTSR`/`IMR`） | `LHL_RTC_ClearPending(RTC_FLAG_ALRF)` 内部会自动清 `EXTI_LINE_9`；官方休眠例程亦会显式再调 `LHL_EXTI_ClearPending(EXTI_LINE_9)` 双重保险 |
| **EXTI + LPTIM** | `LPTIM1` / `LPTIM2` | 固定走 `EXTI_LINE_10`（LPTIM1）和 `EXTI_LINE_11`（LPTIM2）；DeepSleep 下配置 `EXTI_LINE_10/11` 上升沿唤醒并使能 `LPTIM1/2_IRQn`（或 `EXTI10_11_IRQn`） | ISR 中需**同时清除** `LHL_LPTIM_ClearPending(pLPTIMx)` 与 `LHL_EXTI_ClearPending(EXTI_LINE_10/11)` |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **只配 `LHL_EXTI_Init()` 忘了调 `LHL_GPIO_SetEXTILine()`**：`pINT_SEL->INT_SEL` 复位默认为全 0（全部映射到 `pGPIO0`）。如果你把按键接在 `P1.x` 或 `P2.x` 却忘了调用 `LHL_GPIO_SetEXTILine(pGPIO1, GPIO_PIN_x)`，中断永远不会触发！
2. **`LineCmd = DISABLE` 不会清除另一模式位和边沿配置**：查看 `lh32m0g3x_exti.c` 第 54~60 行，当 `LineCmd == DISABLE` 时，函数仅根据当前传入的 `EXTI_Init->Mode` 清除 `IMR` **或** `EMR` 的对应位，不碰 `RTSR`/`FTSR`。因此动态关闭一条中断线时，务必确保传入的 `Mode` 与使能时一致。
3. **动态重映射引脚或上电初始化产生的虚假挂起位**：修改 `GPIO` 方向、上下拉或 `INT_SEL` 映射时可能产生一次假边沿置位 `pEXTI->PR`。开启 `NVIC_EnableIRQ()` 前务必先调用 `LHL_EXTI_ClearPending(EXTI_LINE_x)`（必要时加 `NVIC_ClearPendingIRQ(...)`）。
4. **`EXTI_LINE_x` 切勿与 `GPIO_PIN_x` 混用**：虽然 `EXTI_LINE_0~7` 数值恰好与 `GPIO_PIN_0~7` 相同（`0x0001`~`0x0080`），但类型不同（`EXTI_LINE_t` vs `uint16_t`），且 `EXTI_LINE_8~13` 是内部外设事件线，严禁传入 `LHL_GPIO_SetEXTILine()`。
5. **`LHL_EXTI_GenerateSWI()` 需要先使能 `IMR` 或 `EMR`**：该函数仅置位 `pEXTI->SWIER`，若未先通过 `LHL_EXTI_Init()` 使能该线的 `IMR`/`EMR`，不会触发 NVIC 中断；触发后 `PR` 会被置位，必须在 ISR 中调用 `LHL_EXTI_ClearPending()` 清除，否则会无限重复进中断。
6. **低功耗唤醒防“变砖”守则**：任何开启 DeepSleep 的工程（如 `PWR_DeepSleep_EXTI`），在 `main()` 入口进入休眠逻辑前必须保留上电软延时（如 `LHL_Delay_uS(1000000)`），否则芯片上电瞬间即进休眠关闭 SWD 时钟，导致下载器无法重新连接。
7. **`PWR_PVD` 例程 ISR 小陷阱**：官方 `PWR_PVD/lh32m0xx_it.c` 第 101~108 行 `if/else` 分支均写了 `pvd_flag = true;`（且 `main.c` 注释标明暂时无法实现恢复检测），移植 PVD 掉电检测时不要照抄 `else` 分支。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `GPIO_EXTI` | P0.3 下降沿按键中断翻转 LED | GPIO + `LHL_GPIO_SetEXTILine` + `LHL_EXTI_Init` + `EXTI2_3_IRQHandler` 标准流程 |
| `PWR_DeepSleep_EXTI` | DeepSleep1/2 下 P0.3 EXTI3 唤醒 | 低功耗模式配置、唤醒 ISR 清标志与上电保护延时 |
| `PWR_DeepSleep_LPUART` | UART0 RX(`P1.4`) 复用 EXTI4 唤醒 | 串口与 EXTI 共用引脚时的优先级与动态屏蔽/重开机制 |
| `PWR_PVD` | 内部 `EXTI_LINE_8` 电源监测中断 | 内部 EXTI 线（无需 `SetEXTILine`）+ `PVD_IRQn` 用法 |
| `PWR_DeepSleep_RTC` | 内部 `EXTI_LINE_9` RTC 闹钟唤醒 | `EXTI_LINE_9` 上升沿唤醒与双标志清除 |
| `PWR_DeepSleep_LPTIM` | 内部 `EXTI_LINE_10/11` LPTIM 唤醒 | `EXTI10_11_IRQn` 唤醒与低功耗定时协同 |
