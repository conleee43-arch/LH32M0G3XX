# OWI 驱动参考（单线通信接口寄存器视图、DAC/OWI2 复用与选型边界）

> **说明**：整理 SDK V4.0.0 中 `lh32m0g3x_owi.h`、`Device/LH32M0G3x/lh32m0g3x.h`、`lh32m0g3x_lhl_config.h`、`lh32m0g3x_dac.h` 与 `lh32m0g3x_gpio.h` 中真实存在的 OWI 引用与寄存器定义，明确驱动缺失边界与替代实现方式。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_owi.h`、`inc/lh32m0g3x_lhl_config.h`、`inc/lh32m0g3x_gpio.h`、`inc/lh32m0g3x_dac.h/.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及全仓库 OWI 引用检索。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明（严格核对自 SDK V4.0.0 源码） |
| :--- | :--- |
| **硬件归属与基址** | **`pOWI`**（`OWI_BASE = 0x40012840`），位于 AFE 模拟前端地址空间内（紧邻 `AFE_BASE = 0x40012800` 与 `DAC_BASE = 0x40012850`），属于芯片模拟子系统/产测标定单线接口 |
| **关联硬件能力** | 从芯片头文件寄存器映射可知，OWI 在硬件上存在三处耦合能力：① **`pOWI` 单线通信寄存器组**（`CTRL`/`QUIT`/`CFG`/`STATUS`，配合 `pAFE->PAGE` 指定访问基址页）；② **DAC 复用单线输出**（`DAC_OUT_MODE_t::OWI_OUTPUT` + `pDAC->AOUT_REG0`/`AOUT_REG1`）；③ **`OWI2` 引脚复用输出 AFE PWM**（`AFE_PWM_CTRL_OWI2_OUT_EN_Msk`） |
| **SDK V4.0.0 驱动现状（重大边界）** | ① **仓库中不存在 `lh32m0g3x_owi.c`**，也**没有任何 OWI 官方例程**；<br>② `lh32m0g3x_owi.h` 仅定义了 1 个宏 `#define OWI_EN (0x00000001U)`，**无任何 `LHL_OWI_*` 函数或初始化结构体**；<br>③ `lh32m0g3x.h` 仅给出 `OWI_TypeDef` 的 4 个寄存器名，**未提供其内部位域宏**，且全芯片无独立 OWI 中断号（`IRQn_Type`）与 DMAMUX 请求源 |
| **工程选型建议** | - **若需驱动外部通用 1-Wire 传感器（如 DS18B20、DHT11、单线 EEPROM）**：**不要使用 `pOWI`**（它不是通用 1-Wire 主机控制器且无库函数），请直接使用 **GPIO 开漏 + `LHL_Delay_uS()`（见第 5.4 节）** 或使用 **MIO** 构建自定义时序。<br>- **若需启用芯片内建 OWI 单线通信 / DAC 模拟口 OWI 输出 / OWI2 引脚 PWM 输出**：按本文档启用 `USE_LHL_OWI` 并通过寄存器与《LH32M0G3x 用户手册》配合配置 |

---

## 2. 硬依赖与资源清单

| 资源项 | OWI 精确规格 |
| :--- | :--- |
| **编译宏开关（必配）** | 必须在工程 `lh32m0xx_lhl.h` 中、且在 `#include "lh32m0g3x_lhl_config.h"` **之前**定义 **`#define USE_LHL_OWI`**（该开关独立于 `USE_LHL_DRIVERS`） |
| **外设实例指针** | `pOWI`（`0x40012840`）；同子系统关联实例：`pAFE`（`0x40012800`）、`pDAC`（`0x40012850`） |
| **时钟源与使能** | 无独立 `RCC_APB*ENR_OWIEN` 使能位；因 `OWI_BASE` 位于 `AFE` 地址空间内，访问 `pOWI` / `pAFE` 前需开启 **`RCC_APB2ENR_AFEEN_Msk`**；使用 DAC 的 `OWI_OUTPUT` 模式时 `LHL_DAC_Init()` 会自动同时开启 **`RCC_APB2ENR_AFEEN_Msk`** 与 **`RCC_APB1ENR_DACEN_Msk`** |
| **引脚复用（`OWI2`）** | `P0.5`：**`GPIO0_5_AF_OWI2`**（AF3，互斥 `CTS0`/`SDA`/`MIO_D1`/`TIM1_CH1`/`XB_OUT1`）<br>`P2.2`：**`GPIO2_2_AF_OWI2`**（AF2，互斥 `ECLKOUT`/`MIO_D2`/`LPTIM_CH1`/`XB_IN2`） |
| **DMA / NVIC** | 无独立 `IRQn_Type` 中断向量，无 `DMAMUX_REQ_SRC_t` 请求源 |

---

## 3. 精确 API、结构体、寄存器与全仓库引用速查

### 3.1 `lh32m0g3x_owi.h` 完整有效内容

```c
/* Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_owi.h（文件仅此 1 个有效宏，无函数、无结构体） */
#ifndef __lh32m0g30x_OWI_H
#define __lh32m0g30x_OWI_H
#include "lh32m0xx_lhl.h"

#define OWI_EN (0x00000001U)
#endif
```

### 3.2 `Device/LH32M0G3x/lh32m0g3x.h` 寄存器结构体与关联位域

```c
/* 1. OWI 模块寄存器定义（0x40012840，头文件中未进一步拆分子位域宏） */
typedef struct {
    __RW uint32_t CTRL;    /* 偏移 0x00：OWI 控制寄存器（结合 OWI_EN = 0x00000001U） */
    __RW uint32_t QUIT;    /* 偏移 0x04：OWI 退出寄存器 */
    __RW uint32_t CFG;     /* 偏移 0x08：OWI 配置寄存器 */
    __RW uint32_t STATUS;  /* 偏移 0x0C：OWI 状态寄存器 */
} OWI_TypeDef;

#define OWI_BASE  ((uint32_t)0x40012840)
#define pOWI      ((OWI_TypeDef *)OWI_BASE)

/* 2. AFE 中与 OWI 关联的寄存器及位掩码（pAFE = 0x40012800） */
// pAFE->PAGE     (ADDR_AFE_PAGE     = 0x40012804, 复位值 AFE_PAGE_RESET = 0x400128)
#define AFE_PAGE_PAGE_Msk            ((uint32_t)0xffffff) /* OWI 访问寄存器的基地址页 */
#define AFE_PAGE_PAGE_Pos            ((uint32_t)0)
// ADDR_AFE_PAGE_KEY                 = 0x40012838（注：AFE_TypeDef 结构体中未列出此字段！）

// pAFE->PWM_CTRL (ADDR_AFE_PWM_CTRL = 0x40012814, 复位值 AFE_PWM_CTRL_RESET = 0x2c)
#define AFE_PWM_CTRL_PRE_DIV_Msk     ((uint32_t)0x1f)     /* PWM 预分频，周期 = Tsys_clk*2*(PRE_DIV+1) */
#define AFE_PWM_CTRL_LACTH_EN_Msk    ((uint32_t)0x20)     /* PWM 计数开始时锁存输入数据（SDK 原拼写 LACTH） */
#define AFE_PWM_CTRL_OWI2_OUT_EN_Msk ((uint32_t)0x80)     /* 从 OWI2 引脚输出 PWM */
#define AFE_PWM_CTRL_SRC_SEL_Msk     ((uint32_t)0x300)    /* PWM 数据源选择 */

/* 3. DAC 中与 OWI 关联的枚举与寄存器（pDAC = 0x40012850） */
// DAC_OUT_MODE_t::OWI_OUTPUT = 1u （见 lh32m0g3x_dac.h）
// pDAC->AOUT_REG0 (ADDR_DAC_AOUT_REG0 = 0x40012860, 复位值 0x0000): DAC_AOUT_REG0_AOUT_REG0_Msk (0xffff)
// pDAC->AOUT_REG1 (ADDR_DAC_AOUT_REG1 = 0x40012864, 复位值 0x1000): DAC_AOUT_REG1_AOUT_REG1_Msk (0xffff)
```

### 3.3 全仓库 OWI 真实引用总清单（已排除无关拼写）

| 仓库路径 | 行号 | 精确符号 / 用途 |
| :--- | :--- | :--- |
| `Device/LH32M0G3x/lh32m0g3x.h` | L618~629 | `OWI_TypeDef`、`OWI_BASE (0x40012840)`、`pOWI` |
| `Device/LH32M0G3x/lh32m0g3x.h` | L795/3311/6523/6532 | `AFE_PAGE_PAGE_Msk`（OWI 访问寄存器基地址）、`ADDR_AFE_PAGE`、`ADDR_AFE_PAGE_KEY` |
| `Device/LH32M0G3x/lh32m0g3x.h` | L799/3341/6527 | `AFE_PWM_CTRL_OWI2_OUT_EN_Msk`（从 OWI2 引脚输出 PWM） |
| `Device/LH32M0G3x/lh32m0g3x.h` | L815~816/3426~3431 | `DAC_AOUT_REG0` / `DAC_AOUT_REG1`（DAC 做 OWI 输出时逻辑电平对应的 DAC Code） |
| `Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_lhl_config.h` | L310~312 | `#ifdef USE_LHL_OWI` → `#include "lh32m0g3x_owi.h"` |
| `Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_owi.h` | L36 | `#define OWI_EN (0x00000001U)` |
| `Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_gpio.h` | L211, L298 | `GPIO0_5_AF_OWI2 (3)`、`GPIO2_2_AF_OWI2 (2)` |
| `Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_dac.h` | L27 | `DAC_OUT_MODE_t::OWI_OUTPUT = 1u` |
| `Example/LH32M0G3x/G314_HART/main.c` | L132 | 注释提及 `DAC_InitStructure.Output_Mode = DAC_OUTPUT;`（选择模拟输出而非 OWI 或 PWM） |

> **禁用/缺失符号警告**：
> 1. **不存在任何 `LHL_OWI_*` 函数**（无 `LHL_OWI_Init` / `DeInit` / `Read` / `Write` 等）且不存在 `lh32m0g3x_owi.c`，切勿编造调用。
> 2. **切勿将 `RTC_CRH_OWIE_Msk` / `RTC_IT_OWIE` 误当作 OWI 中断**：该缩写含义是 RTC 32 位计数器**溢出中断使能（Overflow Interrupt Enable）**，与单线通信 OWI 无关。

---

## 4. 标准初始化流水线

```text
1. 在工程 lh32m0xx_lhl.h 顶部（#include "lh32m0g3x_lhl_config.h" 之前）添加：
   #define USE_LHL_OWI
2. 按实际目标场景选择对应分支：
   ├─ [路径 A: pOWI 寄存器级使能]   开 APB2 AFE 时钟 -> 依芯片手册配置 pOWI->CFG / CTRL (OWI_EN) / pAFE->PAGE
   ├─ [路径 B: DAC 复用 OWI 输出]   LHL_DAC_Init(Output_Mode = OWI_OUTPUT) -> 配 pDAC->AOUT_REG0 / AOUT_REG1 -> LHL_DAC_Start()
   ├─ [路径 C: OWI2 引脚输出 PWM]   LHL_GPIO_Init(P0.5 AF3 或 P2.2 AF2 = OWI2) -> 开 AFE 时钟 -> 置位 pAFE->PWM_CTRL 的 OWI2_OUT_EN
   └─ [路径 D: 外部 1-Wire 传感器]  绕过 pOWI，采用任意 GPIO 开漏上拉 + LHL_Delay_uS() 实现标准 1-Wire 时序
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：启用 `USE_LHL_OWI` 宏与 `pOWI` 寄存器最小使能/状态查询骨架

```c
/* 1. 在工程 lh32m0xx_lhl.h 的 "#include \"lh32m0g3x_lhl_config.h\"" 之前添加：
 *    #define USE_LHL_OWI
 */

/* 2. 使能 AFE 时钟并操作 pOWI（具体 CFG/STATUS 位定义请严格核对芯片参考手册） */
void OWI_RegBase_Enable(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2ENR_AFEEN_Msk, ENABLE);
    pOWI->CTRL |= OWI_EN;
}

uint32_t OWI_RegBase_GetStatus(void)
{
    return pOWI->STATUS;
}
```

### 5.2：配置 DAC 为 `OWI_OUTPUT` 复用模式（两电平 DAC Code 设定）

```c
void DAC_OWI_Output_Config(uint16_t lowCode, uint16_t highCode)
{
    DAC_InitTypeDef dac;

    /* LHL_DAC_Init 内部会自动开启 AFE(APB2) 与 DAC(APB1) 时钟 */
    dac.Output_Mode        = OWI_OUTPUT;             /* 选择 DAC 复用 OWI 输出模式 */
    dac.DAC_Mode           = DAC_VOLTAGE_MODE;       /* 或按外部环路选 DAC_CURRENT_MODE */
    dac.DAC_Voltage_Range  = DAC_VOLTAGE_RANGE_2P5V;
    dac.CLoad_Capability   = DAC_CLOAD_0_to_100pF;
    dac.LoopN_Div          = DISABLE;
    dac.Filter             = DISABLE;
    dac.Trigger            = DAC_TRIGGER_SOFTWARE;
    dac.PWM_Drive_Strength = DAC_DRV_STR_WEAKEST;
    LHL_DAC_Init(&dac);

    /* 写入 OWI 逻辑 0 / 1 对应的 DAC 码值（注意寄存器复位默认值为 REG0=0x0000, REG1=0x1000） */
    pDAC->AOUT_REG0 = (uint32_t)lowCode & DAC_AOUT_REG0_AOUT_REG0_Msk;
    pDAC->AOUT_REG1 = (uint32_t)highCode & DAC_AOUT_REG1_AOUT_REG1_Msk;

    LHL_DAC_Start();
}
```

### 5.3：通过 `OWI2` 引脚（`P0.5`）输出 AFE 硬件 PWM

```c
void OWI2_AFE_PWM_Enable(uint8_t preDiv, uint8_t srcSel)
{
    GPIO_InitTypeDef gpio;
    uint32_t ctrl;

    /* P0.5 -> OWI2（也可换用 P2.2 + GPIO2_2_AF_OWI2） */
    gpio.Pin            = GPIO_PIN_5;
    gpio.Mode           = GPIO_MODE_OUTPUT_PP;
    gpio.Current        = GPIO_CURRENT_4mA;
    gpio.Pull           = GPIO_NOPULL;
    gpio.SchmittTrigger = DISABLE;
    gpio.Alternate      = GPIO0_5_AF_OWI2;
    LHL_GPIO_Init(pGPIO0, &gpio);

    RCC_APB2PeriphClockCmd(RCC_APB2ENR_AFEEN_Msk, ENABLE);

    ctrl  = pAFE->PWM_CTRL;
    ctrl &= ~(AFE_PWM_CTRL_PRE_DIV_Msk | AFE_PWM_CTRL_SRC_SEL_Msk);
    ctrl |= (((uint32_t)preDiv << AFE_PWM_CTRL_PRE_DIV_Pos) & AFE_PWM_CTRL_PRE_DIV_Msk)
          | (((uint32_t)srcSel << AFE_PWM_CTRL_SRC_SEL_Pos) & AFE_PWM_CTRL_SRC_SEL_Msk)
          | AFE_PWM_CTRL_LACTH_EN_Msk
          | AFE_PWM_CTRL_OWI2_OUT_EN_Msk;
    pAFE->PWM_CTRL = ctrl;
}
```

### 5.4：外部标准 1-Wire 器件（如 DS18B20）推荐替代实现（GPIO 开漏 + `LHL_Delay_uS`）

> 若业务目标是读取 DS18B20 等外部单总线传感器，直接复用下列代码即可，无需启用 `pOWI`。

```c
#define ONEWIRE_PORT  pGPIO0
#define ONEWIRE_PIN   GPIO_PIN_5  /* 需外接 4.7kΩ 上拉电阻到 VDD */

void OneWire_GPIO_Init(void)
{
    GPIO_InitTypeDef gpio;
    gpio.Pin            = ONEWIRE_PIN;
    gpio.Mode           = GPIO_MODE_OUTPUT_OD;   /* 开漏输出，释放即呈高电平且可读引脚状态 */
    gpio.Current        = GPIO_CURRENT_8mA;
    gpio.Pull           = GPIO_PULLUP;
    gpio.SchmittTrigger = ENABLE;
    gpio.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(ONEWIRE_PORT, &gpio);
    LHL_GPIO_SetPins(ONEWIRE_PORT, ONEWIRE_PIN);
}

/* 标准 1-Wire 复位与存在脉冲检测：返回 0 表示检测到从机应答 */
uint8_t OneWire_Reset(void)
{
    uint8_t presence;
    LHL_GPIO_ResetPins(ONEWIRE_PORT, ONEWIRE_PIN);
    LHL_Delay_uS(480);                           /* 拉低 >= 480us */
    LHL_GPIO_SetPins(ONEWIRE_PORT, ONEWIRE_PIN); /* 释放总线 */
    LHL_Delay_uS(70);
    presence = (uint8_t)LHL_GPIO_ReadPin(ONEWIRE_PORT, ONEWIRE_PIN); /* 0=存在脉冲 */
    LHL_Delay_uS(410);
    return presence;
}

void OneWire_WriteBit(uint8_t bit)
{
    __disable_irq();
    LHL_GPIO_ResetPins(ONEWIRE_PORT, ONEWIRE_PIN);
    if (bit) { LHL_Delay_uS(6);  LHL_GPIO_SetPins(ONEWIRE_PORT, ONEWIRE_PIN); LHL_Delay_uS(64); }
    else     { LHL_Delay_uS(60); LHL_GPIO_SetPins(ONEWIRE_PORT, ONEWIRE_PIN); LHL_Delay_uS(10); }
    __enable_irq();
}

uint8_t OneWire_ReadBit(void)
{
    uint8_t bit;
    __disable_irq();
    LHL_GPIO_ResetPins(ONEWIRE_PORT, ONEWIRE_PIN);
    LHL_Delay_uS(6);
    LHL_GPIO_SetPins(ONEWIRE_PORT, ONEWIRE_PIN);
    LHL_Delay_uS(9);
    bit = (uint8_t)LHL_GPIO_ReadPin(ONEWIRE_PORT, ONEWIRE_PIN);
    __enable_irq();
    LHL_Delay_uS(55);
    return bit;
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **OWI ↔ AFE** | `pAFE` | `pOWI` 位于 AFE 地址段（`0x40012840`），通过 `pAFE->PAGE` 指定 OWI 访问基址页，`pAFE->PWM_CTRL.OWI2_OUT_EN` 控制 `OWI2` 引脚 PWM 输出 | 修改 `pAFE->PAGE` 时注意安全锁地址 `ADDR_AFE_PAGE_KEY (0x40012838)`（需按手册写入解锁键）；`pAFE` 依赖 `RCC_APB2ENR_AFEEN_Msk` |
| **OWI ↔ DAC** | `pDAC` | `DAC_Init.Output_Mode = OWI_OUTPUT` 将 DAC 模拟输出端切换为 OWI 两电平码值输出（`AOUT_REG0`/`AOUT_REG1`） | 与正常 `DAC_OUTPUT`（如 4~20mA 电流环/电压输出）**互斥**，不可同时使用 |
| **OWI2 引脚避让** | `I2C` / `TIM1` / `LPTIM` / `MIO` | `P0.5` 与 `SDA`/`TIM1_CH1`/`MIO_D1` 互斥；`P2.2` 与 `LPTIM_CH1`/`MIO_D2`/`ECLKOUT` 互斥 | 启用 `GPIO0_5_AF_OWI2` 或 `GPIO2_2_AF_OWI2` 时需先核查《01_芯片资源与冲突检查表》避免功能碰撞 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **SDK 无 `lh32m0g3x_owi.c` 且无任何 `LHL_OWI_*` 库函数**：不要假设存在类似 `LHL_OWI_Init()` 的 API；`lh32m0g3x_owi.h` 仅导出 1 个宏 `OWI_EN (0x00000001U)`。
2. **`#define USE_LHL_OWI` 位置必须早于 `#include "lh32m0g3x_lhl_config.h"`**：因为 `lh32m0g3x_lhl_config.h` 第 310 行检查 `#ifdef USE_LHL_OWI` 决定是否包含 `lh32m0g3x_owi.h`，写在包含语句之后将完全不生效。
3. **勿混淆 `RTC_IT_OWIE` 与 OWI**：`lh32m0g3x_rtc.h` / `lh32m0g3x.h` 中的 `OWIE` 是 RTC 溢出中断（Overflow Interrupt Enable），与单线通信 OWI 毫无关系。
4. **`DAC_AOUT_REG0` / `DAC_AOUT_REG1` 头文件注释存在复制笔误**：`lh32m0g3x.h` 第 3426 行与第 3430 行均注释为“DAC 做 OWI 输出时逻辑高对应的 Code”，但复位值分别为 `DAC_AOUT_REG0_RESET = 0x0` 与 `DAC_AOUT_REG1_RESET = 0x1000`（实为两电平分别对应逻辑 0 与逻辑 1），实操前须结合参考手册或示波器确认。
5. **`AFE_TypeDef` 结构体末尾未包含 `PAGE_KEY` 字段**：`lh32m0g3x.h` 定义了 `#define ADDR_AFE_PAGE_KEY 0x40012838`，但 `AFE_TypeDef` 到偏移 `0x30`（`USERKEY`）即结束；如需读写该地址须通过 `*(volatile uint32_t *)ADDR_AFE_PAGE_KEY`。
6. **`AFE_PWM_CTRL_LACTH_EN_Msk` 存在 SDK 拼写异常**：头文件中将 `LATCH` 拼写成了 **`LACTH`**（第 3339 行），引用宏时必须严格按 `LACTH` 拼写否则编译报错。
7. **外部 1-Wire 器件请用 GPIO 模拟而非 `pOWI`**：接 DS18B20 等标准 1-Wire 从器件时，使用第 5.4 节代码配合 `LHL_Delay_uS()` 时，位读写窗口期间需短时关中断（`__disable_irq()`）防止高优先级中断打断微秒级时序，且确保系统主频 ≥ 4MHz 以保证微秒延时精度。

### 7.2 仓库原始参考引用索引

| 仓库文件 | 类型 | 参考价值 |
| :--- | :--- | :--- |
| `Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_owi.h` | 驱动头文件（无 `.c`） | 核实 `OWI_EN` 唯一宏定义 |
| `Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_lhl_config.h` | 总控配置头 | 核实 `USE_LHL_OWI` 独立包含条件 |
| `Device/LH32M0G3x/lh32m0g3x.h` | 芯片寄存器头 | 核实 `OWI_TypeDef`、`AFE_PAGE`、`AFE_PWM_CTRL`、`DAC_AOUT_REG0/1` |
| `Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_dac.h` & `lib/lh32m0g3x_dac.c` | DAC 驱动 | 核实 `OWI_OUTPUT` 枚举及 `LHL_DAC_Init()` 时钟使能路径 |
| `Example/LH32M0G3x/G314_HART/main.c` | 综合例程（唯一提及 OWI 的例程） | 第 132 行注释说明 `DAC_OUTPUT` 与 `OWI_OUTPUT`/`PWM` 互斥选型（仓库无独立 OWI 例程） |
