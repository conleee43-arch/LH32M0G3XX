# UART 驱动参考（UART0 / UART1 / 低功耗串口唤醒）

> **说明**：覆盖 `lh32m0g3x_uart.h/.c` 的有效 API、6 种典型工作模式、与 DMA/BTIM/PWR/EXTI 的配合方式及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_uart.h`、`lib/lh32m0g3x_uart.c` 及 8 个 UART 相关例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 2 个独立异步串口：**`pUART0`**（APB2 / `PCLK2`）、**`pUART1`**（APB1 / `PCLK1`） |
| **波特率引擎** | 支持整数 + 4-bit 小数分频（`DLL/DLH + DLF`）；**硬约束：最高波特率必须 `< PCLKx / 16`**（如 PCLK=4MHz 时，理论上限 < 250kbps，115200 正常） |
| **帧格式** | 数据位 5/6/7/8 bit；停止位 1 / 1.5 / 2 bit；校验位 无 / 奇 / 偶 |
| **收发方式** | 阻塞轮询、`printf` 重定向、RXNE/TXE/LineError 中断、DMA 定长收发、**DMA+BTIM1 硬件空闲帧不定长接收** |
| **低功耗能力** | 支持 DeepSleep 下通过 RX 引脚复用 `EXTI` 下降沿唤醒（DeepSleep1 ≤ 19200bps；DeepSleep2 ≤ 4800bps） |
| **能力边界** | ① **无原生硬件 IDLE 空闲中断**（不定长帧必须组合 `DMAMUX + DMA + BTIMER_1` 实现）；② `LHL_UART_Init()` 当前未实现硬件流控（`USART_HardwareFlowControl` 字段在库函数内未使用） |

---

## 2. 硬依赖与资源清单

| 资源项 | UART0 (`pUART0`) | UART1 (`pUART1`) |
| :--- | :--- | :--- |
| **时钟源与使能** | `PCLK2`（`LHL_UART_Init` 自动开启 `RCC_APB2ENR_UART0EN_Msk`） | `PCLK1`（`LHL_UART_Init` 自动开启 `RCC_APB1ENR_UART1EN_Msk`） |
| **常用引脚复用（RX / TX）** | 方案 A（开发板默认）：`P0.1(GPIO0_1_AF_SIN0)` / `P0.2(GPIO0_2_AF_SOUT0)`<br>方案 B：`P0.6(GPIO0_6_AF_SIN0)` / `P0.7(GPIO0_7_AF_SOUT0)`<br>方案 C（低功耗例程）：`P1.4(GPIO1_4_AF_SIN0)` / `P1.5(GPIO1_5_AF_SOUT0)`<br>方案 D：`P1.5(GPIO1_5_AF_SIN0)` / `P1.6(GPIO1_6_AF_SOUT0)` | 方案 A：`P0.6(GPIO0_6_AF_SIN1)` / `P0.7(GPIO0_7_AF_SOUT1)`<br>方案 B：`P1.0(GPIO1_0_AF_SIN1)` / `P1.1(GPIO1_1_AF_SOUT1)` |
| **GPIO 模式约定** | RX：`GPIO_MODE_INPUT` + `SchmittTrigger = ENABLE`（低功耗建议 `GPIO_PULLUP`）；TX：`GPIO_MODE_OUTPUT_PP` + `SchmittTrigger = DISABLE` | 同左 |
| **DMA 数据寄存器** | `(uint32_t)(&pUART0->RBR_THR_DLL)` | `(uint32_t)(&pUART1->RBR_THR_DLL)` |
| **DMAMUX 请求源** | TX：`REQUEST_SOURCE_UART0_TX`(20)<br>RX：`REQUEST_SOURCE_UART0_RX`(21) | TX：`REQUEST_SOURCE_UART1_TX`(22)<br>RX：`REQUEST_SOURCE_UART1_RX`(23) |
| **NVIC 中断** | `UART0_IRQn`(13) → `UART0_IRQHandler` | `UART1_IRQn`(21) → `UART1_IRQHandler` |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 初始化结构体与参数宏

```c
typedef struct {
    uint32_t UART_BaudRate;             /* 波特率，需 < PCLKx / 16 */
    uint16_t UART_WordLength;           /* UART_WordLength_5b / _6b / _7b / _8b */
    uint16_t UART_StopBits;             /* UART_StopBits_1 / _1_5 / _2 */
    uint16_t UART_Parity;               /* UART_Parity_None / _Odd / _Even */
    uint16_t USART_HardwareFlowControl; /* 库函数未使用，可忽略或清零 */
} UART_InitTypeDef;
```

### 3.2 中断使能位、中断 ID 与状态标志

| 分类 | 精确宏/枚举 | 含义与用途 |
| :--- | :--- | :--- |
| **中断使能（`LHL_UART_ITConfig` 入参）** | `UART_IT_ERBFI` (`0x01`) | 接收数据可用中断使能（RXNE） |
| | `UART_IT_ETBEI` (`0x02`) | 发送保持寄存器空中断使能（TXE） |
| | `UART_IT_ELSI` (`0x04`) | 接收线路错误中断使能（BI/FE/PE/OE） |
| | `UART_IT_EDSSI` (`0x08`) | Modem 状态中断使能 |
| **中断状态（`IIR` / `LHL_UART_GetITStatus` / `GetPending`）** | `UART_IT_TXE` (`0x02`) | 发送空中断挂起 |
| | `UART_IT_RXNE` (`0x04`) | 接收就绪中断挂起 |
| | `UART_IT_ERROR` (`0x06`) | 线路错误中断挂起（奇偶/帧/溢出/间断错） |
| **线状态标志（`LSR` / `LHL_UART_GetFlag`）** | `UART_FLAG_DR` (`0x01`) | 接收数据就绪 |
| | `UART_FLAG_OE` / `PE` / `FE` (`0x02/04/08`) | 溢出 / 校验 / 帧错误 |
| | `UART_FLAG_THRE` (`0x20`) | 发送保持寄存器空（可写下一字节） |
| | **`UART_FLAG_TEMT`** (`0x40`) | **发送移位器完全空闲（进休眠/切 RS485 方向前必等此位！）** |

### 3.3 有效函数与内联宏清单

```c
/* 初始化与动态调速 */
LHL_StatusTypeDef LHL_UART_Init(UART_TypeDef* pUARTx, UART_InitTypeDef* UART_Init);
LHL_StatusTypeDef LHL_UART_SetBaudrate(UART_TypeDef* pUARTx, uint32_t UART_BaudRate);
void              LHL_UART_DeInit(void); /* 警告：源码硬编码仅复位 UART0，不支持 UART1！ */

/* 中断与标志 */
void              LHL_UART_ITConfig(UART_TypeDef* pUARTx, uint32_t UART_IT, FunctionalState NewState);
FlagStatus        LHL_UART_GetFlag(UART_TypeDef* pUARTx, uint16_t UART_FLAG);
ITStatus          LHL_UART_GetPending(UART_TypeDef* pUARTx, UART_IT_t UART_IT);
#define           LHL_UART_GetITStatus(pUARTx)      ((uint8_t)((pUARTx)->IIR))

/* 阻塞收发与单字节读写 */
LHL_StatusTypeDef LHL_UART_Transmit(UART_TypeDef *pUARTx, const uint8_t* pTxData, uint16_t size, uint32_t Timeout);
LHL_StatusTypeDef LHL_UART_Receive(UART_TypeDef *pUARTx, uint8_t* pRxData, uint16_t size, uint32_t Timeout);
void              LHL_UART_SendData(UART_TypeDef* pUARTx, uint8_t Data);
uint8_t           LHL_UART_ReceiveData(UART_TypeDef* pUARTx);
#define           LHL_UART_ReadData(pUARTx)         ((uint8_t)((pUARTx)->RBR_THR_DLL))
#define           LHL_UART_WriteData(pUARTx, Data)  (((pUARTx)->RBR_THR_DLL) = (Data))
```

> **禁用符号警告**：`LHL_UART_FlushData(pUARTx)` 在 `.h` 中有声明但在 `.c` 中被注释掉了，**禁止调用**（会导致链接报错）；清接收缓冲请写：`while (pUARTx->LSR & UART_FLAG_DR) { (void)LHL_UART_ReadData(pUARTx); }`。

---

## 4. 标准初始化流水线

```text
1. SystemClock_Config()                        // 确保 PCLK1/PCLK2 频率已确定且 > 16 * BaudRate
2. LHL_GPIO_Init() 配置 RX 与 TX 复用引脚       // RX: INPUT + Schmitt ENABLE; TX: OUTPUT_PP
3. LHL_UART_Init(pUARTx, &uartInit)            // 自动开时钟、配波特率与 LCR 帧格式
4. 按工作模式分支：
   ├─ [模式 1: 轮询/printf] 结束（在 lh32m0xx_lhl.h 定义 LHL_UART_PRINTF pUART0 且勾 MicroLIB）
   ├─ [模式 2: 中断收发]    LHL_UART_ITConfig(pUARTx, UART_IT_ERBFI [| UART_IT_ELSI], ENABLE) -> NVIC_SetPriority -> NVIC_EnableIRQ
   ├─ [模式 3: DMA 定长]    LHL_DMAMUX_Init -> LHL_DMA_Init -> [DMA 中断] -> LHL_DMA_Start
   ├─ [模式 4: DMA 空闲帧]  配 BTIM1 超时 -> DMAMUX(UART_RX->CH0) -> DMA0(Chaining->CH1) -> DMA1(SGA 写 BTIM1) -> LHL_DMA_Start(&hDMA0)
   └─ [模式 5: 低功耗唤醒]  RX 引脚同步 LHL_GPIO_SetEXTILine + EXTI 下降沿(优先级高于 UART) -> LHL_PWR_SetPowerMode
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：基础初始化（UART0 115200-8N1，支持 `printf` 与阻塞收发）

```c
void UART0_Config(uint32_t baudrate)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    UART_InitTypeDef UART_InitStructure;

    /* P0.1 -> UART0_RX (SIN0) */
    GPIO_InitStructure.Pin            = GPIO_PIN_1;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate      = GPIO0_1_AF_SIN0;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    /* P0.2 -> UART0_TX (SOUT0) */
    GPIO_InitStructure.Pin            = GPIO_PIN_2;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIO0_2_AF_SOUT0;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    UART_InitStructure.UART_BaudRate   = baudrate;
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;
    UART_InitStructure.UART_StopBits   = UART_StopBits_1;
    UART_InitStructure.UART_Parity     = UART_Parity_None;
    LHL_UART_Init(pUART0, &UART_InitStructure);
}
```

### 5.2：中断接收 + 线路错误检测 + `RingBuffer` 解耦

```c
/* 全局变量（需在 lh32m0xx_lhl.h 中 extern 声明） */
uint8_t           g_uart0RxRaw[128];
RingBufferTypeDef g_uart0RxRb;
__RW uint32_t     g_uart0ErrCnt = 0;

void UART0_IT_Enable(void)
{
    LHL_RB_Init(&g_uart0RxRb, g_uart0RxRaw, sizeof(g_uart0RxRaw));
    LHL_UART_ITConfig(pUART0, UART_IT_ERBFI | UART_IT_ELSI, ENABLE);
    NVIC_SetPriority(UART0_IRQn, 1);
    NVIC_EnableIRQ(UART0_IRQn);
}

/* 放入 lh32m0xx_it.c */
void UART0_IRQHandler(void)
{
    uint8_t it = LHL_UART_GetITStatus(pUART0) & 0x0Fu;

    switch (it)
    {
        case UART_IT_RXNE:
            (void)LHL_RB_Put(&g_uart0RxRb, LHL_UART_ReadData(pUART0));
            break;

        case UART_IT_ERROR:
            g_uart0ErrCnt++;
            (void)pUART0->LSR; /* 读 LSR 清除线路错误中断 */
            while (pUART0->LSR & UART_FLAG_DR)
            {
                (void)LHL_UART_ReadData(pUART0); /* 丢弃错误字节，切勿调用未实现的 FlushData */
            }
            break;

        default:
            break;
    }
}
```

### 5.3：DMA 单次非阻塞发送（通用，可组合到 ADC/传感器上报）

```c
DMA_HandleTypeDef hDmaUartTx;

void UART0_DMA_TxConfig(DMA_CHANNEL_t ch, const uint8_t *buf, uint16_t len)
{
    DMAMUX_InitTypeDef dmamux;
    dmamux.DMA_Channel      = ch;
    dmamux.Request_Source   = REQUEST_SOURCE_UART0_TX;
    dmamux.Periodic_Trigger = DISABLE;
    dmamux.Cmd              = ENABLE;
    LHL_DMAMUX_Init(&dmamux);

    hDmaUartTx.Channel          = ch;
    hDmaUartTx.Mode             = DMA_DIRECT_MODE;
    hDmaUartTx.Request          = DMA_HARDWARE_REQUEST;
    hDmaUartTx.Init.Direction   = DMA_MEMORY_TO_PERIPH;
    hDmaUartTx.Init.Src_Address = (uint32_t)buf;
    hDmaUartTx.Init.Dest_Address= (uint32_t)(&pUART0->RBR_THR_DLL);
    hDmaUartTx.Init.Data_Width  = DMA_DATA_WIDTH_1B;
    hDmaUartTx.Init.Data_Size   = 1;
    hDmaUartTx.Init.Repetition  = len;
    hDmaUartTx.Init.Trans_Mode  = DMA_SINGLE_TRANSMISSION;
    if (LHL_DMA_Init(&hDmaUartTx) != LHL_OK) { while (1); }
}
/* 每次发送只需：LHL_DMA_Start(&hDmaUartTx); */
```

### 5.4：UART0 不定长接收（DMA0 链式 + DMA1 SGA + BTIM1 硬件空闲帧）

> **核心原理（官方经典组合）**：UART0 每收 1 字节触发 `DMA_CHANNEL_0` 存入环形数组 `commBuffer[256]`，同时 `DMA_CHANNEL_0` 链式触发 `DMA_CHANNEL_1`（Scatter-Gather 2 个 TCD）连续向 `pBTIM->TCTRL_1` 写 `0`（停/复位）和 `TEN|TIE`（重启倒计时）。当串口线上静默超过 `IDLE_FRAME_INTERVAL` 个字节时间后，`BTIMER_1` 溢出触发 `TIM6_IRQHandler`，即完成一帧不定长接收。

```c
/* 全局资源（需占 DMA_CHANNEL_0、DMA_CHANNEL_1 与 BTIMER_1/TIM6_IRQn） */
#define UART_RX_RING_SIZE   256U
#define UART_IDLE_CHARS     3U      /* 空闲判定阈值：3 个字节时间 */

uint8_t            g_uartRxRing[UART_RX_RING_SIZE];
volatile bool      g_uartFrameReady = false;
DMA_HandleTypeDef  hDmaUartRx, hDmaBtimKick;
DMA_InitTypeDef    g_btimTcdInit[2];
DMA_DES_N_TypeDef  g_btimTcdQueue[2] __ALIGN(32); /* 必须 32 字节对齐且持久存活 */
uint32_t           g_btimCtrlVal[2];

void UART0_DMA_IdleRx_Config(uint32_t baudrate)
{
    BTIM_Base_InitTypeDef btimInit;
    DMAMUX_InitTypeDef    dmamux;
    uint32_t              idlePeriod;

    /* 1. 配置 BTIMER_1 作为硬件帧超时计数器 */
    btimInit.MDIS         = ENABLE;
    btimInit.FreezingMode = DISABLE;
    btimInit.ChainedMode  = DISABLE;
    LHL_BTIM_Base_Init(pBTIM, &btimInit);

    /* 注意：16-bit BTIM 最大周期 65535，需保证 (SystemCoreClock * UART_IDLE_CHARS * 10 / baudrate) <= 65535 */
    idlePeriod = (SystemCoreClock * UART_IDLE_CHARS * 10UL) / baudrate - 1UL;
    LHL_BTIM_SetPeriod(BTIMER_1, (uint16_t)idlePeriod);

    g_btimCtrlVal[0] = 0U;
    g_btimCtrlVal[1] = BTIM_TCTRL_TEN_Msk | BTIM_TCTRL_TIE_Msk;

    LHL_BTIM_ITConfig(BTIMER_1, ENABLE);
    NVIC_EnableIRQ(TIM6_IRQn);

    /* 2. DMAMUX: UART0_RX -> DMA_CHANNEL_0 */
    dmamux.DMA_Channel      = DMA_CHANNEL_0;
    dmamux.Request_Source   = REQUEST_SOURCE_UART0_RX;
    dmamux.Periodic_Trigger = DISABLE;
    dmamux.Cmd              = ENABLE;
    LHL_DMAMUX_Init(&dmamux);

    /* 3. DMA0: 搬运 UART0 RX 到环形缓存，每字节链式触发 DMA1 */
    hDmaUartRx.Channel           = DMA_CHANNEL_0;
    hDmaUartRx.Request           = DMA_HARDWARE_REQUEST;
    hDmaUartRx.Mode              = DMA_CHAINING_MODE;
    hDmaUartRx.Init.Direction    = DMA_PERIPH_TO_MEMORY;
    hDmaUartRx.Init.Src_Address  = (uint32_t)(&pUART0->RBR_THR_DLL);
    hDmaUartRx.Init.Dest_Address = (uint32_t)g_uartRxRing;
    hDmaUartRx.Init.Data_Width   = DMA_DATA_WIDTH_1B;
    hDmaUartRx.Init.Data_Size    = 1;
    hDmaUartRx.Init.Repetition   = UART_RX_RING_SIZE;
    hDmaUartRx.Init.Trans_Mode   = DMA_CYCLIC_TRANSMISSION;
    hDmaUartRx.Init.Chaining     = TO_DMA_CHANNEL_1;
    if (LHL_DMA_Init(&hDmaUartRx) != LHL_OK) { while (1); }

    /* 4. DMA1: Scatter-Gather 写 BTIM1->TCTRL_1（先停后启） */
    hDmaBtimKick.Channel   = DMA_CHANNEL_1;
    hDmaBtimKick.Request   = DMA_HARDWARE_REQUEST;
    hDmaBtimKick.Mode      = DMA_SCATTER_GATHER_MODE;
    hDmaBtimKick.TCD_Count = 2;
    hDmaBtimKick.TCD_List  = g_btimTcdQueue;
    hDmaBtimKick.TCD_Init  = g_btimTcdInit;

    g_btimTcdInit[0].Direction    = DMA_MEMORY_TO_PERIPH;
    g_btimTcdInit[0].Src_Address  = (uint32_t)&g_btimCtrlVal[0];
    g_btimTcdInit[0].Dest_Address = (uint32_t)(&pBTIM->TCTRL_1);
    g_btimTcdInit[0].Data_Width   = DMA_DATA_WIDTH_4B;
    g_btimTcdInit[0].Data_Size    = 1;
    g_btimTcdInit[0].Repetition   = 1;
    g_btimTcdInit[0].Trans_Mode   = DMA_CYCLIC_TRANSMISSION;
    g_btimTcdInit[0].TCD_Address  = (int32_t)&g_btimTcdQueue[1];
    g_btimTcdInit[0].Auto_Start   = DISABLE;
    g_btimTcdInit[0].INT_Major    = DISABLE;
    g_btimTcdInit[0].INT_Half     = DISABLE;
    g_btimTcdInit[0].Chaining     = TO_DMA_CHANNEL_NONE;

    g_btimTcdInit[1]              = g_btimTcdInit[0];
    g_btimTcdInit[1].Src_Address  = (uint32_t)&g_btimCtrlVal[1];
    g_btimTcdInit[1].TCD_Address  = (int32_t)&g_btimTcdQueue[0];
    g_btimTcdInit[1].Auto_Start   = ENABLE; /* TCD0 完成后自动紧接执行 TCD1 */

    if (LHL_DMA_Init(&hDmaBtimKick) != LHL_OK) { while (1); }

    /* 5. 只需启动 DMA0，DMA1 由 DMA0 链式触发 */
    LHL_DMA_Start(&hDmaUartRx);
}

/* 放入 lh32m0xx_it.c */
void TIM6_IRQHandler(void)
{
    if (LHL_BTIM_GetPending(BTIMER_1) == SET)
    {
        LHL_BTIM_Stop(BTIMER_1);
        LHL_BTIM_ClearPending(BTIMER_1);
        g_uartFrameReady = true;
    }
}

/* 主循环取帧公式：
 * uint32_t cur = LHL_DMA_GetDestAddress(DMA_CHANNEL_0);
 * uint32_t len = (cur >= last) ? (cur - last) : (cur + UART_RX_RING_SIZE - last);
 * 按环形边界提取 len 字节后，更新 last = cur;
 */
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **UART → DMA** | `DMAMUX` + `DMA` | `REQUEST_SOURCE_UARTx_RX` 触发外设→内存搬运；`REQUEST_SOURCE_UARTx_TX` 触发内存→外设搬运 | `DMA_DATA_WIDTH_1B` 对应 `uint8_t[]`；若配 `4B` 需对应 `uint32_t[]` 缓存 |
| **UART + DMA + BTIM** | `BTIMER_1` (`TIM6_IRQn`) | 组成硬件级不定长空闲帧接收（见第 5.4 节） | 占用 **2 个 DMA 通道** + **1 个 16-bit BTIM**；高主频+低波特率时需校核 `idlePeriod <= 65535`（如 HCLK=8MHz, 9600bps, 3 字节 → 24999 安全；若 2400bps 需降 HCLK 或改小阈值） |
| **ADC/传感器 → UART** | `ADC` + `DMA` | 两条路径：① ADC 用 `DMA_CHANNEL_2` 采满后在主循环/ISR 触发 `UART_DMA_TX` 或 `printf`；② ADC0/1 用 `DMA0` 搬到结构体，完成后启动 `DMA1` 直接发 `UART0_TX` | `printf` 阻塞等待 `TEMT`，高速 ADC 采样（>1kSPS）切勿在高频中断内 `printf` |
| **UART + PWR + EXTI** | `PWR` + `EXTI` | RX 引脚配 `SIN0` + 上拉 + `LHL_GPIO_SetEXTILine` 下降沿，EXTI 优先级设高于 UART0（如 EXTI=0, UART0=1），唤醒后在 EXTI 中断里先 `NVIC_DisableIRQ(EXTI...)` 避免数据位反复进 EXTI，收完帧后清挂起并重开 EXTI | 波特率硬限：**DeepSleep1 ≤ 19200bps，DeepSleep2 ≤ 4800bps**；且休眠前必须等 `UART_FLAG_TEMT == SET` |
| **UART + GPIO (RS485)** | 任意 `GPIO` | 发送前拉高 DE/RE 引脚 → `LHL_UART_Transmit()` → **等待 `LHL_UART_GetFlag(pUARTx, UART_FLAG_TEMT) == SET`** → 拉低 DE/RE 切回接收 | 绝不能只等 `LHL_UART_Transmit` 返回就切回接收（此时最后一字节还在移位寄存器中！） |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **双串口时钟域不同**：`pUART0` 用 **`PCLK2`**，`pUART1` 用 **`PCLK1`**。若系统时钟把 APB1/APB2 设为不同分频，且动态修改过时钟，需重新调用 `LHL_UART_SetBaudrate()`。
2. **`LHL_UART_DeInit()` 仅支持 `UART0`**：源码硬编码了 `UART0RST_Msk` / `UART0EN_Msk`；如需复位 `UART1`，应直接操作 `RCC_APB1PeriphResetCmd(RCC_APB1RSTR_UART1RST_Msk, ...)`。
3. **`LHL_UART_FlushData()` 不可用**：`.c` 中已注释，会导致链接报错，请直接循环读 `LHL_UART_ReadData()` 直到 `UART_FLAG_DR == 0`。
4. **切勿同时对同一串口混用 `printf` 和 `UART_TX_DMA`**：`fputc()` 直接阻塞写 `RBR_THR_DLL` 并轮询 `TEMT`，会与 DMA 发送打架；建议调试日志放 `UART0`，业务 DMA 放 `UART1`，或严格分时互斥。
5. **UART 错误中断处理**：使能 `UART_IT_ELSI` 后，若发生校验/帧/溢出错误进入 `UART_IT_ERROR`，必须读 `LSR` 并读走 `RBR_THR_DLL` 才能清除中断，否则会死循环重复进中断。
6. **串口 1.5/2 停止位**：`UART_StopBits_1_5` 与 `UART_StopBits_2` 宏值相同（`0x04`），硬件依据数据位是否为 5-bit 自动选择 1.5 位或 2 位。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `Template_Minimal` | 最小模板 + `printf` | 标准工程结构与 `UART0_Config()` |
| `UART_Printf` | `printf` 重定向 | `LHL_UART_PRINTF` 与 MicroLIB 配置 |
| `UART_Interrupt` | 定长 RXNE / TXE 中断 | `LHL_UART_GetITStatus` + `switch` 写法 |
| `UART_Interrupt _with_Parity_Check` | 偶校验 + `UART_IT_ELSI` 错误中断 | 校验与线路错误中断（注意避开其中已失效的 `FlushData`） |
| `UART_DMA` | DMA0 RX + DMA1 TX 定长环回 | `DMAMUX` + 双通道直接模式收发 |
| `UART_DMA_Idle_Interrupt` | **DMA0+DMA1(SGA)+BTIM1 不定长空闲帧** | 不定长协议（Modbus/自定义帧）常用实现 |
| `UART_ADC_TIME_DMA` | **UART 不定长接收 + ADC0 乒乓双缓冲并发** | 多外设 DMA 通道规划（CH0/1 给串口，CH2 给 ADC） |
| `PWR_DeepSleep_LPUART` | DeepSleep2 串口 EXTI 唤醒 | RX 复用 EXTI 下降沿唤醒与波特率限制 |
| `ADC_DMA_UART` | 双路 ADC(SGA) → DMA1 → UART0 TX | 采集直通串口发送链 |
