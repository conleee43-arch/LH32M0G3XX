# DMAMUX 驱动参考（DMA 请求多路复用路由器）

> **说明**：覆盖 `lh32m0g3x_dmamux.h/.c` 的全部 27 个有效请求源枚举、`Periodic_Trigger` 周期触发机制、4 通道路由规则、多外设并发分配要点及源码注意事项，与 [01_芯片资源与冲突检查表.md](file:///C:/LH32M0G/LHL_FW_LH32M0_V4.0.0/docs/01_芯片资源与冲突检查表.md) 和 [24_LH32M0G_DMA.md](file:///C:/LH32M0G/LHL_FW_LH32M0_V4.0.0/docs/24_LH32M0G_DMA.md) 保持一致。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_dmamux.h`、`lib/lh32m0g3x_dmamux.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及所有含 `LHL_DMAMUX_Init` 的 DMA/UART/ADC 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 1 个 4 通道路由矩阵：**`pDMAMUX`**（基址 `DMAMUX_BASE = 0x4002A000`），含 4 个 8-bit 通道配置寄存器：`CHCFG0` ~ `CHCFG3` |
| **路由映射能力** | 将芯片内 **27 个已定义请求源**（覆盖定时器、SPI、I2C、UART、FLASH、ADC、XLINK 与常开触发源）**任意交叉路由**至 4 个 DMA 通道（`DMA_CHANNEL_0` ~ `DMA_CHANNEL_3`） |
| **寄存器位结构** | 每个 `CHCFGx`（8-bit）：<br>• `Bit[5:0]`：`SOURCE`（`DMAMUX_CHCFG_SOURCE_Msk = 0x3FU`），请求源编号 0~63；<br>• `Bit[6]`：`TRIG`（`DMAMUX_CHCFG_TRIG_Pos = 6U`），周期性触发门控使能（`Periodic_Trigger`）；<br>• `Bit[7]`：`ENBL`（`DMAMUX_CHCFG_ENBL_Pos = 7U`），通道路由总使能（`Cmd`） |
| **常开请求源** | 提供 `REQUEST_SOURCE_ALWAYS_ON_31` (31) 与 `REQUEST_SOURCE_ALWAYS_ON_32` (32)，可在无需外设握手时持续发出硬件请求（配合 `Periodic_Trigger` 或内存高带宽搬运） |
| **能力边界** | ① **一对一独占**：同一时刻 1 个 DMA 通道只能绑定 1 个请求源；且 1 个外设请求源不应同时开启路由到 2 个 DMA 通道（会竞争同一硬件握手信号）；<br>② **无中断能力**：DMAMUX 本身不产生中断，也不做参数合法性检查；<br>③ **仅作用于硬件请求通道**：当 DMA 通道设为 `DMA_SOFTWARE_REQUEST` 或仅作为被另一通道链式触发（Chaining）的从通道时，无需启用 DMAMUX |

---

## 2. 硬依赖与资源清单

| 资源项 | 规格与说明 |
| :--- | :--- |
| **时钟源与使能** | AHB (`HCLK`)：随 DMA1 时钟使能 **`RCC_AHBENR_DMA1EN_Msk`**（`LHL_DMAMUX_Init()` 内部自动调用 `RCC_AHBPeriphClockCmd(RCC_AHBENR_DMA1EN_Msk, ENABLE)`，`SystemInit()` 亦已默认开启） |
| **寄存器映射** | `pDMAMUX->CHCFG0` (`0x4002A000`) → `DMA_CHANNEL_0`<br>`pDMAMUX->CHCFG1` (`0x4002A001`) → `DMA_CHANNEL_1`<br>`pDMAMUX->CHCFG2` (`0x4002A002`) → `DMA_CHANNEL_2`<br>`pDMAMUX->CHCFG3` (`0x4002A003`) → `DMA_CHANNEL_3` |
| **依赖上游外设** | 外设侧须同步开启各自的 DMA 请求输出使能位（例如 `LHL_ADC_DMACmd(ADC_x, ENABLE)`；XLINK 边沿触发需置 `CROSS_LINK0_CTR0.DENx`）；仅开 DMAMUX 不开外设侧 DMA 使能不会触发搬运 |
| **依赖下游外设** | 必须配合 `LHL_DMA_Init()`（`Request = DMA_HARDWARE_REQUEST`）与 `LHL_DMA_Start()` 使用 |
| **NVIC 中断** | 无独立中断 |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 全部请求源枚举表（`DMAMUX_REQ_SRC_t`，核对自 `lh32m0g3x_dmamux.h`）

> **注意**：编号 3~6、11~12 为硬件保留空洞，头文件中未定义，请勿传入魔数。

| `DMAMUX_REQ_SRC_t` 精确枚举 | 数值 | 归属外设/事件 | 典型搭配方向与数据寄存器 |
| :--- | :---: | :--- | :--- |
| `REQUEST_SOURCE_NONE` | `0u` | 无硬件请求（禁用/占位） | 解除路由或软件/链式通道 |
| `REQUEST_SOURCE_TIM1_CH1` | `1u` | TIM1 通道 1 捕获/比较 | 定时触发外设/内存（`&pTIM1->CCR1`） |
| `REQUEST_SOURCE_TIM1_CH2` | `2u` | TIM1 通道 2 捕获/比较 | 定时触发外设/内存（`&pTIM1->CCR2`） |
| `REQUEST_SOURCE_LPTIM2` | `7u` | LPTIM2 触发 | 低功耗周期触发 DMA 搬运 |
| `REQUEST_SOURCE_LPTIM1` | `8u` | LPTIM1 触发 | 低功耗周期触发 DMA 搬运 |
| `REQUEST_SOURCE_TIM2_CH1` | `9u` | TIM2 通道 1 捕获/比较 | PWM/捕获 DMA 搬运（`&pTIM2->CCR1`） |
| `REQUEST_SOURCE_TIM2_CH2` | `10u` | TIM2 通道 2 捕获/比较 | PWM/捕获 DMA 搬运（`&pTIM2->CCR2`） |
| `REQUEST_SOURCE_TIM2_UP` | `13u` | TIM2 更新（溢出）事件 | 定时波形发生（如周期写 DAC） |
| `REQUEST_SOURCE_SPI0_TX` | `14u` | SPI0 发送空请求 | `MEMORY_TO_PERIPH` → `&pSPI0->DR` |
| `REQUEST_SOURCE_SPI0_RX` | `15u` | SPI0 接收非空请求 | `PERIPH_TO_MEMORY` ← `&pSPI0->DR` |
| `REQUEST_SOURCE_SPI1_TX` | `16u` | SPI1 发送空请求 | `MEMORY_TO_PERIPH` → `&pSPI1->DR` |
| `REQUEST_SOURCE_SPI1_RX` | `17u` | SPI1 接收非空请求 | `PERIPH_TO_MEMORY` ← `&pSPI1->DR` |
| `REQUEST_SOURCE_I2C0_TX` | `18u` | I2C 发送请求 | `MEMORY_TO_PERIPH` → I2C 数据寄存器 |
| `REQUEST_SOURCE_I2C0_RX` | `19u` | I2C 接收请求 | `PERIPH_TO_MEMORY` ← I2C 数据寄存器 |
| `REQUEST_SOURCE_UART0_TX` | `20u` | UART0 发送请求 | `MEMORY_TO_PERIPH` → `&pUART0->RBR_THR_DLL` |
| `REQUEST_SOURCE_UART0_RX` | `21u` | UART0 接收请求 | `PERIPH_TO_MEMORY` ← `&pUART0->RBR_THR_DLL` |
| `REQUEST_SOURCE_UART1_TX` | `22u` | UART1 发送请求 | `MEMORY_TO_PERIPH` → `&pUART1->RBR_THR_DLL` |
| `REQUEST_SOURCE_UART1_RX` | `23u` | UART1 接收请求 | `PERIPH_TO_MEMORY` ← `&pUART1->RBR_THR_DLL` |
| `REQUEST_SOURCE_FLASH` | `24u` | FLASH 控制器请求 | FLASH 相关搬运 |
| `REQUEST_SOURCE_ADC0` | `25u` | ADC0 转换完成（RDY） | `PERIPH_TO_MEMORY` ← `&pADC->ADC_DATA_0`（须开 `LHL_ADC_DMACmd(ADC_0, ENABLE)`） |
| `REQUEST_SOURCE_ADC1` | `26u` | ADC1 转换完成（RDY） | `PERIPH_TO_MEMORY` ← `&pADC->ADC_DATA_1`（须开 `LHL_ADC_DMACmd(ADC_1, ENABLE)`） |
| `REQUEST_SOURCE_XLINK_OUT0` | `27u` | Cross Link `ED0` 边沿 DMA 请求 | 任意硬件事件经 XLINK 触发 DMA（须置 `CROSS_LINK0_CTR0.DEN0=1`） |
| `REQUEST_SOURCE_XLINK_OUT1` | `28u` | Cross Link `ED1` 边沿 DMA 请求 | 同上（须置 `DEN1=1`） |
| `REQUEST_SOURCE_XLINK_OUT2` | `29u` | Cross Link `ED2` 边沿 DMA 请求 | 同上（须置 `DEN2=1`） |
| `REQUEST_SOURCE_XLINK_OUT3` | `30u` | Cross Link `ED3` 边沿 DMA 请求 | 同上（须置 `DEN3=1`） |
| `REQUEST_SOURCE_ALWAYS_ON_31` | `31u` | 常开触发源 31 | 配合 `Periodic_Trigger = ENABLE` 周期节拍搬运，或连续突发搬运 |
| `REQUEST_SOURCE_ALWAYS_ON_32` | `32u` | 常开触发源 32 | 同上（支持两路独立常开通道） |

### 3.2 结构体、宏与有效函数清单

```c
/* 寄存器位定义（lh32m0g3x_dmamux.h） */
#define DMAMUX_CHCFG_SOURCE_Msk     (0x3FU)
#define DMAMUX_CHCFG_SOURCE_Pos     (0U)
#define DMAMUX_CHCFG_TRIG_Pos       (6U)
#define DMAMUX_CHCFG_ENBL_Pos       (7U)

typedef struct {
    DMAMUX_REQ_SRC_t Request_Source;   /* DMAMUX 请求源（见 §3.1） */
    DMA_CHANNEL_t    DMA_Channel;      /* 目标通道：DMA_CHANNEL_0 ~ DMA_CHANNEL_3 */
    FunctionalState  Periodic_Trigger; /* DISABLE=正常透传；ENABLE=使能周期性触发门控(TRIG位) */
    FunctionalState  Cmd;              /* ENABLE=开启此通道路由；DISABLE=关闭路由 */
} DMAMUX_InitTypeDef;

/* 唯一库函数（自动使能 DMA1 时钟并整字节写入 CHCFGx，恒返回 LHL_OK） */
LHL_StatusTypeDef LHL_DMAMUX_Init(DMAMUX_InitTypeDef* DMAMUX_Init);
```

> **禁用符号警告**：`lh32m0g3x_dmamux.h/.c` 仅有 `LHL_DMAMUX_Init()` 这 1 个 API，**不存在** `LHL_DMAMUX_DeInit()` / `LHL_DMAMUX_Cmd()` 等函数；关闭或重映射通道统一通过重新调用 `LHL_DMAMUX_Init()`（设置 `Cmd = DISABLE`）完成。

---

## 4. 标准初始化流水线

```text
1. 规划 4 个 DMA 通道的全局分配表，确认无通道冲突、无同一请求源重复绑定
   ├─ 高实时/独立中断通道优先选 DMA_CHANNEL_0、DMA_CHANNEL_1
   └─ 次高实时或双缓冲通道可分配 DMA_CHANNEL_2、DMA_CHANNEL_3（共享 DMA1_CH2_CH3_IRQn）
2. 初始化外设并开启外设侧 DMA 使能位（如 LHL_ADC_DMACmd / XLINK DENx）
3. 对每个需要硬件触发的通道调用 LHL_DMAMUX_Init(&dmamux)
   ├─ 常规外设触发：Periodic_Trigger = DISABLE, Cmd = ENABLE
   └─ 动态重映射旧通道时：先 LHL_DMA_Stop() -> LHL_DMAMUX_Init(Cmd=DISABLE) -> 再配新 Source + Cmd=ENABLE
4. 调用 LHL_DMA_Init(&hDMAx) 并检查 LHL_OK
5. 调用 LHL_DMA_Start(&hDMAx) 并启动外设
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：通用单通道路由封装（简洁可复用）

```c
void DMAMUX_RouteChannel(DMA_CHANNEL_t ch, DMAMUX_REQ_SRC_t src, FunctionalState periodicTrig)
{
    DMAMUX_InitTypeDef dmamux;
    dmamux.DMA_Channel      = ch;
    dmamux.Request_Source   = src;
    dmamux.Periodic_Trigger = periodicTrig;
    dmamux.Cmd              = ENABLE;
    LHL_DMAMUX_Init(&dmamux);
}

void DMAMUX_DisableChannel(DMA_CHANNEL_t ch)
{
    DMAMUX_InitTypeDef dmamux;
    dmamux.DMA_Channel      = ch;
    dmamux.Request_Source   = REQUEST_SOURCE_NONE;
    dmamux.Periodic_Trigger = DISABLE;
    dmamux.Cmd              = DISABLE;
    LHL_DMAMUX_Init(&dmamux);
}
```

### 5.2：多外设并发通道路由规划（UART0 不定长 RX + ADC0 双缓冲 + UART0 TX）

```c
/* 典型工业采集节点 4 通道满编路由方案：
 * CH0 -> UART0_RX (硬件请求，链式拉起 CH1)
 * CH1 -> 禁用 DMAMUX（纯由 CH0 链式触发，SGA 喂狗 BTIM1）
 * CH2 -> ADC0     (硬件请求，乒乓双缓冲采样)
 * CH3 -> UART0_TX (硬件请求，非阻塞上报帧，与 CH2 共享 DMA1_CH2_CH3_IRQn)
 */
void DMAMUX_MultiPeriph_Config(void)
{
    DMAMUX_RouteChannel(DMA_CHANNEL_0, REQUEST_SOURCE_UART0_RX, DISABLE);
    DMAMUX_DisableChannel(DMA_CHANNEL_1); /* 防止误触发：纯链式从通道必须关闭 DMAMUX */
    DMAMUX_RouteChannel(DMA_CHANNEL_2, REQUEST_SOURCE_ADC0,     DISABLE);
    DMAMUX_RouteChannel(DMA_CHANNEL_3, REQUEST_SOURCE_UART0_TX, DISABLE);
}
```

### 5.3：运行时安全切换 DMAMUX 请求源（如分时复用同一 DMA 通道）

```c
void DMAMUX_SafeSwitchSource(DMA_HandleTypeDef *hDma, DMAMUX_REQ_SRC_t newSrc)
{
    /* 1. 先停 DMA 通道硬件请求 */
    LHL_DMA_Stop(hDma);

    /* 2. 先禁用该通道 DMAMUX（防止切换瞬间产生毛刺请求） */
    DMAMUX_DisableChannel(hDma->Channel);

    /* 3. 配置新的请求源并重新使能 */
    DMAMUX_RouteChannel(hDma->Channel, newSrc, DISABLE);
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **DMAMUX → DMA** | `DMA` (CH0~3) | `CHCFGx` 直接驱动 DMA 通道 `x` 的硬件请求输入线 | 硬件通道需在 DMA 中配 `Request = DMA_HARDWARE_REQUEST` |
| **DMAMUX + `Periodic_Trigger`** | `BTIM` (PIT) | 当 `CHCFGx.TRIG = 1`（`Periodic_Trigger = ENABLE`）时，DMAMUX 对请求源施加周期性门控节拍（与 BTIM 周期触发联动；典型配合 `REQUEST_SOURCE_ALWAYS_ON_31/32` 实现定时搬运） | 仓库当前例程均设 `Periodic_Trigger = DISABLE`；启用前务必核对 BTIM 对应通道已启动，否则请求被门控永不触发 |
| **XLINK → DMAMUX** | `XLINK` | `XLINK0_OUTPUT_ED0~3` 经 `CROSS_LINK0_CTR0.DEN0~3` 接入 `REQUEST_SOURCE_XLINK_OUT0~3` (27~30) | 可把任意外部引脚（`XB_INx`）或定时器事件转成 DMA 触发源 |
| **ADC0/1 → DMAMUX** | `ADC0` / `ADC1` | `REQUEST_SOURCE_ADC0` (25) / `REQUEST_SOURCE_ADC1` (26) | 双 ADC 同步模式下只需给 `ADC_0` 绑 1 个 DMAMUX 通道，配合 SGA 顺带读走 `ADC_DATA_1`（见 `ADC_DMA_UART`） |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **只配 DMAMUX 忘了开外设侧 DMA 使能**：例如 `ADC` 必须显式调用 `LHL_ADC_DMACmd(ADC_0, ENABLE)`，`XLINK` 必须置 `DENx = 1`，否则 DMA 永远等不到请求。
2. **链式从通道切勿误配无关的 DMAMUX 请求源**：如 UART 空闲帧接收中 `DMA_CHANNEL_1` 仅由 `DMA_CHANNEL_0` 链式拉起，若 CH1 残留了旧的 DMAMUX 使能配置，会产生意外并发触发；建议明确将其 `Cmd = DISABLE`。
3. **动态重映射前必须先禁用通道**：`LHL_DMAMUX_Init()` 直接执行 `*(__RW uint8_t *)(DMAMUX_BASE + DMAMUX_Init->DMA_Channel) = reg;` 整字节覆盖写入，**没有**先停后改的保护流程；运行中热切换请求源必须先 `LHL_DMA_Stop()` → `Cmd = DISABLE` → 写入新源。
4. **`Periodic_Trigger = ENABLE` 未配定时器导致“假死”**：该位是硬件门控开关，一旦置 `ENABLE` 而无周期脉冲输入，DMA 请求会被完全挡住；常规外设（UART/ADC/SPI）务必保持 `Periodic_Trigger = DISABLE`。
5. **未做结构体成员初始化导致随机值**：`LHL_DMAMUX_Init()` 将 `Cmd`、`Periodic_Trigger`、`Request_Source` 直接移位按位或，未初始化的栈变量（非 0/1）会污染相邻位域，务必显式赋值全部 4 个字段。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 使用的请求源与通道 | 核心参考价值 |
| :--- | :--- | :--- |
| `UART_DMA` | `UART0_RX`→CH0，`UART0_TX`→CH1 | 双通道基础 DMAMUX 路由 |
| `UART_ADC_TIME_DMA` | `UART0_RX`→CH0，CH1 链式无 MUX，`ADC0`→CH2 | 并发多外设路由与通道分配示例 |
| `ADC_DMA_Double_Buffering` | `ADC0`→CH0 | 单外设硬件请求 + 乒乓双缓冲 |
| `ADC_DMA_Scatter_Gather` | `ADC0`→CH0 (SGA 3 TCD) | 单请求源驱动多段 SGA 流水线 |
| `ADC_DMA_UART` | `ADC0`→CH0，`UART0_TX`→CH1 | 模拟采集到串口发送跨外设路由 |
