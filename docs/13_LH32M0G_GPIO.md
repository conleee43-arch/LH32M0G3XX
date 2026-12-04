# GPIO 驱动参考（通用输入输出 / AFIO 复用 / 驱动能力与低功耗配置）

> **说明**：覆盖 `lh32m0g3x_gpio.h/.c` 的有效 API、P0/P1/P2 引脚复用、驱动能力/上下拉/施密特触发、SWD 复用注意事项及源码实现细节。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_gpio.h`、`lib/lh32m0g3x_gpio.c` 及 `Example/LH32M0G3x/GPIO` 等相关例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例与物理引脚** | 3 组端口共 21 个物理 IO：**`pGPIO0`**（`P0.0`~`P0.7`，8 脚）、**`pGPIO1`**（`P1.0`~`P1.7`，8 脚）、**`pGPIO2`**（`P2.0`~`P2.4`，5 脚）；不含 `pGPIO3`/`pGPIO4` 实例 |
| **工作模式** | 4 种模式：输入（`GPIO_MODE_INPUT`）、推挽输出（`GPIO_MODE_OUTPUT_PP`）、开漏输出（`GPIO_MODE_OUTPUT_OD`）、模拟/高阻禁用（`GPIO_MODE_ANALOG`，同时关闭 `IE` 和 `OE`） |
| **输出驱动电流** | 4 档可调：`2mA` / `4mA` / `8mA` / `16mA`（通过 `DR` 寄存器每引脚 2-bit 配置） |
| **输入调理能力** | 支持内部上拉（`GPIO_PULLUP`）、下拉（`GPIO_PULLDOWN`）、无上下拉（`GPIO_NOPULL`）以及独立施密特触发器开关（`SMT` 寄存器） |
| **原子位操作** | 硬件提供 `OSET`（置位）、`OCLR`（清零）、`OTGL`（翻转）独立写寄存器，多引脚或中断并发写不会发生读-改-写竞争 |
| **复用功能（AFIO）** | 每个引脚 4-bit 复用选择（`CON0` 寄存器，最多 AF0~AF7），支持 UART/SPI/I2C/TIM/LPTIM/MIO/XB/OWI/AFE 等功能重映射 |
| **能力边界** | ① **单端口最大位宽为 8-bit（Pin 0~7）**，`CON0` 仅有 1 个 32-bit 寄存器（8×4-bit），严禁对 `GPIO_PIN_8`~`GPIO_PIN_15` 调用初始化；② **`P2.3`/`P2.4` 为 SWD 调试口**，AF0 是 SWCLK/SWDIO、AF1 才是普通 GPIO；③ `LHL_GPIO_Init()` 不会主动清零输出锁存器 `DATA_OUT`，若需确定初始电平，应在初始化前或后显式置位/清零 |

---

## 2. 硬依赖与资源清单

| 资源项 | 配置与硬件说明 |
| :--- | :--- |
| **总线与时钟** | **AHB 总线**，时钟使能位为 `RCC_AHBENR_GPIOEN_Msk`（`LHL_GPIO_Init()` 内部自动调用 `RCC_AHBPeriphClockCmd(RCC_AHBENR_GPIOEN_Msk, ENABLE)` 开启） |
| **复位控制** | 复位位位于 **APB2** 复位寄存器 `RCC_APB2RSTR_GPIORST_Msk`；同时受 `pRCC->CSR` 中的 `RCC_CSR_GPIO_RETAIN_Msk`（复位保持位）控制，`LHL_GPIO_DeInit()` 会先置位释放保持、执行复位并关时钟、再清零恢复保持 |
| **SWD 特殊引脚** | `P2.3`：`GPIO2_3_AF_SWCLK`（值 `0`，复位默认）/ `GPIO2_3_AF_GPIO`（值 `1`）<br>`P2.4`：`GPIO2_4_AF_SWDIO`（值 `0`，复位默认）/ `GPIO2_4_AF_GPIO`（值 `1`） |
| **EXTI 映射控制器** | `pINT_SEL->INT_SEL`（每 4-bit 选择 1 条 `EXTI_LINE_0`~`7` 归属 `pGPIO0`(0) / `pGPIO1`(1) / `pGPIO2`(2)），由 `LHL_GPIO_SetEXTILine()` 配置 |
| **典型板载/常用复用速查** | - **UART0**：`P0.1(SIN0)`/`P0.2(SOUT0)`（AF3），或 `P0.6`/`P0.7`（AF3），或 `P1.4`/`P1.5`（AF5）<br>- **UART1**：`P0.6(SIN1,AF1)`/`P0.7(SOUT1,AF2)`，或 `P1.0(SIN1)`/`P1.1(SOUT1)`（AF5）<br>- **I2C**：`P0.1(SCL)`/`P0.2(SDA)`（AF2），`P1.3(SCL,AF2)`/`P1.4(SDA,AF3)`，`P2.0(SCL)`/`P2.1(SDA)`（AF1）<br>- **SPI0 / SPI1**：`P1.4~P1.7` 为 SPI0（AF2）；`P0.0~P0.3` 为 SPI1（AF1）<br>- **TIM1 / TIM2**：`P0.5(TIM1_CH1,AF5)`、`P1.0(TIM1_ETR,AF1)`、`P1.2/1.3(TIM1_CH1/2,AF1)`、`P1.1(TIM2_ETR,AF1)`、`P1.4/1.5(TIM2_CH1/2,AF1)`<br>- **LPTIM**：`P0.0/0.2/0.6/2.0/2.2/2.4(LPTIM_CH1,AF5)`、`P0.1/0.3/0.7/2.1/2.3(LPTIM_CH2,AF5)`、`P1.6/1.7(LPTIM_CH1/2,AF1)`<br>- **XLINK（XB）**：`XB_IN0~3` 与 `XB_OUT0~3` 分布在三组端口的 AF6 |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 初始化结构体与核心枚举

```c
typedef enum {
    GPIO_MODE_INPUT     = 0x00u,  /* 输入模式（清 OE，置 IE） */
    GPIO_MODE_OUTPUT_PP,          /* 推挽输出（置 OE，清 OD） */
    GPIO_MODE_OUTPUT_OD,          /* 开漏输出（置 OE，置 OD） */
    GPIO_MODE_ANALOG,             /* 模拟/高阻模式（清 OE，清 IE） */
} GPIOMode_TypeDef;

typedef enum {
    GPIO_CURRENT_2mA    = 0x00u,  /* 低驱动能力 */
    GPIO_CURRENT_4mA    = 0x01u,  /* 中等驱动能力（常用默认） */
    GPIO_CURRENT_8mA    = 0x02u,  /* 高驱动能力 */
    GPIO_CURRENT_16mA   = 0x03u,  /* 超高驱动能力 */
} GPIOCurrent_TypeDef;

typedef enum {
    GPIO_NOPULL         = 0x00u,  /* 无上下拉 */
    GPIO_PULLUP         = 0x01u,  /* 内部上拉 */
    GPIO_PULLDOWN       = 0x02u,  /* 内部下拉 */
} GPIOPuPd_TypeDef;

typedef enum {
    GPIO_PIN_RESET      = 0u,     /* 低电平 */
    GPIO_PIN_SET,                 /* 高电平 */
} GPIO_PinState;

typedef enum {
    GPIO_0 = 0u, GPIO_1, GPIO_2, GPIO_3, GPIO_4, GPIO_5, GPIO_6, GPIO_7, /* 物理有效范围 0~7 */
    /* GPIO_8 ~ GPIO_15 虽有枚举定义，但无对应物理引脚，勿用于 CON0 */
} GPIO_t;

typedef struct {
    uint16_t            Pin;            /* 引脚掩码：GPIO_PIN_0 ~ GPIO_PIN_7（可按位或） */
    GPIOMode_TypeDef    Mode;           /* 工作模式 */
    GPIOCurrent_TypeDef Current;        /* 输出驱动能力（输入模式也建议显式赋有效值） */
    GPIOPuPd_TypeDef    Pull;           /* 上下拉电阻配置 */
    FunctionalState     SchmittTrigger; /* 施密特触发器：ENABLE / DISABLE */
    uint8_t             Alternate;      /* 复用编号：普通 IO 为 GPIOx_AF_GPIO(0)，P2.3/P2.4 例外为 AF1 */
    uint8_t             Reserved;
} GPIO_InitTypeDef;
```

### 3.2 有效函数清单

```c
/* 复位与初始化 */
void          LHL_GPIO_DeInit(void); /* 复位所有端口并关 AHB 时钟（除 SWD 脚），全局生效！ */
void          LHL_GPIO_Init(GPIO_TypeDef* pGPIOx, GPIO_InitTypeDef* GPIO_Init);

/* 单引脚 / 多引脚位掩码读写与原子操作 */
GPIO_PinState LHL_GPIO_ReadPin(GPIO_TypeDef *pGPIOx, uint16_t GPIO_Pin_x);
void          LHL_GPIO_WritePin(GPIO_TypeDef *pGPIOx, uint16_t GPIO_Pin_x, GPIO_PinState Pin_State);
void          LHL_GPIO_TogglePin(GPIO_TypeDef *pGPIOx, uint16_t GPIO_Pin_x);
void          LHL_GPIO_SetPins(GPIO_TypeDef* pGPIOx, uint16_t GPIO_Pin_x);   /* 写 OSET 置高 */
void          LHL_GPIO_ResetPins(GPIO_TypeDef* pGPIOx, uint16_t GPIO_Pin_x); /* 写 OCLR 拉低 */

/* 整口 8-bit 读写 */
uint8_t       LHL_GPIO_Read(GPIO_TypeDef *pGPIOx);
void          LHL_GPIO_Write(GPIO_TypeDef *pGPIOx, uint8_t GPIO_Port_Val);

/* 动态修改复用、驱动能力与 EXTI 映射 */
void          LHL_GPIO_SetAFIO(GPIO_TypeDef* pGPIOx, GPIO_t GPIO_x, uint32_t GPIO_AFIO); /* 注意参数2为索引 GPIO_0~7 */
void          LHL_GPIO_SetCurrent(GPIO_TypeDef* pGPIOx, uint16_t GPIO_Pin_x, GPIOCurrent_TypeDef GPIO_Current); /* 仅单引脚 */
void          LHL_GPIO_SetEXTILine(GPIO_TypeDef *pGPIOx, uint16_t GPIO_Pin_x); /* 仅单引脚，支持 Pin 0~7 */
```

> **禁用符号警告**：
> 1. `lh32m0g3x_gpio.h` 第 44~47 行的兼容宏 `GPIO_Speed_2MHz`、`GPIO_Speed_25MHz`、`GPIO_Speed_50MHz`、`GPIO_Speed_100MHz` 指向未定义的 `GPIO_Low_Speed` 等标识符，**严禁使用**（会直接编译报错）。
> 2. `GPIO_PIN_8` ~ `GPIO_PIN_15` 和 `GPIO_PIN_All` 在物理芯片上无对应引脚，且传入 `LHL_GPIO_Init()` 会导致 `CON0` 寄存器左移 `>= 32` 位（C 未定义行为），**严禁使用**。
> 3. `lh32m0g3x_gpio.h` 第 273、281 行被注释的 `GPIO1_6_AF_LPTIM_CH1(5)`/`GPIO1_7_AF_LPTIM_CH2(5)` 已废弃，有效值已改为 `1`（见第 269、277 行）。

---

## 4. 标准初始化流水线

```text
1. [可选，仅启动初始化最开始调用一次] LHL_GPIO_DeInit()
   └─ 注意：会复位全部端口并清除先前所有外设引脚复用，切勿在配置完 UART/SPI 后再次调用！
2. 完整填充 GPIO_InitTypeDef 所有字段（切勿遗漏 Current / Pull / SchmittTrigger / Alternate）
   ├─ 推挽/开漏输出：Mode = OUTPUT_PP/OD, Current = 2/4/8/16mA, SchmittTrigger = DISABLE, Alternate = GPIOx_AF_GPIO
   ├─ 普通数字输入：Mode = INPUT, Pull = NOPULL/PULLUP/PULLDOWN, SchmittTrigger = ENABLE, Alternate = GPIOx_AF_GPIO
   ├─ 模拟/低功耗闲置脚：Mode = ANALOG, Pull = NOPULL, SchmittTrigger = DISABLE, Alternate = GPIOx_AF_GPIO
   └─ 外设复用引脚：按外设要求设 Mode/Pull/SchmittTrigger，Alternate 设为对应 GPIOx_y_AF_xxx 宏
3. LHL_GPIO_Init(pGPIOx, &GPIO_InitStructure)   // 自动使能 AHB GPIO 时钟，并先配 CON0(AFIO) 再配上下拉/SMT/DR/OE/IE
4. [输出脚推荐] 调用 LHL_GPIO_SetPins() / LHL_GPIO_ResetPins() 设定明确初始电平
5. [如需外部中断] 调用 LHL_GPIO_SetEXTILine(pGPIOx, GPIO_PIN_n) 绑定到 EXTI_LINE_n
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：推挽输出（LED 控制，原子置位/清零/翻转）

```c
void GPIO_Led_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.Pin            = GPIO_PIN_0;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    /* 默认熄灭（假设低电平点亮） */
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);
}

/* 使用示例：
 * LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0); // 点亮
 * LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_0); // 翻转
 */
```

### 5.2：带内部上拉 + 施密特触发的按键轮询输入

```c
void GPIO_Key_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.Pin            = GPIO_PIN_3;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_2mA;  /* 输入模式仍显式赋值，防栈随机值写脏 DR */
    GPIO_InitStructure.Pull           = GPIO_PULLUP;       /* 若外部已有上拉可改 GPIO_NOPULL */
    GPIO_InitStructure.SchmittTrigger = ENABLE;            /* 开启施密特滞回抗抖动 */
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
}

bool GPIO_Key_IsPressed(void)
{
    return (LHL_GPIO_ReadPin(pGPIO0, GPIO_PIN_3) == GPIO_PIN_RESET);
}
```

### 5.3：开漏输出（软件模拟 I2C / 单总线通信脚）

```c
void GPIO_OpenDrain_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* P2.0 / P2.1 同时配置为开漏输出，需配合外部上拉电阻（或内部弱上拉） */
    GPIO_InitStructure.Pin            = GPIO_PIN_0 | GPIO_PIN_1;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_OD;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_PULLUP;
    GPIO_InitStructure.SchmittTrigger = ENABLE;            /* 若需读回总线电平，保持施密特开启 */
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO2, &GPIO_InitStructure);

    /* 释放总线为高阻高电平 */
    LHL_GPIO_SetPins(pGPIO2, GPIO_PIN_0 | GPIO_PIN_1);
}
```

### 5.4：低功耗未用引脚高阻模拟化（保护 SWD 引脚！）

```c
/* 将某组未使用的非 SWD 引脚置为模拟输入高阻态，降低 DeepSleep 漏电流 */
void GPIO_SetUnusedAnalog(GPIO_TypeDef *pGPIOx, uint16_t pinMask)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 保护 P2.3(SWCLK) 与 P2.4(SWDIO)，避免调试失联 */
    if (pGPIOx == pGPIO2)
    {
        pinMask &= ~(GPIO_PIN_3 | GPIO_PIN_4);
    }
    if (pinMask == 0U)
    {
        return;
    }

    GPIO_InitStructure.Pin            = pinMask;
    GPIO_InitStructure.Mode           = GPIO_MODE_ANALOG;
    GPIO_InitStructure.Current        = GPIO_CURRENT_2mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIOx, &GPIO_InitStructure);
}
```

### 5.5：运行时动态切换引脚复用（如 UART_RX ↔ 普通 GPIO）

```c
/* 注意：LHL_GPIO_SetAFIO 第 2 个参数是引脚序号 GPIO_t（0~7），不是位掩码 GPIO_PIN_x！ */
void GPIO_SwitchP14_ToUartRx(void)
{
    LHL_GPIO_SetAFIO(pGPIO1, GPIO_4, GPIO1_4_AF_SIN0);
}

void GPIO_SwitchP14_ToNormalIO(void)
{
    LHL_GPIO_SetAFIO(pGPIO1, GPIO_4, GPIOx_AF_GPIO);
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **GPIO → EXTI** | `EXTI` (`pINT_SEL`) | 先 `LHL_GPIO_Init()` 配为输入（或带输入的复用功能如 UART RX），再调 `LHL_GPIO_SetEXTILine(pGPIOx, GPIO_PIN_n)` 映射到 `EXTI_LINE_n` | `P0.n` / `P1.n` / `P2.n` 共享同一条 `EXTI_LINE_n`，同一时刻只能映射其中一个端口的 Pin `n` |
| **GPIO ↔ 所有数字外设** | `UART`/`SPI`/`I2C`/`TIM`/`LPTIM`/`MIO` | `LHL_GPIO_Init()` 先写 `CON0`（AFIO）再写方向与电气属性，建议**先配 GPIO 再调外设 `Init`** | 输出类复用脚（TX/MOSI/PWM）配 `OUTPUT_PP` + `SchmittTrigger=DISABLE`；输入类复用脚（RX/MISO/IC/ETR）配 `INPUT` + `SchmittTrigger=ENABLE`；I2C 配 `OUTPUT_OD` |
| **GPIO → XLINK** | `XLINK` (`XB_IN0~3` / `XB_OUT0~3`) | 将支持 AF6 的引脚复用为 `GPIOx_y_AF_XB_INn` 或 `XB_OUTn`，作为交叉开关的外部信号输入/输出脚 | 多个引脚都有相同的 `XB_INn` 复用选项时，避免同时把两个引脚都复用为同一 `XB_INn` 造成输入冲突 |
| **GPIO + PWR** | `PWR`（DeepSleep） | 休眠前将悬空输入脚改为 `GPIO_MODE_ANALOG` 或确定上下拉，避免 CMOS 输入缓冲区直通漏电；需唤醒的引脚保留 `INPUT` + `SchmittTrigger=ENABLE` | 若用 `P2.3`/`P2.4` 做普通 IO，量产前才启用，且必须在 `main()` 开头加 ≥1s `LHL_Delay_uS(1000000)` 预留 SWD 救砖窗口 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **栈变量未初始化导致随机改写 `DR`（驱动电流）或 `CON0`**：`LHL_GPIO_Init()` 会无条件写入结构体里的 `Alternate`、`Pull`、`SchmittTrigger`、`Current` 和 `Mode`。哪怕只配置输入引脚（如 `GPIO_EXTI` 例程漏写 `Current`），也会把栈上垃圾值的低 2 位写进 `pGPIOx->DR`！务必给全部字段赋值（或先 `memset(&init, 0, sizeof(init))`）。
2. **`P2.3`/`P2.4`（SWCLK/SWDIO）复用编号与普通脚相反**：所有普通引脚的 `AF0` 是普通 GPIO（`GPIOx_AF_GPIO = 0`），唯独 `P2.3`/`P2.4` 的 `AF0` 是 SWD（`GPIO2_3_AF_SWCLK = 0` / `GPIO2_4_AF_SWDIO = 0`），**`AF1` 才是普通 GPIO**（`GPIO2_3_AF_GPIO = 1` / `GPIO2_4_AF_GPIO = 1`）。一旦误将 `P2.3`/`P2.4` 切到非 AF0，调试器立即断连，需要按住复位脚上电擦除芯片才能恢复。
3. **`LHL_GPIO_SetAFIO()` 与其他 API 的引脚参数类型不同**：`LHL_GPIO_SetAFIO(pGPIOx, GPIO_x, af)` 的第 2 参数是 **0~7 序号枚举 `GPIO_t`**（如 `GPIO_4`），内部直接 `GPIO_x << 2` 计算偏移；而 `ReadPin`/`WritePin`/`SetCurrent`/`SetEXTILine` 接收的是**位掩码 `GPIO_PIN_x`**（如 `GPIO_PIN_4 = 0x10`）。若把 `GPIO_PIN_4` 误传给 `SetAFIO`，会移位 64 位导致完全失效！
4. **`LHL_GPIO_SetCurrent()` 与 `LHL_GPIO_SetEXTILine()` 仅支持单引脚**：两者内部都调用 `LHL_Get_PinPosition(GPIO_Pin_x)` 找单个 bit 位置，**切勿传入按位或的多引脚掩码**（如 `GPIO_PIN_0 | GPIO_PIN_1`）。
5. **开漏/推挽输出模式不会主动操作 `IE` 位**：查看 `lh32m0g3x_gpio.c` 第 103~114 行，`GPIO_MODE_OUTPUT_PP` / `GPIO_MODE_OUTPUT_OD` 仅修改 `OE` 和 `OD`，不修改 `IE`；因此若某引脚先被设为 `ANALOG`（清了 `IE`）再改为 `OUTPUT_OD` 想回读总线电平，需手动置位 `pGPIOx->IE |= pin` 才能读到正确外部电平。
6. **源码注释笔误提示**：`lh32m0g3x_gpio.c` 第 199、211 行中，`LHL_GPIO_SetPins` 的中文注释误写成了“清零特定引脚”、`LHL_GPIO_ResetPins` 误写成了“置位特定引脚”；**请以函数名和实际代码为准**：`SetPins` 写 `OSET`（输出高电平），`ResetPins` 写 `OCLR`（输出低电平）。
7. **`LHL_GPIO_DeInit()` 是全局复位**：该函数无端口参数，一旦调用会复位全部 `pGPIO0/1/2` 寄存器并关闭 GPIO 时钟，只应在系统初始化最开头调用一次。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `GPIO` | P0.0 推挽输出 LED 闪烁 | `LHL_GPIO_DeInit` / `LHL_GPIO_Init` / `SetPins` / `ResetPins` 最小示例 |
| `GPIO_EXTI` | P0.3 输入 + 施密特触发 + P0.0 翻转 | 输入与输出组合及 `LHL_GPIO_SetEXTILine` 用法 |
| `PWR_DeepSleep_EXTI` | 低功耗下按键唤醒与 LED 指示 | DeepSleep 前后 GPIO 状态管理与防锁死上电延时 |
| `PWM_P05` | P0.5 复用 `GPIO0_5_AF_TIM1_CH1` | 定时器输出引脚复用配置 |
| `Template_Minimal` | 工程默认初始化模板 | 串口复用与 `LHL_GPIO_Init` 标准结构体写法 |
