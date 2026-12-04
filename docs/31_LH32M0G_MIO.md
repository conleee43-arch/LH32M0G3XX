# MIO 驱动参考（可编程多功能 IO、模拟 UART 与自定义串行协议驱动）

> **说明**：覆盖 `lh32m0g3x_mio.h/.c` 与 `sdk_mio_common.h` 的工作原理、`MIO_D0~D3` 端口映射、Timer 单脉冲/PWM、模拟第 3 路 UART、自定义同步串行外设（如 TM1622B LCD 驱动）实现方式及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_mio.h`、`inc/sdk_mio_common.h`、`lib/lh32m0g3x_mio.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及 3 个 MIO 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **架构本质** | **类 FlexIO 可编程多功能 IO 引擎**，由 **Timer（定时器）+ Shifter（32-bit 移位寄存器）+ 内部引脚矩阵（`MIO_D0~D3`）+ 内部/外部（XLINK）触发路由** 组成，可用纯硬件时序模拟标准或非标通信外设 |
| **硬件资源规模** | SDK 枚举与控制接口开放 **2 个 Timer（`MIO_TIMER_0` / `MIO_TIMER_1`）**、**2 个 32-bit Shifter（`MIO_SHIFTER_0` / `MIO_SHIFTER_1`）**、**4 个逻辑引脚通道（`MIO_PIN_0~3` 对应 `MIO_D0~D3`）**（注：运行期可读 `MIO->PARAM` 查询芯片硬件实际数量） |
| **内置与可扩展玩法** | ① **模拟第 3 路 UART**（SDK 提供现成 `LHL_MIO_UARTInit/Transmit/Receive`）；② **可编程硬件定时/单脉冲/PWM**（16-bit 计数、双 8-bit 波特率计数、双 8-bit PWM）；③ **自定义串行协议驱动**（SPI 主/从、I2C、TM1622B/HT1621 3 线 LCD、WS2812 等非标位宽同步/异步时序） |
| **缓冲位序变换** | 硬件自带 4 套 Shifter 缓冲视图：`SHIFTBUF`（原序）、`SHIFTBUFBIS`（32-bit 位反转，MSB 先行利器）、`SHIFTBUFBYS`（字节反转，UART 8-bit 接收直读低字节）、`SHIFTBUFBBS`（位+字节双反转） |
| **能力边界** | ① **全双工模拟 UART 会耗尽全部 2 Timer + 2 Shifter**，且仅固定 8N1、无硬件校验、分频器 8-bit 上限约束低波特率；② **无独立 DMAMUX 请求源**（`DMAMUX_REQ_SRC_t` 中无 MIO 项）；③ **`lh32m0g3x_mio.h` 残留大量未实现的旧版 `MIO_*` 声明，仅 `LHL_MIO_*` 有效** |

---

## 2. 硬依赖与资源清单

| 资源项 | MIO 精确规格 |
| :--- | :--- |
| **寄存器指针（极重要！）** | 必须使用 **`MIO`**（定义于 `lh32m0g3x_mio.h`：`#define MIO ((MIO_Type *)MIO_BASE)`，基址 `0x40018000`）。**切勿使用 `lh32m0g3x.h` 中的 `pMIO`**（其强转类型 `MIO_TypeDef` 已注释不存在，会导致编译报错！） |
| **时钟源与使能** | `PCLK2`（APB2，`RCC_APB2ENR_MIOEN_Msk`；调用 `LHL_MIO_Init()` 自动使能时钟、执行软件复位并置位 `MIO_CTRL_MIOEN_MASK`） |
| **`MIO_D0` (`MIO_PIN_0`) 全端口 AF4** | `P0.0` (`GPIO0_0_AF_MIO_D0`)、`P0.4` (`GPIO0_4_AF_MIO_D0`)、`P1.0` (`GPIO1_0_AF_MIO_D0`)、`P1.4` (`GPIO1_4_AF_MIO_D0`)、`P2.0` (`GPIO2_0_AF_MIO_D0`)、`P2.4` (`GPIO2_4_AF_MIO_D0`, 占用 SWDIO 慎用) |
| **`MIO_D1` (`MIO_PIN_1`) 全端口 AF4** | `P0.1` (`GPIO0_1_AF_MIO_D1`)、`P0.5` (`GPIO0_5_AF_MIO_D1`)、`P1.1` (`GPIO1_1_AF_MIO_D1`)、`P1.5` (`GPIO1_5_AF_MIO_D1`)、`P2.1` (`GPIO2_1_AF_MIO_D1`) |
| **`MIO_D2` (`MIO_PIN_2`) 全端口 AF4** | `P0.2` (`GPIO0_2_AF_MIO_D2`)、`P0.6` (`GPIO0_6_AF_MIO_D2`)、`P1.2` (`GPIO1_2_AF_MIO_D2`)、`P1.6` (`GPIO1_6_AF_MIO_D2`)、`P2.2` (`GPIO2_2_AF_MIO_D2`) |
| **`MIO_D3` (`MIO_PIN_3`) 全端口 AF4** | `P0.3` (`GPIO0_3_AF_MIO_D3`)、`P0.7` (`GPIO0_7_AF_MIO_D3`)、`P1.3` (`GPIO1_3_AF_MIO_D3`)、`P1.7` (`GPIO1_7_AF_MIO_D3`)、`P2.3` (`GPIO2_3_AF_MIO_D3`, 占用 SWCLK 慎用) |
| **引脚互斥约束** | 同一 `MIO_Dx` 通道在全芯片范围内**同一时刻只应绑定到 1 个物理 GPIO 引脚**（避免多个输入引脚竞争同一内部信号线）；输入脚配 `GPIO_MODE_INPUT + SchmittTrigger=ENABLE`，输出脚配 `GPIO_MODE_OUTPUT_PP` |
| **外部硬件触发** | 来自 `XLINK`：`XLINK0_OUTPUT_MIO_TRIGGER_IN0` / `XLINK0_OUTPUT_MIO_TRIGGER_IN1`（配 `MIO_TIM_TRIG_SRC_EXTERNAL` + `MIO_TIM_TRIG_XLINK(0/1)`） |
| **NVIC 中断** | `MIO_IRQn`(16) → `MIO_IRQHandler`（Shifter0/1 状态/错误与 Timer0/1 状态全部共享此中断） |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 Timer / Shifter / UART 核心结构体与关键枚举

```c
/* 资源索引与触发源构造宏 */
typedef enum { MIO_TIMER_0 = 0u, MIO_TIMER_1 = 1u }     MIO_TIMER_t;
typedef enum { MIO_SHIFTER_0 = 0u, MIO_SHIFTER_1 = 1u } MIO_SHIFTER_t;
typedef enum { MIO_PIN_0 = 0u, MIO_PIN_1, MIO_PIN_2, MIO_PIN_3 } MIO_PIN_t;

#define MIO_TIM_TRIG_PIN(x)    (((uint32_t)(x) & 0xFF) << 1U)        /* 内部触发：MIO_Dx 引脚 */
#define MIO_TIM_TRIG_SHIFT(x)  ((((uint32_t)(x) & 0xFF) << 2U) | 1U) /* 内部触发：Shifter x 状态 */
#define MIO_TIM_TRIG_TIMER(x)  (((uint8_t)(x) << 2U) | 0x3U)         /* 内部触发：Timer x 输出 */
#define MIO_TIM_TRIG_XLINK(x)  ((uint8_t)(x))                        /* 外部触发：XLINK 通道 x */

/* 1. Timer 配置结构体 */
typedef struct {
    uint8_t             Trigger_Select;           /* MIO_TIM_TRIG_PIN/SHIFT/TIMER/XLINK(x) */
    MIO_TIM_TRIG_POL_t  Trigger_Polarity;         /* MIO_TIM_TRIG_ACTIVE_HIGH / _LOW */
    MIO_TIM_TRIG_SRC_t  Trigger_Source;           /* MIO_TIM_TRIG_SRC_EXTERNAL(XLINK) / _INTERNAL */
    MIO_PIN_CONFIG_t    Pin_Config;               /* MIO_PIN_OUTPUT_DISABLED / _OPENDRAIN_OR_BIDIRECTION_ENABLED /
                                                     _BIDIRECTION_ENABLED / _OUTPUT_ENABLED */
    MIO_PIN_t           Pin_Select;               /* MIO_PIN_0 ~ MIO_PIN_3 */
    MIO_PIN_POL_t       Pin_Polarity;             /* MIO_PIN_ACTIVE_HIGH / _LOW */
    MIO_TIM_MODE_t      Timer_Mode;               /* MIO_TIM_DISABLED / _DUAL_8BIT_BAUD / _DUAL_8BIT_PWM / _SINGLE_16BIT */
    MIO_TIM_OUTPUT_t    Timer_Output;             /* MIO_TIM_OUTPUT_HIGH / _LOW / _HIGH_ON_RESET / _LOW_ON_RESET */
    MIO_TIM_CLK_t       Timer_Decrement_Clock;    /* MIO_TIM_MIO_CLOCK / _TRIGGER_INPUT / _PIN_INPUT / _TRIGGER_INPUT_EQUAL_SHIFT_CLOCK */
    MIO_TIM_RESET_t     Timer_Reset_Condition;    /* MIO_TIM_RST_NEVER / _PIN_EQUAL_OUTPUT / _TRIGGER_EQUAL_OUTPUT /
                                                     _PIN_RISING_EDGE / _TRIGGER_RISING_EDGE / _TRIGGER_BOTH_EDGE */
    MIO_TIM_DISABLE_t   Timer_Disable_Condition;  /* MIO_TIM_DIS_NEVER / _PRE_TIMER_DISABLE / _COMPARE /
                                                     _COMPARE_AND_TRIGGER_LOW / _PIN_BOTH_EDGE / ... */
    MIO_TIM_ENABLE_t    Timer_Enable_Condition;   /* MIO_TIM_ENA_ALWAYS / _PRE_TIMER_ENABLE / _TRIGGER_HIGH /
                                                     _TRIGGER_HIGH_AND_PIN_HIGH / _PIN_RISING_EDGE / _TRIGGER_RISING_EDGE / _TRIGGER_BOTH_EDGE */
    MIO_TIM_STOP_BIT_t  Timer_StopBit_Condition;  /* MIO_TIM_STOP_BIT_DISABLED / _ENABLED_ON_COMPARE / _ON_DISABLE / _ON_COMPARE_AND_DISABLE */
    MIO_TIM_START_BIT_t Timer_StartBit_Condition; /* MIO_TIM_START_BIT_DISABLED / _ENABLED */
    uint8_t             Reserved[2];
    uint32_t            Timer_Compare;            /* 16-bit 比较值（见下方模式公式） */
} MIO_TIM_InitTypedef;

/* 2. Shifter 配置结构体 */
typedef struct {
    MIO_TIMER_t             Shifter_Timer;          /* 绑定的移位时钟源：MIO_TIMER_0 / _1 */
    MIO_SHIFTER_TIM_POL_t   Shifter_Timer_Polarity; /* MIO_SHFT_TIM_POL_POS(上升沿) / _NEG(下降沿) */
    MIO_PIN_t               Shifter_Pin;            /* 数据引脚：MIO_PIN_0 ~ MIO_PIN_3 */
    MIO_PIN_CONFIG_t        Shifter_Pin_Config;     /* 同上 MIO_PIN_CONFIG_t */
    MIO_PIN_POL_t           Shifter_Pin_Polarity;   /* MIO_PIN_ACTIVE_HIGH / _LOW */
    MIO_SHIFTER_MODE_t      Shifter_Mode;           /* MIO_SHFT_MODE_DISABLED / _RECEIVE / _TRANSMIT / _MATCH */
    MIO_SHIFTER_INPUT_SRC_t Shifter_Input;          /* MIO_SHFT_INPUT_PIN / _NEXT_OUTPUT */
    MIO_SHIFTER_STOP_BIT_t  Shifter_Stop;           /* MIO_SHFT_STOP_BIT_DISABLED / _LOW / _HIGH */
    MIO_SHIFTER_START_BIT_t Shifter_Start;          /* MIO_SHFT_START_BIT_DISABLED_AND_LOAD_ON_ENABLE /
                                                       _DISABLED_AND_LOAD_ON_SHIFT / _LOW / _HIGH */
} MIO_SHIFTER_InitTypedef;

/* 3. 模拟 UART 句柄结构体 */
typedef struct {
    uint32_t        MIO_UART_BaudRate;
    MIO_PIN_t       MIO_UART_RX_Pin;
    MIO_TIMER_t     MIO_UART_RX_Timer;
    MIO_SHIFTER_t   MIO_UART_RX_Shifter;
    FunctionalState MIO_UART_RX;
    MIO_PIN_t       MIO_UART_TX_Pin;
    MIO_TIMER_t     MIO_UART_TX_Timer;
    MIO_SHIFTER_t   MIO_UART_TX_Shifter;
    FunctionalState MIO_UART_TX;
} MIO_UART_HandleTypeDef;
```

### 3.2 中断/标志枚举与 `sdk_mio_common.h` 通用定义

| 分类 | 精确枚举/符号 | 含义 |
| :--- | :--- | :--- |
| **中断使能（`MIO_IT_t`）** | `MIO_SHIFT0_IT_SSIE` / `MIO_SHIFT1_IT_SSIE` | Shifter 0 / 1 状态中断（发空或收满） |
| | `MIO_SHIFT0_IT_SEIE` / `MIO_SHIFT1_IT_SEIE` | Shifter 0 / 1 错误中断（下溢/溢出） |
| | `MIO_TIMER0_IT_TSIE` / `MIO_TIMER1_IT_TSIE` | Timer 0 / 1 比较到期中断 |
| **中断挂起/清除（`MIO_IT_FLAG_t`）** | `MIO_SHIFT0/1_IT_FLAG_SSF`、`SEF`、`MIO_TIMER0/1_IT_FLAG_TSF` | 用于 `LHL_MIO_GetPending` / `ClearPending` |
| **原始标志（`MIO_FLAG_t`）** | `MIO_SHIFT0/1_FLAG_SSF`、`SEF`、`MIO_TIMER0/1_FLAG_TSF` | 用于 `LHL_MIO_GetFlag` 轮询 |
| **`sdk_mio_common.h` 有效定义** | `status_t` (`int32_t`)、`kStatus_Success`/`Fail`/`Busy`/`Timeout`/`OutOfRange`/`InvalidArgument`、`MAKE_STATUS(g,c)`、`MIN`/`MAX`/`ARRAY_SIZE` | LHL 配置头文件自动包含，供通用状态码与工具宏复用 |

### 3.3 全部有效 `LHL_MIO_*` 函数与直访数据寄存器

```c
/* 基础与通用构建 API（全部已在 lh32m0g3x_mio.c 实现） */
void              LHL_MIO_Init(void);    /* 开 APB2 时钟 -> 软复位 -> 置 MIOEN */
void              LHL_MIO_DeInit(void);  /* 清 MIOEN -> 关 APB2 时钟 */
void              LHL_MIO_Reset(void);   /* 置 SWRST 后清 CTRL */
void              LHL_MIO_TimerInit(MIO_TIMER_t id, MIO_TIM_InitTypedef *init);
void              LHL_MIO_ShifterInit(MIO_SHIFTER_t id, MIO_SHIFTER_InitTypedef *init);

/* 模拟 UART API */
void              LHL_MIO_UARTInit(MIO_UART_HandleTypeDef* handle);
LHL_StatusTypeDef LHL_MIO_UARTTransmit(MIO_UART_HandleTypeDef* handle, const uint8_t *txData, uint8_t txSize);
LHL_StatusTypeDef LHL_MIO_UARTReceive(MIO_UART_HandleTypeDef* handle, uint8_t *rxData, size_t rxSize);

/* 中断与标志 API */
void              LHL_MIO_ITConfig(MIO_IT_t MIO_IT, FunctionalState NewState);
ITStatus          LHL_MIO_GetPending(MIO_IT_FLAG_t MIO_IT);
void              LHL_MIO_ClearPending(MIO_IT_FLAG_t IT_FLAG); /* 注意多通道并发坑点见 §7.1 */
FlagStatus        LHL_MIO_GetFlag(MIO_FLAG_t MIO_FLAG);

/* 移位器数据直访寄存器（自定义协议读写核心） */
// MIO->SHIFTBUF[id]     : 32-bit 原序（LSB 先发 / 接收落高字节）
// MIO->SHIFTBUFBIS[id]  : 32-bit 位反转（写 MSB 先行数据时直接写此寄存器！）
// MIO->SHIFTBUFBYS[id]  : 32-bit 字节反转（8-bit LSB 接收数据直接读低 8 位！）
// MIO->SHIFTBUFBBS[id]  : 32-bit 位+字节双反转
```

> **禁用符号警告（极重要！）**：
> 1. **`pMIO` 不可用**：`Device/LH32M0G3x/lh32m0g3x.h` 第 606 行 `#define pMIO ((MIO_TypeDef *)MIO_BASE)` 引用了已删除的 `MIO_TypeDef`，直接编译报错；**请一律使用 `MIO`**。
> 2. **旧版 FlexIO 风格函数均未实现（严禁调用）**：`lh32m0g3x_mio.h` 中残留的 `MIO_SetShifterConfig`、`MIO_SetTimerConfig`、`MIO_GetShifterBufferAddress`、`MIO_RegisterHandleIRQ`、`MIO_UnregisterHandleIRQ`、`MIO_SetPinConfig` 在 `.c` 中**均无实现**（链接报错）；且第 1228~1398 行的 `MIO_EnableShifterStatusInterrupts` 等内联函数被 `#if 0` 屏蔽。
> 3. **`sdk_mio_common.h` 中的 `SDK_Malloc`、`SDK_Free`、`SDK_DelayAtLeastUs` 在仓库中均无 `.c` 实现**，禁止调用（微秒延时请用 `LHL_Delay_uS()`）。

---

## 4. 标准初始化流水线

```text
1. SystemClock_Config()                         // 确定 PCLK2（即 MIO 核心时钟）
2. LHL_GPIO_Init() 配置 MIO_D0~D3 对应物理引脚   // AF 必须为 GPIOx_y_AF_MIO_Dn (AF4)
3. LHL_MIO_Init()                               // 必须在 TimerInit/ShifterInit/UARTInit 之前调用！
4. 按模拟外设类型分支：
   ├─ [玩法 1: Timer 单脉冲/定时中断] LHL_MIO_TimerInit(id, &tim) -> LHL_MIO_ITConfig -> NVIC_EnableIRQ(MIO_IRQn)
   ├─ [玩法 2: 模拟第 3 路 UART]      LHL_MIO_UARTInit(&hMUART) -> LHL_MIO_UARTTransmit / Receive
   ├─ [玩法 3: 同步串行外设(TM1622B)] 配 Shifter(数据脚) + Timer(时钟脚, DUAL_8BIT_BAUD) + GPIO(CS) -> 写 SHIFTBUF/SHIFTBUFBIS
   └─ [玩法 4: 独立 PWM 输出]         配 Timer(MIO_TIM_DUAL_8BIT_PWM, MIO_TIM_ENA_ALWAYS) -> TIMCMP[15:8]=低拍-1, [7:0]=高拍-1
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：MIO Timer 外部引脚触发单脉冲 + 中断（基于 `MIO_Timer_Interrupt`）

```c
/* P0.3 (MIO_D3) 低电平触发 -> MIO_TIMER_0 计时 60ms -> P0.0 (MIO_D0) 输出单脉冲并触发 MIO_IRQn */
void MIO_OneShotTimer_Config(uint16_t ticks)
{
    GPIO_InitTypeDef    gpio;
    MIO_TIM_InitTypedef mtim = {0};

    /* P0.0 -> MIO_D0 (输出), P0.3 -> MIO_D3 (输入触发) */
    gpio.Pin = GPIO_PIN_0; gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.Current = GPIO_CURRENT_4mA;
    gpio.Pull = GPIO_NOPULL; gpio.SchmittTrigger = DISABLE; gpio.Alternate = GPIO0_0_AF_MIO_D0;
    LHL_GPIO_Init(pGPIO0, &gpio);

    gpio.Pin = GPIO_PIN_3; gpio.Mode = GPIO_MODE_INPUT; gpio.Pull = GPIO_PULLUP;
    gpio.SchmittTrigger = ENABLE; gpio.Alternate = GPIO0_3_AF_MIO_D3;
    LHL_GPIO_Init(pGPIO0, &gpio);

    LHL_MIO_Init();

    mtim.Trigger_Select           = (uint8_t)MIO_TIM_TRIG_PIN(MIO_PIN_3); /* MIO_D3 触发 */
    mtim.Trigger_Polarity         = MIO_TIM_TRIG_ACTIVE_LOW;              /* 低电平有效（下降沿变内部上升沿） */
    mtim.Trigger_Source           = MIO_TIM_TRIG_SRC_INTERNAL;            /* 引脚/Shifter/Timer 均为内部源 */
    mtim.Pin_Config               = MIO_PIN_OUTPUT_ENABLED;
    mtim.Pin_Select               = MIO_PIN_0;                            /* 输出到 MIO_D0 */
    mtim.Pin_Polarity             = MIO_PIN_ACTIVE_HIGH;
    mtim.Timer_Mode               = MIO_TIM_SINGLE_16BIT;
    mtim.Timer_Output             = MIO_TIM_OUTPUT_HIGH;
    mtim.Timer_Decrement_Clock    = MIO_TIM_MIO_CLOCK;                    /* PCLK2 递减 */
    mtim.Timer_Reset_Condition    = MIO_TIM_RST_NEVER;
    mtim.Timer_Disable_Condition  = MIO_TIM_DIS_COMPARE;                  /* 到比较值自动停止 */
    mtim.Timer_Enable_Condition   = MIO_TIM_ENA_TRIGGER_RISING_EDGE;      /* 触发边沿启动 */
    mtim.Timer_StopBit_Condition  = MIO_TIM_STOP_BIT_DISABLED;
    mtim.Timer_StartBit_Condition = MIO_TIM_START_BIT_DISABLED;
    mtim.Timer_Compare            = ticks;                                /* PCLK2=1MHz 时 60000 ≈ 60ms */
    LHL_MIO_TimerInit(MIO_TIMER_0, &mtim);

    LHL_MIO_ITConfig(MIO_TIMER0_IT_TSIE, ENABLE);
    NVIC_EnableIRQ(MIO_IRQn);
}

/* 放入 lh32m0xx_it.c（多通道场景建议直接写 W1C 位而非用 |=） */
void MIO_IRQHandler(void)
{
    if (LHL_MIO_GetPending(MIO_TIMER0_IT_FLAG_TSF) == SET)
    {
        MIO->TIMSTAT = (1UL << MIO_TIMER_0);  /* 安全单通道 W1C 清标志 */
        /* 用户单脉冲到期回调 */
    }
}
```

### 5.2：MIO 模拟第 3 路全双工串口 UART（8N1，可直接与 `UART0` 并存）

```c
/* 选 P1.5(MIO_D1=RX) + P1.6(MIO_D2=TX)，避开默认 P0.1/P0.2 的硬件 UART0 */
MIO_UART_HandleTypeDef hMUART;

void MIO_UART_Config(uint32_t baudrate)
{
    GPIO_InitTypeDef gpio;

    gpio.Pin = GPIO_PIN_5; gpio.Mode = GPIO_MODE_INPUT; gpio.Pull = GPIO_PULLUP;
    gpio.SchmittTrigger = ENABLE; gpio.Alternate = GPIO1_5_AF_MIO_D1;
    LHL_GPIO_Init(pGPIO1, &gpio);

    gpio.Pin = GPIO_PIN_6; gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.Current = GPIO_CURRENT_4mA;
    gpio.Pull = GPIO_NOPULL; gpio.SchmittTrigger = DISABLE; gpio.Alternate = GPIO1_6_AF_MIO_D2;
    LHL_GPIO_Init(pGPIO1, &gpio);

    LHL_MIO_Init();

    /* 注意：PCLK2=4MHz 时，波特率需 >= 7813bps（受 8-bit 分频器限制），推荐 9600 / 19200 */
    hMUART.MIO_UART_BaudRate   = baudrate;
    hMUART.MIO_UART_RX         = ENABLE;
    hMUART.MIO_UART_RX_Pin     = MIO_PIN_1;
    hMUART.MIO_UART_RX_Timer   = MIO_TIMER_0;
    hMUART.MIO_UART_RX_Shifter = MIO_SHIFTER_0;
    hMUART.MIO_UART_TX         = ENABLE;
    hMUART.MIO_UART_TX_Pin     = MIO_PIN_2;
    hMUART.MIO_UART_TX_Timer   = MIO_TIMER_1;
    hMUART.MIO_UART_TX_Shifter = MIO_SHIFTER_1;
    LHL_MIO_UARTInit(&hMUART);
}
/* 若要将 printf 重定向到 MIO UART：
 * 1. 先在 lh32m0xx_lhl.h 中注释掉 `#define LHL_UART_PRINTF pUART0`；
 * 2. 在 main.c 中实现 fputc() 调用 LHL_MIO_UARTTransmit(&hMUART, &tmp, 1); */
```

### 5.3：自定义外设模拟示例（TM1622B / 3 线非标位宽串行 LCD 驱动）

> **构建思路（举一反三到任意自定义串行 IC）**：
> TM1622B / HT1621 属于 3 线非标位宽同步协议（`CS` 低有效、`WR` 上升沿锁存、`DATA` **MSB 先行**；命令帧 **12-bit**，写 RAM 帧 **13-bit**，普通 8-bit SPI 很难直接对齐）。利用 MIO 的 **`DUAL_8BIT_BAUD` 任意位宽计数** + **`SHIFTBUFBIS` 硬件位反转**，只需 1 个 Timer + 1 个 Shifter 即可纯硬件零畸变输出任意 `1~32 bit` 帧！
> - **引脚规划**：`P0.4(MIO_D0)` = `WR` 时钟（空闲高，下降沿移出新 bit，上升沿锁存）、`P0.5(MIO_D1)` = `DATA`、普通 GPIO `P0.6` = `CS`。
> - **核心公式**：`TIMCMP = ((N_bits * 2 - 1) << 8) | div`，其中 `div = PCLK2 / (2 * f_WR) - 1`。

```c
#define TM1622_CS_LOW()   LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_6)
#define TM1622_CS_HIGH()  LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_6)

static uint8_t g_tm1622Div = 19U;  /* 例：PCLK2=4MHz -> f_WR = 4M / (2*(19+1)) = 100kHz */

void MIO_TM1622B_Config(uint32_t wrFreqHz)
{
    GPIO_InitTypeDef        gpio;
    MIO_SHIFTER_InitTypedef shft = {0};
    MIO_TIM_InitTypedef     tim  = {0};
    uint32_t pclk2 = LHL_RCC_GetPCLK2Freq();
    uint32_t div   = (pclk2 / (2UL * wrFreqHz)) - 1UL;
    g_tm1622Div    = (div > 255UL) ? 255U : (uint8_t)div;

    /* 1. 引脚：P0.4->MIO_D0(WR), P0.5->MIO_D1(DATA), P0.6->GPIO(CS) */
    gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.Current = GPIO_CURRENT_4mA;
    gpio.Pull = GPIO_NOPULL; gpio.SchmittTrigger = DISABLE;
    gpio.Pin = GPIO_PIN_4; gpio.Alternate = GPIO0_4_AF_MIO_D0; LHL_GPIO_Init(pGPIO0, &gpio);
    gpio.Pin = GPIO_PIN_5; gpio.Alternate = GPIO0_5_AF_MIO_D1; LHL_GPIO_Init(pGPIO0, &gpio);
    gpio.Pin = GPIO_PIN_6; gpio.Alternate = GPIOx_AF_GPIO;    LHL_GPIO_Init(pGPIO0, &gpio);
    TM1622_CS_HIGH();

    LHL_MIO_Init();

    /* 2. Shifter0：在 Timer0 下降沿移出 DATA 到 MIO_D1，确保 WR 上升沿前数据稳定 */
    shft.Shifter_Timer          = MIO_TIMER_0;
    shft.Shifter_Timer_Polarity = MIO_SHFT_TIM_POL_POS;
    shft.Shifter_Pin            = MIO_PIN_1;                  /* DATA = MIO_D1 */
    shft.Shifter_Pin_Config     = MIO_PIN_OUTPUT_ENABLED;
    shft.Shifter_Pin_Polarity   = MIO_PIN_ACTIVE_HIGH;
    shft.Shifter_Mode           = MIO_SHFT_MODE_TRANSMIT;
    shft.Shifter_Input          = MIO_SHFT_INPUT_PIN;
    shft.Shifter_Stop           = MIO_SHFT_STOP_BIT_DISABLED;
    shft.Shifter_Start          = MIO_SHFT_START_BIT_DISABLED_AND_LOAD_ON_ENABLE;
    LHL_MIO_ShifterInit(MIO_SHIFTER_0, &shft);

    /* 3. Timer0：Shifter0 写数据自动触发，在 MIO_D0 输出指定位数的 WR 时钟脉冲 */
    tim.Trigger_Select           = (uint8_t)MIO_TIM_TRIG_SHIFT(MIO_SHIFTER_0);
    tim.Trigger_Polarity         = MIO_TIM_TRIG_ACTIVE_LOW;   /* SSF=0（已写数据）触发 */
    tim.Trigger_Source           = MIO_TIM_TRIG_SRC_INTERNAL;
    tim.Pin_Config               = MIO_PIN_OUTPUT_ENABLED;
    tim.Pin_Select               = MIO_PIN_0;                 /* WR = MIO_D0 */
    tim.Pin_Polarity             = MIO_PIN_ACTIVE_LOW;        /* 空闲为高，活动时拉低再拉高产生上升沿 */
    tim.Timer_Mode               = MIO_TIM_DUAL_8BIT_BAUD;
    tim.Timer_Output             = MIO_TIM_OUTPUT_HIGH;
    tim.Timer_Decrement_Clock    = MIO_TIM_MIO_CLOCK;
    tim.Timer_Reset_Condition    = MIO_TIM_RST_NEVER;
    tim.Timer_Disable_Condition  = MIO_TIM_DIS_COMPARE;       /* 移完 N 位自动停钟 */
    tim.Timer_Enable_Condition   = MIO_TIM_ENA_TRIGGER_HIGH;
    tim.Timer_StopBit_Condition  = MIO_TIM_STOP_BIT_DISABLED;
    tim.Timer_StartBit_Condition = MIO_TIM_START_BIT_DISABLED;
    tim.Timer_Compare            = ((uint32_t)(12U * 2U - 1U) << 8) | g_tm1622Div; /* 默认 12-bit */
    LHL_MIO_TimerInit(MIO_TIMER_0, &tim);
}

/* 发送任意 nBits (1~32) MSB 优先帧：数据左对齐到 bit31 后写 SHIFTBUFBIS 自动 MSB 移出 */
void MIO_TM1622B_SendFrame(uint32_t rawData, uint8_t nBits)
{
    uint32_t aligned = rawData << (32U - nBits);
    MIO->TIMCMP[MIO_TIMER_0] = ((uint32_t)(nBits * 2U - 1U) << 8) | g_tm1622Div;
    MIO->TIMSTAT = (1UL << MIO_TIMER_0);                      /* 清上次 Timer 完成标志 */

    TM1622_CS_LOW();
    MIO->SHIFTBUFBIS[MIO_SHIFTER_0] = aligned;                /* 写位反转缓冲 -> 立即触发硬件移位 */
    while ((MIO->TIMSTAT & (1UL << MIO_TIMER_0)) == 0U) {}    /* 等全部 nBits 时钟输出完成 */
    TM1622_CS_HIGH();
}
/* 用法示例：
 * - 发送 12-bit 命令（前缀 100 + 8-bit cmd + 1-bit X）：MIO_TM1622B_SendFrame((0x4U << 9) | (cmd << 1), 12);
 * - 发送 13-bit 写显存（前缀 101 + 6-bit addr + 4-bit data）：MIO_TM1622B_SendFrame((0x5U << 10) | ((addr & 0x3FU) << 4) | (nibble & 0x0FU), 13);
 */
```

### 5.4：MIO 独立硬件 PWM 输出（双 8-bit PWM 模式，不占 TIM1/TIM2）

```c
/* 在 MIO_D0 输出方波/PWM：highTicks = 高电平拍数(1~256)，lowTicks = 低电平拍数(1~256) */
void MIO_PWM_Start(MIO_TIMER_t tid, MIO_PIN_t pin, uint8_t highTicksMinus1, uint8_t lowTicksMinus1)
{
    MIO_TIM_InitTypedef tim = {0};
    tim.Pin_Config               = MIO_PIN_OUTPUT_ENABLED;
    tim.Pin_Select               = pin;
    tim.Pin_Polarity             = MIO_PIN_ACTIVE_HIGH;
    tim.Timer_Mode               = MIO_TIM_DUAL_8BIT_PWM;
    tim.Timer_Output             = MIO_TIM_OUTPUT_HIGH;
    tim.Timer_Decrement_Clock    = MIO_TIM_MIO_CLOCK;
    tim.Timer_Reset_Condition    = MIO_TIM_RST_NEVER;
    tim.Timer_Disable_Condition  = MIO_TIM_DIS_NEVER;
    tim.Timer_Enable_Condition   = MIO_TIM_ENA_ALWAYS;
    tim.Timer_StopBit_Condition  = MIO_TIM_STOP_BIT_DISABLED;
    tim.Timer_StartBit_Condition = MIO_TIM_START_BIT_DISABLED;
    /* DUAL_8BIT_PWM: 低 8 位定高电平时间，高 8 位定低电平时间 */
    tim.Timer_Compare            = ((uint32_t)lowTicksMinus1 << 8) | highTicksMinus1;
    LHL_MIO_TimerInit(tid, &tim);
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **XLINK → MIO** | `pCROSSLINK` | `XLINK0_OUTPUT_MIO_TRIGGER_IN0` / `IN1` 接入 MIO Timer（`Trigger_Source = MIO_TIM_TRIG_SRC_EXTERNAL`，`Trigger_Select = MIO_TIM_TRIG_XLINK(0/1)`） | 可实现“LPTIM/TIM/ADC 完成事件 → 零延迟硬件触发 MIO 输出精准脉冲或发起一次移位发送” |
| **MIO + UART0/UART1** | `pUART0` / `pUART1` | 用 MIO 扩展 **第 3 路 UART**（如 1 路调试、1 路 Modbus、1 路传感器模块） | `MIO_D0~D3` 在每个端口均有多个可选引脚（AF4），务必避开 `P0.1/P0.2` 等已被硬串口占用的引脚 |
| **MIO + GPIO** | 任意 `GPIO` | 模拟 SPI / TM1622B / HT1621 时，用 MIO Timer+Shifter 负责高速时钟与数据移位，用普通 GPIO 负责片选 `CS` 或方向切换 | 写完 `SHIFTBUF` 后须等待 `MIO->TIMSTAT` 置位再拉高 `CS`，切勿只等 `SHIFTSTAT`（`SHIFTSTAT` 在移入移位器时就会提前置空） |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **【严重源码 Bug】`LHL_MIO_UARTInit()` 的 `DISABLE` 分支误清 `SHIFTCTL`！**：
   - `lh32m0g3x_mio.c` 第 159 行（TX 关闭分支）写了 `MIO->SHIFTCTL[handle->MIO_UART_TX_Timer] = 0U;`，第 202 行（RX 关闭分支）写了 `MIO->SHIFTCTL[handle->MIO_UART_RX_Timer] = 0U;`，**作者本意是清 `TIMCTL`，却误写成了 `SHIFTCTL`**。
   - **致命后果**：若你只开启 TX（`MIO_UART_TX = ENABLE`, `MIO_UART_RX = DISABLE`），且 TX 用了 `MIO_SHIFTER_0`，而未初始化的 `MIO_UART_RX_Timer` 恰好也是 `0`，那么 `RX == DISABLE` 分支会直接把刚刚配好的 **`MIO->SHIFTCTL[0]` 清零**，导致 TX 完全无输出！
   - **规避方法**：即使某一方向设为 `DISABLE`，也务必将其对应的 `Timer` 与 `Shifter` 字段显式赋值为**未被另一方向占用的编号**（如 TX 用 1、RX 填 0），且 `MIO_UART_HandleTypeDef` 切忌留未初始化的栈垃圾值。
2. **【源码 Bug】`LHL_MIO_ClearPending()` 用 `|=` 操作 W1C 寄存器会误清邻通道中断**：
   - `lh32m0g3x_mio.c` 第 356~372 行使用 `MIO->SHIFTSTAT |= 0x01;` / `MIO->TIMSTAT |= 0x01;`。因 `SHIFTSTAT`/`SHIFTERR`/`TIMSTAT` 均为写 1 清零（W1C）寄存器，读改写会把当前同时置位的另一通道标志一并清零！
   - **规避方法**：多 Shifter 或多 Timer 并发开启中断时，请直接写单比特 **`MIO->TIMSTAT = (1UL << id);`** / **`MIO->SHIFTSTAT = (1UL << id);`**。
3. **【编译陷阱】绝不能用 `pMIO`，必须用 `MIO`**：`Device/LH32M0G3x/lh32m0g3x.h` 第 606 行定义了 `#define pMIO ((MIO_TypeDef *)MIO_BASE)`，但 `MIO_TypeDef` 已被注释改名为 `MIO_Type`，用 `pMIO` 会直接报错；请使用 `lh32m0g3x_mio.h` 中的 `MIO`。
4. **必须先调用 `LHL_MIO_Init()`，再做任何子模块配置**：`LHL_MIO_Init()` 内部会执行 `LHL_MIO_Reset()`，将除 `CTRL` 外的所有 Timer/Shifter 寄存器清零。
5. **模拟 UART 波特率受 8-bit 分频器约束**：`LHL_MIO_UARTInit()` 计算 `div = (PCLK2 + baud) / (2 * baud) - 1` 并写入 `TIMCMP[7:0]`（最大 255）。若 `PCLK2 = 4MHz` 且设置 `baud = 4800`，`div = 416` 会溢出错乱！务必满足 **`baud >= PCLK2 / 512`**（例如 4MHz 时最低约 7813bps，推荐 9600/19200bps；需要 4800bps 需先将 `PCLK2` 降至 2MHz 或 1MHz）。
6. **`LHL_MIO_UARTTransmit` 长度上限 255 字节，且与 `Receive` 参数类型不一致**：`Transmit` 的 `txSize` 为 `uint8_t`，`Receive` 的 `rxSize` 为 `size_t`；两者超时均硬编码为 `LHL_LNG_TIMEOUT`（全部字节共享递减）。
7. **用 MIO UART 重定向 `printf` 时必须注释 `LHL_UART_PRINTF`**：必须在 `lh32m0xx_lhl.h` 注释掉 `#define LHL_UART_PRINTF pUART0`，否则与 `lh32m0g3x_lhl.c` 内置 `fputc` 发生符号重复定义。
8. **`Example/LH32M0G3x/MIO_TM1622B` 当前仅为占位骨架**：核查其 `main.c` 与 `Template_Minimal` 完全一致，尚未包含 TM1622B 驱动代码，请直接使用第 5.3 节代码构建。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `MIO_Timer_Interrupt` | `MIO_D3` 触发 `MIO_TIMER_0` 单脉冲 + `MIO_IRQn` | `LHL_MIO_TimerInit` 全字段配置与 `MIO_IRQHandler` 最小范本 |
| `MIO_UART` | MIO 模拟 19200-8N1 串口收发 + `printf` 重定向 | `LHL_MIO_UARTInit/Transmit/Receive` 与注释 `LHL_UART_PRINTF` 的用法 |
| `MIO_TM1622B` | *(当前为空模板骨架，同 `Template_Minimal`)* | 仅保留了 KEIL 工程框架，驱动实现以第 5.3 节为准 |
