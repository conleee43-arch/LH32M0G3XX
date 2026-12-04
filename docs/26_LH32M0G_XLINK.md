# XLINK 驱动参考（CROSS_LINK 硬件事件路由与逻辑反相矩阵）

> **说明**：覆盖 `lh32m0g3x_xlink.h/.c` 的 XLINK0 全路由矩阵、XLINK1 逻辑单元与反相接口 `LHL_XLINK_InvertSingal`、GPIO `XB_IN/OUT` 引脚映射、边沿检测中断/DMA 扩展接口及源码已知问题（`XLINK0_OUTPUT_LPTIM2_CL` 地址截断 Bug 与旧例程过期枚举），与 [02_外设互联胶水层.md](file:///C:/LH32M0G/LHL_FW_LH32M0_V4.0.0/docs/02_外设互联胶水层.md) 保持一致。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_xlink.h`、`lib/lh32m0g3x_xlink.c`、`inc/lh32m0g3x_gpio.h`、`Device/LH32M0G3x/lh32m0g3x.h` 及 `CROSS_LINK`、`ADC_Dual_Hardware_Trigger` 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 1 个全芯片硬件交叉互联模块：**`pCROSSLINK`**（基址 `CROSSLINK_BASE = 0x40019000`），内部包含 **XLINK0 路由矩阵**、**XLINK1 + Logic Union（LU0/LU1）逻辑运算单元**、**4 路边沿检测器（ED0~ED3）** 与 **软件同步触发器（`SOFT_SYNC`）** |
| **XLINK0 路由矩阵** | 将 **22 个输入源**（常量高低电平、外部引脚 `XB_IN0~3`、TIM1/2、LPTIM1/2、BTIM1/2、ADC0/1、RTC、FAULT、SOFT_SYNC、PMU、LU_OUT0/1）任意一对一或一对多直连至 **17 个输出目标**（ED0~3、外部引脚 `XB_OUT0~3`、ADC0/1 触发、DAC 同步、TIM1/2 ITR0、MIO 触发、LPTIM1/2 CL） |
| **XLINK1 逻辑单元** | 提供 2 路逻辑单元输出 **`XLINK1_OUTPUT_LU_OUT0`** / **`XLINK1_OUTPUT_LU_OUT1`**，各接收 4 路输入（A/B/C/D）；SDK 封装了单输入取反函数 `LHL_XLINK_InvertSingal()`，便于把低有效按键（下降沿）翻转为上升沿去触发 ADC/TIM |
| **边沿检测扩展** | `XLINK0_OUTPUT_ED0~3` 可经 `pCROSSLINK->CROSS_LINK0_CTR0` 检测边沿，产生 `CROSSLINK_IRQn (4)` 中断或 `REQUEST_SOURCE_XLINK_OUT0~3` DMA 请求（**注意：`IENx` 与 `DENx` 不可同时置 1**） |
| **能力边界** | ① **库函数严重 Bug**：`LHL_XLINK_Init()` 对 `XLink_0_Output` 执行 `& 0x0F` 掩码，导致 **`XLINK0_OUTPUT_LPTIM2_CL` (`0x0010U`) 被错误截断为 `0x00`**，实际改写了 `ED0` 而非 `LPTIM2_CL`（必须使用第 5.4 节寄存器绕行写法）；<br>② SDK 仅封装了直连与单路反相，`XLINK_InitTypeDef` 中的 `XLink_1_Input` / `Logic_Unit` / `Edge_Detection` 均为保留字段，库函数未实现 |

---

## 2. 硬依赖与资源清单

| 资源项 | 规格与说明 |
| :--- | :--- |
| **时钟源与使能** | APB2 (`PCLK2`)：**`RCC_APB2ENR_CORSSBAREN_Msk`**（`Bit 30`，**注意 SDK 拼写为 `CORSSBAREN` 而非 `CROSSBAREN`**；`LHL_XLINK_Init` 与 `LHL_XLINK_InvertSingal` 内部均自动开启） |
| **外部输入引脚 (`XB_IN0~3`，均为 AF6)** | • `XB_IN0`：`P0.0(GPIO0_0_AF_XB_IN0)` / `P1.0(GPIO1_0_AF_XB_IN0)` / `P2.0(GPIO2_0_AF_XB_IN0)`<br>• `XB_IN1`：`P0.1(GPIO0_1_AF_XB_IN1)` / `P1.1(GPIO1_1_AF_XB_IN1)` / `P2.1(GPIO2_1_AF_XB_IN1)`<br>• `XB_IN2`：`P0.2(GPIO0_2_AF_XB_IN2)` / `P1.2(GPIO1_2_AF_XB_IN2)` / `P2.2(GPIO2_2_AF_XB_IN2)`<br>• `XB_IN3`：`P0.3(GPIO0_3_AF_XB_IN3)` / `P1.3(GPIO1_3_AF_XB_IN3)` / `P2.3(GPIO2_3_AF_XB_IN3)` *(避开 SWCLK)* |
| **外部输出引脚 (`XB_OUT0~3`，均为 AF6)** | • `XB_OUT0`：`P0.4(GPIO0_4_AF_XB_OUT0)` / `P1.4(GPIO1_4_AF_XB_OUT0)` / `P2.4(GPIO2_4_AF_XB_OUT0)` *(避开 SWDIO)*<br>• `XB_OUT1`：`P0.5(GPIO0_5_AF_XB_OUT1)` / `P1.5(GPIO1_5_AF_XB_OUT1)`<br>• `XB_OUT2`：`P0.6(GPIO0_6_AF_XB_OUT2)` / `P1.6(GPIO1_6_AF_XB_OUT2)`<br>• `XB_OUT3`：`P0.7(GPIO0_7_AF_XB_OUT3)` / `P1.7(GPIO1_7_AF_XB_OUT3)` |
| **GPIO 模式约定** | `XB_INx`：`GPIO_MODE_INPUT` + `SchmittTrigger = ENABLE`；`XB_OUTx`：`GPIO_MODE_OUTPUT_PP` + `SchmittTrigger = DISABLE` |
| **DMAMUX 请求源** | `XLINK0_OUTPUT_ED0~3`（需置 `CROSS_LINK0_CTR0.DEN0~3 = 1`）→ `REQUEST_SOURCE_XLINK_OUT0~3` (27~30) |
| **NVIC 中断** | `CROSSLINK_IRQn` (4) → `CROSSLINK_IRQHandler`（由 `CROSS_LINK0_CTR0.IEN0~3` 使能，向 `STS0~3` 写 1 清除） |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 XLINK0 输入源（`XLINK0_INPUT_SOURCE_t`，共 22 项）

| 分类 | 精确枚举（含不连续编码标注） | 说明 |
| :--- | :--- | :--- |
| **常量电平** | `XLINK0_INPUT_VSS` (`0x00u`)、`XLINK0_INPUT_VDD` (`0x01u`) | 恒定低电平 / 高电平 |
| **外部引脚** | `XLINK0_INPUT_XB_IN0` (`0x02u`) ~ `XLINK0_INPUT_XB_IN3` (`0x05u`) | 需先将对应 GPIO 配为 `AF_XB_INx` |
| **通用定时器** | `XLINK0_INPUT_TIM1_TRGO` (`0x06u`)、`XLINK0_INPUT_TIM1_INT` (`0x07u`)、`XLINK0_INPUT_TIM2_TRGO` (`0x08u`)、`XLINK0_INPUT_TIM2_INT` (`0x09u`) | TIM1/2 触发输出或中断事件 |
| **模拟 ADC** | `XLINK0_INPUT_ADC0_CNV_DONE` (`0x0Au`)、`XLINK0_INPUT_ADC1_CNV_DONE` (`0x0Bu`)、`XLINK0_INPUT_ADC_SYNC` (`0x18u`) | ADC 转换完成或同步信号 |
| **低功耗/基础定时器** | `XLINK0_INPUT_LPTIM1_INT` (`0x10u`)、`XLINK0_INPUT_LPTIM2_INT` (`0x11u`)、`XLINK0_INPUT_BTIM1_TRIGGER` (`0x12u`)、`XLINK0_INPUT_BTIM2_TRIGGER` (`0x13u`) | **注意：不再有 `LPTIM0_INT`！** |
| **系统与软触发** | `XLINK0_INPUT_RTC_ALARM` (`0x14u`)、`XLINK0_INPUT_FAULT` (`0x15u`)、`XLINK0_INPUT_SOFT_SYNC` (`0x16u`)、`XLINK0_INPUT_PMU` (`0x17u`) | 写 `pCROSSLINK->SOFT_SYNC` 可产生一次 `SOFT_SYNC` 脉冲 |
| **逻辑单元输出** | `XLINK0_INPUT_LU_OUT0` (`0x19u`)、`XLINK0_INPUT_LU_OUT1` (`0x1Au`) | 承接 `LHL_XLINK_InvertSingal()` 输出 |

### 3.2 XLINK0 输出目标（`XLINK0_OUTPUT_PORT_t`，共 17 项）

> 枚举值编码规律：`低 8 位 = 寄存器字节偏移`，`高 8 位 = 寄存器内位偏移 (5-bit 域)`。

| 分类 | 精确枚举与编码值 | 对应寄存器与位域 |
| :--- | :--- | :--- |
| **边沿检测/DMAMUX** | `XLINK0_OUTPUT_ED0` (`0x0000U`)、`ED1` (`0x0800U`)、`ED2` (`0x1000U`)、`ED3` (`0x1800U`) | `CROSS_LINK0_SEL0` `[4:0]`/`[12:8]`/`[20:16]`/`[28:24]` |
| **外部输出引脚** | `XLINK0_OUTPUT_XB_OUT0` (`0x0004U`)、`XB_OUT1` (`0x0804U`)、`XB_OUT2` (`0x1004U`)、`XB_OUT3` (`0x1804U`) | `CROSS_LINK0_SEL1` |
| **模拟外设触发** | `XLINK0_OUTPUT_ADC0_TRIG` (`0x0008U`)、`XLINK0_OUTPUT_ADC1_TRIG` (`0x0808U`)、`XLINK0_OUTPUT_DAC_SYNC` (`0x1008U`) | `CROSS_LINK0_SEL2` `[4:0]`/`[12:8]`/`[20:16]` |
| **通用定时器/MIO** | `XLINK0_OUTPUT_TIM1_ITR0` (`0x1808U`)、`XLINK0_OUTPUT_TIM2_ITR0` (`0x000CU`)、`XLINK0_OUTPUT_MIO_TRIGGER_IN0` (`0x080CU`)、`XLINK0_OUTPUT_MIO_TRIGGER_IN1` (`0x100CU`) | `CROSS_LINK0_SEL2` `[28:24]` 与 `SEL3` `[4:0]`/`[12:8]`/`[20:16]` |
| **低功耗定时器** | `XLINK0_OUTPUT_LPTIM1_CL` (`0x180CU`)、**`XLINK0_OUTPUT_LPTIM2_CL` (`0x0010U`)** *(库函数 Bug！见 §7.1)* | `SEL3` `[28:24]` 与 `CROSS_LINK0_SEL4` `[4:0]` |

### 3.3 XLINK1 输入与输出枚举（反相专用）

- **`XLINK1_INPUT_SOURCE_t`**（19 项，注意编码与 XLINK0 **不同**，严禁混传！）：
  - `0x00u~0x09u`：`XLINK1_INPUT_TIM1_TRGO`、`TIM1_INT`、`TIM2_TRGO`、`TIM2_INT`、`ADC0_CNV_DONE`、`ADC1_CNV_DONE`、`XB_IN0`、`XB_IN1`、`XB_IN2`、`XB_IN3`
  - `0x0Eu~0x16u`：`XLINK1_INPUT_LPTIM1_INT`、`LPTIM2_INT`、`BTIM1_TRIGGER`、`BTIM2_TRIGGER`、`RTC_ALARM`、`FAULT`、`SOFT_SYNC`、`PMU`、`ADC_SYNC`
- **`XLINK1_LU_OUT_t`**（2 项，值直接为 `CROSS_LINK1_SEL0/1` 的字节偏移）：
  - `XLINK1_OUTPUT_LU_OUT0 = 0x18u`、`XLINK1_OUTPUT_LU_OUT1 = 0x1Cu`

### 3.4 结构体与有效函数清单

```c
typedef struct {
    XLINK0_INPUT_SOURCE_t XLink_0_Input;   /* XLINK0 触发源 */
    XLINK1_INPUT_SOURCE_t XLink_1_Input;   /* Reserved（库函数未使用） */
    XLINK0_OUTPUT_PORT_t  XLink_0_Output;  /* XLINK0 目标端口 */
    uint32_t              Logic_Unit;      /* Reserved（库函数未使用） */
    uint32_t              Edge_Detection;  /* Reserved（库函数未使用） */
} XLINK_InitTypeDef;

void LHL_XLINK_Init(XLINK_InitTypeDef* XLink_Init);
void LHL_XLINK_InvertSingal(XLINK1_INPUT_SOURCE_t Input, XLINK1_LU_OUT_t Output); /* 注意拼写：Singal */
```

> **禁用/错误符号警告**：
> 1. **`XLINK0_INPUT_LPTIM0_INT`**：旧版例程 `ADC_Dual_Hardware_Trigger/main.c` 中的残留名，V4.0.0 已移除，**禁止使用**；请改为 `XLINK0_INPUT_LPTIM1_INT` 或 `XLINK0_INPUT_LPTIM2_INT`。
> 2. **`LHL_XLINK_InvertSignal`**：不存在该拼写！SDK 原始符号是 **`LHL_XLINK_InvertSingal`**。
> 3. **勿通过 `LHL_XLINK_Init()` 配置 `XLINK0_OUTPUT_LPTIM2_CL`**：会误写 `ED0`，请改用 §5.4 绕行写法。

---

## 4. 标准初始化流水线

```text
1. 若涉及外部引脚：LHL_GPIO_Init() 配置 XB_INx (INPUT+Schmitt) / XB_OUTx (OUTPUT_PP) 为 AF6
2. 配置触发源外设（如 LPTIM1 / TIM1）与目标外设的硬件触发模式（如 ADC_TRIGGER_HARDWARE）
3. 按是否需要电平反相分支：
   ├─ [直连触发]  填 XLink_0_Input + XLink_0_Output -> LHL_XLINK_Init(&xlink)
   └─ [反相触发]  ① LHL_XLINK_InvertSingal(XLINK1_INPUT_xxx, XLINK1_OUTPUT_LU_OUT0)
                 ② LHL_XLINK_Init(XLINK0_INPUT_LU_OUT0 -> XLINK0_OUTPUT_xxx)
4. 启动源外设（如 LHL_LPTIM_Start）；目标外设即可在零 CPU 干预下被硬件触发
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：外部引脚直通验证（`P0.3/XB_IN3` → `P0.4/XB_OUT0`）

```c
void XLINK_PinPassThrough_Config(void)
{
    GPIO_InitTypeDef  gpio;
    XLINK_InitTypeDef xlink = {0};

    /* P0.3 -> XB_IN3 */
    gpio.Pin            = GPIO_PIN_3;
    gpio.Mode           = GPIO_MODE_INPUT;
    gpio.Current        = GPIO_CURRENT_4mA;
    gpio.Pull           = GPIO_NOPULL;
    gpio.SchmittTrigger = ENABLE;
    gpio.Alternate      = GPIO0_3_AF_XB_IN3;
    LHL_GPIO_Init(pGPIO0, &gpio);

    /* P0.4 -> XB_OUT0 */
    gpio.Pin            = GPIO_PIN_4;
    gpio.Mode           = GPIO_MODE_OUTPUT_PP;
    gpio.Current        = GPIO_CURRENT_4mA;
    gpio.Pull           = GPIO_NOPULL;
    gpio.SchmittTrigger = DISABLE;
    gpio.Alternate      = GPIO0_4_AF_XB_OUT0;
    LHL_GPIO_Init(pGPIO0, &gpio);

    xlink.XLink_0_Input  = XLINK0_INPUT_XB_IN3;
    xlink.XLink_0_Output = XLINK0_OUTPUT_XB_OUT0;
    LHL_XLINK_Init(&xlink);
}
```

### 5.2：LPTIM1 周期硬件触发 ADC0 + 低有效按键反相触发 ADC1

```c
/* 前提：ADC_0 与 ADC_1 已按 ADC_MODE_SINGLE_CONVERSION + ADC_TRIGGER_HARDWARE 初始化 */
void XLINK_DualAdcTrigger_Config(void)
{
    GPIO_InitTypeDef  gpio;
    XLINK_InitTypeDef xlink = {0};

    /* 路径 A：LPTIM1 中断信号 -> 直连 ADC0 硬件触发（注意用 LPTIM1_INT 而非旧名 LPTIM0_INT） */
    xlink.XLink_0_Input  = XLINK0_INPUT_LPTIM1_INT;
    xlink.XLink_0_Output = XLINK0_OUTPUT_ADC0_TRIG;
    LHL_XLINK_Init(&xlink);

    /* 路径 B：低有效按键 P0.3 (XB_IN3) -> XLINK1 LU_OUT0 反相 -> 上升沿触发 ADC1 */
    gpio.Pin            = GPIO_PIN_3;
    gpio.Mode           = GPIO_MODE_INPUT;
    gpio.Current        = GPIO_CURRENT_4mA;
    gpio.Pull           = GPIO_NOPULL;
    gpio.SchmittTrigger = ENABLE;
    gpio.Alternate      = GPIO0_3_AF_XB_IN3;
    LHL_GPIO_Init(pGPIO0, &gpio);

    LHL_XLINK_InvertSingal(XLINK1_INPUT_XB_IN3, XLINK1_OUTPUT_LU_OUT0);

    xlink.XLink_0_Input  = XLINK0_INPUT_LU_OUT0;
    xlink.XLink_0_Output = XLINK0_OUTPUT_ADC1_TRIG;
    LHL_XLINK_Init(&xlink);
}
```

### 5.3：软件同步脉冲（`SOFT_SYNC`）同时触发多个外设

```c
/* 将 SOFT_SYNC 同时广播给 ADC0 和 DAC_SYNC，写一次 SOFT_SYNC 寄存器实现双外设硬件同拍 */
void XLINK_SoftSyncBroadcast_Config(void)
{
    XLINK_InitTypeDef xlink = {0};

    xlink.XLink_0_Input  = XLINK0_INPUT_SOFT_SYNC;
    xlink.XLink_0_Output = XLINK0_OUTPUT_ADC0_TRIG;
    LHL_XLINK_Init(&xlink);

    xlink.XLink_0_Input  = XLINK0_INPUT_SOFT_SYNC;
    xlink.XLink_0_Output = XLINK0_OUTPUT_DAC_SYNC;
    LHL_XLINK_Init(&xlink);
}

/* 触发同步脉冲：pCROSSLINK->SOFT_SYNC = 1U; */
```

### 5.4：绕过 `XLINK0_OUTPUT_LPTIM2_CL` 截断 Bug 的安全写法

```c
void XLINK_RouteToLptim2Cl_Safe(XLINK0_INPUT_SOURCE_t input)
{
    /* 开启 XLINK 时钟（注意 SDK 宏拼写 CORSSBAREN） */
    RCC_APB2PeriphClockCmd(RCC_APB2ENR_CORSSBAREN_Msk, ENABLE);

    /* 直接操作 CROSS_LINK0_SEL4[4:0]，规避 LHL_XLINK_Init 中 & 0x0F 截断 0x10 的 Bug */
    pCROSSLINK->CROSS_LINK0_SEL4 = (pCROSSLINK->CROSS_LINK0_SEL4 & ~0x1FU) | ((uint32_t)input & 0x1FU);
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **TIM/LPTIM/BTIM → XLINK → ADC** | `TIM1/2`、`LPTIM1/2`、`BTIM` + `ADC0/1` | 定时器输出经 XLINK0 路由到 `XLINK0_OUTPUT_ADC0_TRIG` / `ADC1_TRIG` | ADC 必须配置为 `ADC_TRIGGER_HARDWARE`；且触发周期必须大于 ADC 单次转换建立时间 |
| **XLINK → DAC** | `DAC` | 任意定时/引脚/`SOFT_SYNC` 路由到 `XLINK0_OUTPUT_DAC_SYNC` | DAC 须配置为硬件触发模式 |
| **XLINK → DMAMUX → DMA** | `DMAMUX` + `DMA` | 源路由到 `XLINK0_OUTPUT_ED0~3`，再配 `CROSS_LINK0_CTR0` 的 `EDGEx` 与 `DENx=1`，DMAMUX 选 `REQUEST_SOURCE_XLINK_OUT0~3` | **`IENx` 与 `DENx` 不得同时置 1**（硬件限制，见 `lh32m0g3x.h` 注释） |
| **XLINK → TIM / MIO** | `TIM1/2`、`MIO` | 输出至 `TIM1_ITR0`、`TIM2_ITR0`、`MIO_TRIGGER_IN0/1` | 实现定时门控、同步启动或自定义 MIO 硬件时序触发 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **严重 Bug — `LHL_XLINK_Init()` 无法配置 `XLINK0_OUTPUT_LPTIM2_CL`**：`lh32m0g3x_xlink.c:29` 写了 `tmp += (XLink_Init->XLink_0_Output & 0x0F);`，而 `XLINK0_OUTPUT_LPTIM2_CL = 0x0010U`，按位与 `0x0F` 后变成 `0x00`，实际覆盖了 `CROSS_LINK0_SEL0`（即 `ED0`）！配置 `LPTIM2_CL` 请务必使用 §5.4 绕行代码。
2. **SDK 拼写异常清单**：
   - 反相函数名：**`LHL_XLINK_InvertSingal`**（不是 `Signal`）。
   - APB2 时钟使能宏：**`RCC_APB2ENR_CORSSBAREN_Msk`**（不是 `CROSSBAREN`）。
3. **官方旧例程编译坑**：`Example/LH32M0G3x/ADC_Dual_Hardware_Trigger/main.c:84` 使用了已删除的枚举 `XLINK0_INPUT_LPTIM0_INT`，复制到 V4.0.0 工程会编译报错，必须改为 `XLINK0_INPUT_LPTIM1_INT`。
4. **切勿混用 `XLINK0_INPUT_*` 与 `XLINK1_INPUT_*`**：两套输入枚举的数值编码完全不同（例如 `XB_IN3` 在 XLINK0 是 `0x05`，在 XLINK1 是 `0x09`），调用 `LHL_XLINK_InvertSingal()` 时第一个参数必须传 `XLINK1_INPUT_*`。
5. **`LHL_XLINK_InvertSingal()` 会整字覆盖逻辑单元寄存器**：源码第 55、58 行直接对 `CROSS_LINK1_SEL0/1` 整字赋 `Input`、对 `LOGIC_UNION_SEL0/1` 整字赋 `0xFEu`（而非读-改-写），仅支持单输入反相；若需多输入组合逻辑（AND/OR/XOR）请直接操作寄存器。
6. **避免占用 SWD 引脚与跨端口重复复用 `XB_INx`**：`P2.3` (`AF6=XB_IN3`) 与 `P2.4` (`AF6=XB_OUT0`) 默认为 `SWCLK`/`SWDIO`，复用会失去调试能力；且同一 `XB_INx` 通道不要在 Port0/1/2 上同时配成 AF6。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `CROSS_LINK` | `P0.3 (XB_IN3)` 直连 `P0.4 (XB_OUT0)` | 最简引脚到引脚硬件直通配置 |
| `ADC_Dual_Hardware_Trigger` | LPTIM 触发 ADC0 + 按键反相触发 ADC1 | 硬件触发 ADC 与 `LHL_XLINK_InvertSingal` 范例（注意把其中的 `LPTIM0_INT` 修正为 `LPTIM1_INT`） |
