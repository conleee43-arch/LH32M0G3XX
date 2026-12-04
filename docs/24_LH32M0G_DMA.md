# DMA 驱动参考（增强型 4 通道 TCD DMA 控制器）

> **说明**：覆盖 `lh32m0g3x_dma.h/.c` 的有效 API、Direct / Chaining / Scatter-Gather 三种工作模式、单次 / 循环 / 间隔三种传输模式、乒乓双缓冲、32 字节对齐 TCD 链表、共享中断 `DMA1_CH2_CH3_IRQn` 及源码已知问题；与 [02_外设互联胶水层.md](file:///C:/LH32M0G/LHL_FW_LH32M0_V4.0.0/docs/02_外设互联胶水层.md) 术语一致，并补充更细的寄存器约束与示例代码。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_dma.h`、`lib/lh32m0g3x_dma.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及 `DMA_Memory_Copy`、`ADC_DMA_Double_Buffering`、`ADC_DMA_Scatter_Gather`、`ADC_DMA_Dual_Channel_Sequencer`、`ADC_DMA_UART`、`UART_DMA`、`UART_DMA_Idle_Interrupt`、`UART_ADC_TIME_DMA` 等例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **控制器架构** | 增强型 TCD（Transfer Control Descriptor）DMA 控制器，共 **4 个独立通道**：`DMA_CHANNEL_0` ~ `DMA_CHANNEL_3`；每个通道对应 1 组 32 字节硬件描述符（`DMA_DES_N_TypeDef`，基址 `DMA_DES_N_BASE = 0x40029000`） |
| **内/外循环模型** | **两级嵌套循环**：每次请求完成 1 次小循环（Minor Loop，搬运 `Data_Size` 个宽度为 `Data_Width` 的元素），重复 `Repetition` 次组成 1 次大循环（Major Loop）；SDK 驱动默认强制开启 `EMLM`（次循环地址偏移使能） |
| **3 种架构模式** | ① **`DMA_DIRECT_MODE`**：直接装载到硬件 TCD 寄存器；<br>② **`DMA_CHAINING_MODE`**：每完成小循环（ELINK）与大循环（MAJORELINK）时自动硬件拉起目标通道；<br>③ **`DMA_SCATTER_GATHER_MODE`**：通过内存中的 32 字节对齐 TCD 链表自动切换多段任务（支持同时链式触发另一通道） |
| **3 种传输模式** | ① **`DMA_SINGLE_TRANSMISSION`**：大循环结束自动清 `ERQ`（`DREQ=1`）停止，源/目的地址自动回绕；<br>② **`DMA_CYCLIC_TRANSMISSION`**：大循环结束保持 `ERQ`（`DREQ=0`）自动回绕循环；<br>③ **`DMA_INTERVAL_TRANSMISSION`**：大循环循环运行（`DREQ=0`），按 `Src_Interval_Factor` / `Dest_Interval_Factor` 倍数跨步读写非连续寄存器/结构体 |
| **数据宽度与对齐** | 支持 `DMA_DATA_WIDTH_1B`(1B) / `2B`(2B) / `4B`(4B) / `16B`(16B) / `32B`(32B)；地址必须按所选数据宽度自然对齐；SGA 模式的 `TCD_List` **必须 32 字节对齐（`__ALIGN(32)`）** |
| **能力边界** | ① **小循环字节数上限**：`MEMORY_TO_PERIPH` / `PERIPH_TO_MEMORY` / `PERIPH_TO_PERIPH` 受 10-bit `NBYTES` 掩码限制，单次小循环最大 **1023 字节**；`MEMORY_TO_MEMORY` 受 14-bit 掩码限制，最大 **16383 字节**；<br>② **大循环次数上限**：`Repetition` 必须 `>= 1`；无链式（`ELINK=0`）硬件最大 `32767`（15-bit），开启链式（`ELINK=1`）最大 **`511`**（9-bit）；<br>③ `DMA_FIFO_TO_MEMORY` / `DMA_MEMROY_TO_FIFO` 在驱动中未实现固定地址逻辑（走 `MEMORY_TO_MEMORY` 分支）；`Bandwidth` 字段在 `.c` 中未使用 |

---

## 2. 硬依赖与资源清单

| 资源项 | 通道 0 (`DMA_CHANNEL_0`) | 通道 1 (`DMA_CHANNEL_1`) | 通道 2 (`DMA_CHANNEL_2`) | 通道 3 (`DMA_CHANNEL_3`) |
| :--- | :--- | :--- | :--- | :--- |
| **时钟源与使能** | AHB (`HCLK`)：`RCC_AHBENR_DMA1EN_Msk`（`SystemInit()` 已默认开启，`LHL_DMA_Init()` 也会再次开启） | 同左 | 同左 | 同左 |
| **控制器 / 描述符基址** | 控制：`pDMA_CONTROL` (`0x40028000`)<br>硬件 TCD：`0x40029000` | 同左<br>硬件 TCD：`0x40029020` | 同左<br>硬件 TCD：`0x40029040` | 同左<br>硬件 TCD：`0x40029060` |
| **DMAMUX 路由依赖** | 硬件请求须配 `pDMAMUX->CHCFG0`（软件请求/纯被链式通道可省） | `pDMAMUX->CHCFG1` | `pDMAMUX->CHCFG2` | `pDMAMUX->CHCFG3` |
| **NVIC 中断号与函数名** | `DMA1_CH0_IRQn` (9)<br>`DMA1_CH0_IRQHandler` | `DMA1_CH1_IRQn` (10)<br>`DMA1_CH1_IRQHandler` | **`DMA1_CH2_CH3_IRQn` (11)**<br>**`DMA1_CH2_3_IRQHandler`**（共享！） | **`DMA1_CH2_CH3_IRQn` (11)**<br>**`DMA1_CH2_3_IRQHandler`**（共享！） |
| **中断挂起判别位** | `pDMA_CONTROL->DMA_INT & (1U << 0)` | `pDMA_CONTROL->DMA_INT & (1U << 1)` | **`pDMA_CONTROL->DMA_INT & (1U << 2)`** | **`pDMA_CONTROL->DMA_INT & (1U << 3)`** |
| **低功耗关联** | 内部 `EXTI_LINE_13` 为 DMA 全通道中断或；停止模式异步请求位在 `pDMA_CONTROL->DMA_EARS` | 同左 | 同左 | 同左 |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 关键枚举（核对自 `lh32m0g3x_dma.h`）

| 枚举类型 | 精确成员 | 说明 |
| :--- | :--- | :--- |
| **`DMA_CHANNEL_t`** | `DMA_CHANNEL_0` ~ `DMA_CHANNEL_3` (`0x0u`~`0x3u`) | 4 个物理 DMA 通道编号 |
| **`DMA_MODE_t`** | `DMA_DIRECT_MODE` (`0x1u`)、`DMA_CHAINING_MODE` (`0x2u`)、`DMA_SCATTER_GATHER_MODE` (`0x4u`) | 架构模式 |
| **`DMA_REQ_t`** | `DMA_HARDWARE_REQUEST` (`0x0u`)、`DMA_SOFTWARE_REQUEST` (`0x1u`) | 硬件外设请求 / 软件启动 |
| **`DMA_TRANS_MODE_t`** | `DMA_CYCLIC_TRANSMISSION` (`0x0u`)、`DMA_SINGLE_TRANSMISSION` (`0x1u`)、`DMA_INTERVAL_TRANSMISSION` (`0x10u`) | 循环 / 单次 / 间隔循环 |
| **`DMA_TRANS_TYPE_t`** | `DMA_MEMORY_TO_MEMORY`、`DMA_PERIPH_TO_MEMORY`、`DMA_MEMORY_TO_PERIPH`、`DMA_PERIPH_TO_PERIPH`、`DMA_FIFO_TO_MEMORY`*(保留)*、`DMA_MEMROY_TO_FIFO`*(保留，原始拼写)* | 传输方向与小/大循环地址回绕策略 |
| **`DMA_DATA_WIDTH_t`** | `DMA_DATA_WIDTH_1B` (`0`)、`_2B` (`1`)、`_4B` (`2`)、`_16B` (`4`)、`_32B` (`5`) | 源与目的统一数据宽度（注意无 `3`） |
| **`DMA_CHAINING_t`** | `TO_DMA_CHANNEL_0` ~ `TO_DMA_CHANNEL_3` (`0~3`)、`TO_DMA_CHANNEL_NONE` (`0x10u`) | 链式触发目标通道（SGA 无链式时必须填 `TO_DMA_CHANNEL_NONE`） |
| **`DMA_IT_t`** | `DMA_IT_MAJOR` (`0x2u`)、`DMA_IT_HALF` (`0x4u`) | 大循环完成中断 / 半循环完成中断（可直接按位或） |
| **`DMA_BANDWIDTH_LIMIT_t`** | `DMA_BANDWIDTH_FULL` (`0x0u`)、`_MEDIUM` (`0x2u`)、`_LOW` (`0x3u`) | 带宽限制枚举（**当前 `.c` 未实现写入**） |

### 3.2 初始化结构体与句柄

```c
typedef struct {
    uint32_t              Src_Address;          /* 源首地址 */
    uint32_t              Dest_Address;         /* 目的首地址 */
    uint16_t              Data_Size;            /* 小循环元素个数（必须 >= 1；字节数受 1023B/16383B 约束） */
    uint16_t              Repetition;           /* 大循环次数（必须 >= 1；ELINK=1 最大 511，ELINK=0 最大 32767） */
    int32_t               TCD_Address;          /* SGA 模式下指向下一个 32B 对齐的 DMA_DES_N_TypeDef 地址 */
    FunctionalState       INT_Major;            /* SGA 模式下使能/禁用主中断（Direct/Chaining 下不生效！） */
    FunctionalState       INT_Half;             /* SGA 模式下使能/禁用半中断（Direct/Chaining 下不生效！） */
    FunctionalState       Auto_Start;           /* SGA 模式下置位 CSR.START，装载后立即软件自启动 */
    DMA_BANDWIDTH_LIMIT_t Bandwidth;            /* 预留：lh32m0g3x_dma.c 当前未使用 */
    DMA_CHAINING_t        Chaining;             /* Chaining / SGA 下链式目标（无链式填 TO_DMA_CHANNEL_NONE） */
    DMA_TRANS_MODE_t      Trans_Mode;           /* 单次 / 循环 / 间隔 */
    DMA_DATA_WIDTH_t      Data_Width;           /* 1B / 2B / 4B / 16B / 32B */
    DMA_TRANS_TYPE_t      Direction;            /* 传输方向（决定 SMLOE/DMLOE 与 SLAST/DLASTSGA） */
    int16_t               Src_Interval_Factor;  /* 仅 DMA_INTERVAL_TRANSMISSION 有效：SOFF = width * factor */
    int16_t               Dest_Interval_Factor; /* 仅 DMA_INTERVAL_TRANSMISSION 有效：DOFF = width * factor */
} DMA_InitTypeDef;

typedef struct {
    DMA_CHANNEL_t         Channel;              /* DMA_CHANNEL_0 ~ DMA_CHANNEL_3 */
    DMA_MODE_t            Mode;                 /* Direct / Chaining / Scatter-Gather */
    DMA_REQ_t             Request;              /* 硬件请求 / 软件请求 */
    uint8_t               TCD_Count;            /* SGA 模式下的 TCD 数量 */
    DMA_DES_N_TypeDef*    TCD_List;             /* SGA 模式下的 32B 对齐描述符数组首地址 */
    DMA_InitTypeDef*      TCD_Init;             /* SGA 模式下的初始化参数数组首地址 */
    DMA_InitTypeDef       Init;                 /* Direct / Chaining 模式下的初始化参数 */
} DMA_HandleTypeDef;
```

### 3.3 有效函数清单

```c
/* 核心初始化与启停 */
LHL_StatusTypeDef LHL_DMA_Init(DMA_HandleTypeDef* handle);
void              LHL_DMA_Start(DMA_HandleTypeDef* handle);
void              LHL_DMA_Stop(DMA_HandleTypeDef* handle);

/* 链式动态配置（运行时修改硬件 TCD） */
void              LHL_DMA_SetChainingChannel(DMA_HandleTypeDef* handle, DMA_CHANNEL_t ChainingChannel, FunctionalState NewState);
void              LHL_DMA_SetELink(DMA_HandleTypeDef* handle, DMA_CHANNEL_t LinkedChannel, FunctionalState NewState);
void              LHL_DMA_SetMLink(DMA_HandleTypeDef* handle, DMA_CHANNEL_t LinkedChannel, FunctionalState NewState);

/* 中断与状态查询 */
void              LHL_DMA_ITConfig(DMA_HandleTypeDef* handle, uint32_t DMA_IT, FunctionalState NewState); /* 严禁传 DISABLE！ */
DMA_IT_t          LHL_DMA_GetPending(DMA_CHANNEL_t channel);
void              LHL_DMA_ClearPending(DMA_CHANNEL_t channel);

/* 底层 TCD 构建与运行进度回读 */
LHL_StatusTypeDef LHL_DMA_GenerateTCD(DMA_HandleTypeDef* handle, DMA_InitTypeDef* DMA_Init, DMA_DES_N_TypeDef* tcd);
LHL_StatusTypeDef LHL_DMA_CopyTCD(DMA_HandleTypeDef* handle, DMA_DES_N_TypeDef* tcd);
uint32_t          LHL_DMA_GetDestAddress(DMA_CHANNEL_t channel); /* 实时回读当前 DADDR */
uint16_t          LHL_DMA_GetCiter(DMA_CHANNEL_t channel);       /* 返回 CITER 低 9 位 (& 0x1FF) */
uint16_t          LHL_DMA_GetBiter(DMA_CHANNEL_t channel);       /* 返回 BITER 低 9 位 (& 0x1FF) */
```

> **禁用符号警告**：
> 1. **`LHL_DMA_SGAInit()`**：仅在 `lh32m0g3x_dma.h` 第 192 行声明，在 `lh32m0g3x_dma.c` 中已被整段注释，**禁止调用**（会导致链接报错）；SGA 模式直接调用 `LHL_DMA_Init()`。
> 2. **`LHL_DMA_ITConfig(handle, DMA_IT, DISABLE)`**：`lh32m0g3x_dma.c` 第 318 行写成了 `reg->DMA_DESN_CSR &= DMA_IT;`（漏了取反符 `~`），会误清 `CSR` 中 `ESG`/`DREQ`/`MAJORELINK` 等所有其他位！**严禁传入 `DISABLE`**；如需关闭中断，直接写 `((DMA_DES_N_TypeDef *)(DMA_DES_N_BASE + 32u * ch))->DMA_DESN_CSR &= ~DMA_IT;` 或 `NVIC_DisableIRQ(...)`。
> 3. **`DMA_FIFO_TO_MEMORY` / `DMA_MEMROY_TO_FIFO`**：在 `LHL_DMA_GenerateTCD()` 中直接落入 `DMA_MEMORY_TO_MEMORY` 分支（源和目的地址均递增），**不会固定 FIFO 地址**。

---

## 4. 标准初始化流水线

```text
1. SystemClock_Config()                           // HCLK 稳定（DMA1 挂 AHB）
2. 初始化外设并开启外设侧 DMA 请求使能            // 如 LHL_ADC_DMACmd(ADC_0, ENABLE)；纯内存拷贝跳过
3. LHL_DMAMUX_Init(&dmamux)                       // 硬件请求必做；软件请求或纯链式从通道可跳过
4. 集中完成所有要用到的 DMA 通道 LHL_DMA_Init()    // 切记：多通道须全部 Init 完成后再 Start，防止 ACTIVE 返回 LHL_BUSY！
   ├─ [Direct / Chaining]  配 hDMA.Init -> LHL_DMA_Init(&hDMA) -> LHL_DMA_ITConfig(&hDMA, DMA_IT_*, ENABLE)
   └─ [Scatter-Gather]     准备全局/static __ALIGN(32) TCD_List[] + TCD_Init[]（在 TCD_Init 中设 INT_Major/INT_Half）
                           -> LHL_DMA_Init(&hDMA)（无需再调 LHL_DMA_ITConfig）
5. NVIC_SetPriority() -> NVIC_EnableIRQ(DMA1_CHx_IRQn)
6. 统一 LHL_DMA_Start(&hDMAx)                     // 链式从通道（仅被上游链式拉起）无需 Start
7. 若为外设源，最后启动外设（如 LHL_ADC_Start）
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：Direct + 单次软件触发内存拷贝（`DMA_MEMORY_TO_MEMORY`）

```c
#define MEM_COPY_WORDS  16U

uint32_t          g_srcBuf[MEM_COPY_WORDS] = {1, 2, 3, 4, 5, 6, 7, 8};
uint32_t          g_dstBuf[MEM_COPY_WORDS] = {0};
volatile uint8_t  g_dmaCopyDone = 0;
DMA_HandleTypeDef hDmaMemCopy;

void DMA_MemCopy_Config(void)
{
    hDmaMemCopy.Channel          = DMA_CHANNEL_0;
    hDmaMemCopy.Request          = DMA_SOFTWARE_REQUEST;
    hDmaMemCopy.Mode             = DMA_DIRECT_MODE;
    hDmaMemCopy.Init.Direction   = DMA_MEMORY_TO_MEMORY;
    hDmaMemCopy.Init.Src_Address = (uint32_t)g_srcBuf;
    hDmaMemCopy.Init.Dest_Address= (uint32_t)g_dstBuf;
    hDmaMemCopy.Init.Data_Width  = DMA_DATA_WIDTH_4B;
    hDmaMemCopy.Init.Data_Size   = MEM_COPY_WORDS; /* 单次小循环搬完 16 Word = 64 Byte */
    hDmaMemCopy.Init.Repetition  = 1;
    hDmaMemCopy.Init.Trans_Mode  = DMA_SINGLE_TRANSMISSION;

    if (LHL_DMA_Init(&hDmaMemCopy) != LHL_OK) { while (1); }
    LHL_DMA_ITConfig(&hDmaMemCopy, DMA_IT_MAJOR, ENABLE);
    NVIC_SetPriority(DMA1_CH0_IRQn, 1);
    NVIC_EnableIRQ(DMA1_CH0_IRQn);
}

/* 每次触发拷贝：g_dmaCopyDone = 0; LHL_DMA_Start(&hDmaMemCopy); */
/* 放入 lh32m0xx_it.c：
void DMA1_CH0_IRQHandler(void)
{
    LHL_DMA_ClearPending(DMA_CHANNEL_0);
    g_dmaCopyDone = 1;
}
*/
```

### 5.2：乒乓双缓冲 + 共享中断 `DMA1_CH2_3_IRQHandler` 安全分辨

```c
#define ADC_HALF_LEN    10U

typedef struct {
    uint32_t BufferA[ADC_HALF_LEN];
    uint32_t BufferB[ADC_HALF_LEN];
} ADC_PingPong_t;

ADC_PingPong_t    g_adcPingPong;
volatile uint8_t  g_adcBufReady = 0; /* 1=BufferA就绪, 2=BufferB就绪 */
DMA_HandleTypeDef hDmaAdc2;

void DMA2_AdcPingPong_Config(void)
{
    DMAMUX_InitTypeDef dmamux;
    dmamux.DMA_Channel      = DMA_CHANNEL_2;
    dmamux.Request_Source   = REQUEST_SOURCE_ADC0;
    dmamux.Periodic_Trigger = DISABLE;
    dmamux.Cmd              = ENABLE;
    LHL_DMAMUX_Init(&dmamux);

    hDmaAdc2.Channel           = DMA_CHANNEL_2;
    hDmaAdc2.Mode              = DMA_DIRECT_MODE;
    hDmaAdc2.Request           = DMA_HARDWARE_REQUEST;
    hDmaAdc2.Init.Direction    = DMA_PERIPH_TO_MEMORY;
    hDmaAdc2.Init.Src_Address  = (uint32_t)(&pADC->ADC_DATA_0);
    hDmaAdc2.Init.Dest_Address = (uint32_t)&g_adcPingPong;
    hDmaAdc2.Init.Data_Width   = DMA_DATA_WIDTH_4B;
    hDmaAdc2.Init.Data_Size    = 1;
    hDmaAdc2.Init.Repetition   = ADC_HALF_LEN * 2U; /* <= 511 以兼容 LHL_DMA_GetPending 9-bit 掩码 */
    hDmaAdc2.Init.Trans_Mode   = DMA_CYCLIC_TRANSMISSION;

    if (LHL_DMA_Init(&hDmaAdc2) != LHL_OK) { while (1); }
    LHL_DMA_ITConfig(&hDmaAdc2, DMA_IT_HALF | DMA_IT_MAJOR, ENABLE);
    NVIC_SetPriority(DMA1_CH2_CH3_IRQn, 1);
    NVIC_EnableIRQ(DMA1_CH2_CH3_IRQn);
}

/* 放入 lh32m0xx_it.c：共享中断必须先判 pDMA_CONTROL->DMA_INT */
void DMA1_CH2_3_IRQHandler(void)
{
    if (pDMA_CONTROL->DMA_INT & (1U << DMA_CHANNEL_2))
    {
        DMA_IT_t it = LHL_DMA_GetPending(DMA_CHANNEL_2);
        LHL_DMA_ClearPending(DMA_CHANNEL_2);
        g_adcBufReady = (it == DMA_IT_HALF) ? 1U : 2U;
    }

    if (pDMA_CONTROL->DMA_INT & (1U << DMA_CHANNEL_3))
    {
        LHL_DMA_ClearPending(DMA_CHANNEL_3);
        /* 若启用了 DMA_CHANNEL_3，在此处单独处理 */
    }
}
```

### 5.3：Scatter-Gather（SGA）32 字节对齐环形链表（ADC0+ADC1 同步单通道搬运）

```c
typedef struct {
    uint32_t Adc0Code;
    uint32_t Adc1Code;
} DualAdcSample_t;

DualAdcSample_t   g_dualAdc;
volatile uint8_t  g_dualAdcReady = 0;
DMA_HandleTypeDef hDmaSga0;
DMA_InitTypeDef   g_sgaInit[2];
DMA_DES_N_TypeDef g_sgaTcd[2] __ALIGN(32); /* 必须全局/static 且 32 字节对齐 */

void DMA0_DualAdc_SGA_Config(void)
{
    DMAMUX_InitTypeDef dmamux;
    dmamux.DMA_Channel      = DMA_CHANNEL_0;
    dmamux.Request_Source   = REQUEST_SOURCE_ADC0;
    dmamux.Periodic_Trigger = DISABLE;
    dmamux.Cmd              = ENABLE;
    LHL_DMAMUX_Init(&dmamux);

    hDmaSga0.Channel   = DMA_CHANNEL_0;
    hDmaSga0.Mode      = DMA_SCATTER_GATHER_MODE;
    hDmaSga0.Request   = DMA_HARDWARE_REQUEST;
    hDmaSga0.TCD_Count = 2;
    hDmaSga0.TCD_List  = g_sgaTcd;
    hDmaSga0.TCD_Init  = g_sgaInit;

    /* TCD0：等待 ADC0 硬件请求，读 ADC_DATA_0，完成后加载 TCD1 */
    g_sgaInit[0].Direction    = DMA_PERIPH_TO_MEMORY;
    g_sgaInit[0].Src_Address  = (uint32_t)(&pADC->ADC_DATA_0);
    g_sgaInit[0].Dest_Address = (uint32_t)(&g_dualAdc.Adc0Code);
    g_sgaInit[0].Data_Width   = DMA_DATA_WIDTH_4B;
    g_sgaInit[0].Data_Size    = 1;
    g_sgaInit[0].Repetition   = 1;
    g_sgaInit[0].Trans_Mode   = DMA_CYCLIC_TRANSMISSION;
    g_sgaInit[0].TCD_Address  = (int32_t)&g_sgaTcd[1];
    g_sgaInit[0].Auto_Start   = DISABLE;              /* 等待 ADC0 硬件请求 */
    g_sgaInit[0].INT_Major    = DISABLE;
    g_sgaInit[0].INT_Half     = DISABLE;
    g_sgaInit[0].Chaining     = TO_DMA_CHANNEL_NONE;

    /* TCD1：加载后立即自启动，紧接读 ADC_DATA_1，完成后中断并回环 TCD0 */
    g_sgaInit[1]              = g_sgaInit[0];
    g_sgaInit[1].Src_Address  = (uint32_t)(&pADC->ADC_DATA_1);
    g_sgaInit[1].Dest_Address = (uint32_t)(&g_dualAdc.Adc1Code);
    g_sgaInit[1].TCD_Address  = (int32_t)&g_sgaTcd[0];
    g_sgaInit[1].Auto_Start   = ENABLE;               /* 紧接 TCD0 连续执行 */
    g_sgaInit[1].INT_Major    = ENABLE;               /* 仅在整组完成时通知 CPU */

    if (LHL_DMA_Init(&hDmaSga0) != LHL_OK) { while (1); }
    NVIC_EnableIRQ(DMA1_CH0_IRQn);
    LHL_DMA_Start(&hDmaSga0);
}
```

### 5.4：间隔传输模式（`DMA_INTERVAL_TRANSMISSION` 跨步读写非连续寄存器）

```c
/* 典型场景：每触发一次搬 2 块 16B 数据，源每次跨 3*16B=48B（跳过中间无关寄存器），目的连续存 1*16B */
void DMA_Interval_FillExample(DMA_HandleTypeDef *hDma, uint32_t srcBase, uint32_t dstBase, uint16_t rep)
{
    hDma->Channel                   = DMA_CHANNEL_1;
    hDma->Mode                      = DMA_DIRECT_MODE;
    hDma->Request                   = DMA_HARDWARE_REQUEST;
    hDma->Init.Direction            = DMA_PERIPH_TO_MEMORY;
    hDma->Init.Src_Address          = srcBase;
    hDma->Init.Dest_Address         = dstBase;
    hDma->Init.Data_Width           = DMA_DATA_WIDTH_16B;
    hDma->Init.Data_Size            = 2;    /* 小循环 2 * 16B = 32B */
    hDma->Init.Repetition           = rep;  /* 大循环次数 */
    hDma->Init.Trans_Mode           = DMA_INTERVAL_TRANSMISSION; /* 间隔且循环(DREQ=0) */
    hDma->Init.Src_Interval_Factor  = 3;    /* SOFF = 16 * 3 = 48 字节 */
    hDma->Init.Dest_Interval_Factor = 1;    /* DOFF = 16 * 1 = 16 字节 */

    if (LHL_DMA_Init(hDma) != LHL_OK) { while (1); }
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **外设 → DMAMUX → DMA** | `DMAMUX` | 所有硬件触发 DMA（`DMA_HARDWARE_REQUEST`）均需经 `DMAMUX` 绑定通道与源（纯软件/纯被链式通道除外） | 详见 [25_LH32M0G_DMAMUX.md](file:///C:/LH32M0G/LHL_FW_LH32M0_V4.0.0/docs/25_LH32M0G_DMAMUX.md) |
| **UART + DMA + BTIM1** | `UART0/1` + `BTIMER_1` | CH0 链式触发 CH1（SGA 写 `pBTIM->TCTRL_1`）实现硬件空闲帧不定长接收 | 占 2 个通道；主循环用 `LHL_DMA_GetDestAddress(DMA_CHANNEL_0)` 算帧长 |
| **ADC → DMA → DAC / UART** | `ADC0/1` + `DAC` / `UART` | SGA 单通道依次完成 `ADC -> RAM 裁剪 -> DAC`（零 CPU 介入），或 `ADC(CH0) -> ISR Start -> UART_TX(CH1)` | ADC 必须先调 `LHL_ADC_DMACmd(ADC_x, ENABLE)`；DAC 数据高 16 位需保留 `0x6E94` 写入密码 |
| **XLINK → DMAMUX → DMA** | `XLINK` | `XLINK0_OUTPUT_ED0~3` 使能 `DENx` 后映射为 `REQUEST_SOURCE_XLINK_OUT0~3` 触发任意 DMA 通道 | `CROSS_LINK0_CTR0` 中 `IENx` 与 `DENx` 严禁同时置 1 |
| **DMA + PWR Sleep** | `PWR` | 在 `PWR_MODE_SLEEP` 下 CPU 停机，DMA 仍由 HCLK 自主搬运并在 `MAJOR/HALF` 中断时唤醒 CPU | 深度睡眠下 AHB 停钟；异步请求需评估时钟域 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **`LHL_DMA_ITConfig(..., DISABLE)` 致命 Bug**：`lh32m0g3x_dma.c:318` 漏了 `~`（写成了 `reg->DMA_DESN_CSR &= DMA_IT;`），会把 `CSR` 的其他控制位全部清零。**绝对不要用它关中断**！
2. **多通道初始化顺序坑（全局 `DMA_CR_ACTIVE_Msk` 检查）**：`LHL_DMA_Init()` 第 27 行检查的是整个 DMA 控制器的全局活动位 `pDMA_CONTROL->DMA_CR & DMA_CR_ACTIVE_Msk`。若通道 0 已启动正在搬运，再去初始化通道 1 可能直接返回 `LHL_BUSY`。**铁律：先完成所有通道的 `LHL_DMA_Init()`，再统一调用 `LHL_DMA_Start()`**。
3. **`LHL_DMA_GetPending(ch)` 不查中断标志且受 9-bit 掩码限制**：
   - 它不会读取 `pDMA_CONTROL->DMA_INT`，而是直接读硬件 `CITER <= BITER / 2` 来返回 `DMA_IT_HALF` 或 `DMA_IT_MAJOR`（未开 `INTHALF` 时恒返 `DMA_IT_MAJOR`）。因此共享中断 `DMA1_CH2_3_IRQHandler` **必须先检查 `pDMA_CONTROL->DMA_INT & (1U << ch)`**！
   - 当 `ELINK = 0`（Direct 模式）时，硬件 `CITER`/`BITER` 为 15 位（最大 `32767`），但 `LHL_DMA_GetPending()`、`LHL_DMA_GetCiter()`、`LHL_DMA_GetBiter()` 均按 `0x1FF`（低 9 位，最大 `511`）截断读取！**若开启双缓冲 `DMA_IT_HALF` 或调用 `GetCiter/GetBiter`，请保持 `Repetition <= 511`**，否则半中断判别逻辑会出错！
4. **`Direct` / `Chaining` 模式忽略 `Init.INT_Half` / `Init.INT_Major`**：看 `LHL_DMA_GenerateTCD()` 第 225~270 行，只有 `DMA_SCATTER_GATHER_MODE` 分支会把 `INT_Half`/`INT_Major`/`Auto_Start` 写入 `CSR`；Direct 和 Chaining 模式**必须**额外调用 `LHL_DMA_ITConfig(&hDMA, DMA_IT_*, ENABLE)`。
5. **SGA 描述符生命周期与 32 字节对齐**：`TCD_List` 数组必须加 `__ALIGN(32)` 且定义为全局或 `static` 变量（不能放在返回后会销毁的局部栈中），且末节点若为循环链表应指向 `&TCD_List[0]`。
6. **`DMA_PERIPH_TO_PERIPH` 间隔系数一致性限制**：`lh32m0g3x_dma.c:210` 在 `PERIPH_TO_PERIPH` 模式下把 `-srcBytes` 写入 `MLOFF` 并同时使能 `SMLOE | DMLOE`，硬件会用同一个 `MLOFF` 回退源地址和目的地址，因此该方向下要求源、目的间隔方向与跨度一致。
7. **`Data_Size` 与 `Repetition` 均不能为 0**：任意为 0 时 `LHL_DMA_Init()` 返回 `LHL_ERROR`。
8. **共享中断命名不一致**：NVIC 枚举为 **`DMA1_CH2_CH3_IRQn`**（11），而启动文件中断函数名为 **`DMA1_CH2_3_IRQHandler`**（少一个 `CH`），写错会导致进入默认死循环 `Default_Handler`！

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `DMA_Memory_Copy` | Direct + 软件触发 + 单次内存拷贝 | 最简 DMA 初始化与 `DMA_IT_MAJOR` 中断流程 |
| `ADC_DMA_Double_Buffering` | Direct + 循环 + `DMA_IT_HALF \| DMA_IT_MAJOR` | 乒乓双缓冲标准结构（`BufferA/BufferB`） |
| `ADC_DMA_Scatter_Gather` | SGA 3 节点链表（ADC → RAM 移位 → DAC） | 无 CPU 干预硬件联动与 `Auto_Start` 衔接 |
| `ADC_DMA_Dual_Channel_Sequencer` | SGA + Chaining + `DMA_INTERVAL_TRANSMISSION` | 间隔跨步系数（`Src/Dest_Interval_Factor`）与双通道联动 |
| `ADC_DMA_UART` | SGA（CH0 采双 ADC）+ Direct（CH1 发 UART）+ Sleep | 采集直通串口与低功耗协作 |
| `UART_DMA` | CH0 循环 RX + CH1 单次 TX | 双通道串口定长环回 |
| `UART_DMA_Idle_Interrupt` | CH0 Chaining → CH1 SGA 写 BTIM1 | 硬件级串口不定长空闲帧接收 |
| `UART_ADC_TIME_DMA` | CH0/CH1 串口不定长 + CH2 ADC0 乒乓双缓冲 | 多外设 3 通道并发规划与 `DMA1_CH2_3_IRQHandler` |
