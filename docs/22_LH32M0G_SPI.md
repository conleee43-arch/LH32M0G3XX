# SPI 驱动参考（SPI0 / SPI1 主从全双工、片选管理与 DMA）

> **说明**：覆盖 `lh32m0g3x_spi.h/.c` 的有效 API、主从轮询/中断/DMA 多模式收发、软件与硬件片选（NSS）管理及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_spi.h`、`lib/lh32m0g3x_spi.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及 3 个 SPI 官方例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 2 个独立同步串口：**`pSPI0`**（APB2 / `PCLK2`）、**`pSPI1`**（APB1 / `PCLK1`） |
| **工作模式** | 主模式（`SPI_MODE_MASTER`）与从模式（`SPI_MODE_SLAVE`）；支持 CPOL/CPHA 全部 4 种时序组合（Mode 0 ~ Mode 3） |
| **帧与位序** | 8-bit（`SPI_DATASIZE_8BIT`）或 16-bit（`SPI_DATASIZE_16BIT`）；支持 MSB / LSB 先行；支持 2 线全双工、2 线只收、1 线半双工收/发 |
| **波特率分频** | 8 档硬件分频：`PCLKx / 2` ~ `PCLKx / 256`（`SPI_BAUDRATE_PSC_2` ~ `SPI_BAUDRATE_PSC_256`），仅主模式有效 |
| **收发方式** | 阻塞全双工（`LHL_SPI_TransmitReceive`）、单帧读写（`LHL_SPI_SendData`/`ReceiveData` 及宏）、`RXNE`/`TXE`/`ERR` 中断、双通道 DMA 硬件请求 |
| **片选管理** | 主机推荐 **软件 NSS（`SPI_NSS_SOFT`）+ 普通 GPIO 输出控片选**（支持一主多从）；从机推荐 **硬件 NSS（`SPI_NSS_HARD`）+ `CSNx` 复用引脚** |
| **能力边界** | ① **单向阻塞接口缺失**：`LHL_SPI_Transmit()` 与 `LHL_SPI_Receive()` 仅在 `.h` 声明，`.c` 中未实现；② **DMA 使能/CRC/半双工切向等辅助 API 在 `.c` 中均被注释**，使用 DMA 需直接置位 `pSPIx->CR2` 的 `SPI_DMAReq_Tx` / `SPI_DMAReq_Rx`；③ **`pSPI1` 引脚（P0.0~P0.3）与开发板默认 LED / UART0 / KEY 完全重叠** |

---

## 2. 硬依赖与资源清单

| 资源项 | SPI0 (`pSPI0`) | SPI1 (`pSPI1`) |
| :--- | :--- | :--- |
| **时钟源与使能** | `PCLK2`（`LHL_SPI_Init` 自动开启 `RCC_APB2ENR_SPI0EN_Msk`） | `PCLK1`（`LHL_SPI_Init` 自动开启 `RCC_APB1ENR_SPI1EN_Msk`） |
| **固定引脚复用（AF）** | `P1.4`：`GPIO1_4_AF_MISO0`（AF2）<br>`P1.5`：`GPIO1_5_AF_SCLK0`（AF2）<br>`P1.6`：`GPIO1_6_AF_MOSI0`（AF2）<br>`P1.7`：`GPIO1_7_AF_CSN0`（AF2） | `P0.0`：`GPIO0_0_AF_MISO1`（AF1）<br>`P0.1`：`GPIO0_1_AF_SCLK1`（AF1）<br>`P0.2`：`GPIO0_2_AF_MOSI1`（AF1）<br>`P0.3`：`GPIO0_3_AF_CSN1`（AF1） |
| **引脚冲突提示** | 与 `UART0` 方案 C/D（P1.4~P1.6）、`I2C`（P1.4 SDA）、`TIM2`（P1.4/P1.5）、`LPTIM`（P1.6/P1.7）互斥 | **与开发板默认 LED(P0.0)、`UART0`(P0.1/P0.2)、KEY1(P0.3) 全冲突！** 使用 SPI1 时需将调试串口改道至 `P0.6/P0.7` 或 `P1.4/P1.5` |
| **GPIO 模式约定** | **主机**：SCLK/MOSI 设 `GPIO_MODE_OUTPUT_PP`（`SchmittTrigger=DISABLE`）；MISO 设 `GPIO_MODE_INPUT` + `SchmittTrigger=ENABLE`；软件 CS 设 `GPIOx_AF_GPIO` + `GPIO_MODE_OUTPUT_PP`（默认拉高）<br>**从机**：SCLK/MOSI/CSN 推荐 `GPIO_MODE_INPUT` + `SchmittTrigger=ENABLE`（CSN 加 `GPIO_PULLUP`）；MISO 设 `GPIO_MODE_OUTPUT_PP` | 同左 |
| **DMA 数据寄存器** | `(uint32_t)(&pSPI0->DR)` | `(uint32_t)(&pSPI1->DR)` |
| **DMAMUX 请求源** | TX：`REQUEST_SOURCE_SPI0_TX`(14)<br>RX：`REQUEST_SOURCE_SPI0_RX`(15) | TX：`REQUEST_SOURCE_SPI1_TX`(16)<br>RX：`REQUEST_SOURCE_SPI1_RX`(17) |
| **NVIC 中断** | `SPI0_IRQn`(12) → `SPI0_IRQHandler` | `SPI1_IRQn`(17) → `SPI1_IRQHandler` |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 初始化结构体与参数枚举

```c
typedef struct {
    SPI_DIRECTION_t Direction;         /* SPI_DIR_2LINES_FULLDUPLEX(0x0000) / _2LINES_RXONLY(0x0400)
                                          SPI_DIR_1LINE_RX(0x8000) / _1LINE_TX(0xC000) */
    SPI_MODE_t      Mode;              /* SPI_MODE_MASTER(0x0104，已含 SSI=1) / SPI_MODE_SLAVE(0x0000) */
    SPI_DATASIZE_t  DataSize;          /* SPI_DATASIZE_8BIT(0x0000) / SPI_DATASIZE_16BIT(0x0800) */
    SPI_CPOL_t      CPOL;              /* SPI_CPOL_LOW(0x0000) / SPI_CPOL_HIGH(0x0002) */
    SPI_CPHA_t      CPHA;              /* SPI_CPHA_1EDGE(0x0000) / SPI_CPHA_2EDGE(0x0001) */
    SPI_NSS_t       NSS;               /* SPI_NSS_SOFT(0x0200) / SPI_NSS_HARD(0x0000) */
    SPI_BAUDRATE_t  BaudRatePrescaler; /* SPI_BAUDRATE_PSC_2 / _4 / _8 / _16 / _32 / _64 / _128 / _256 */
    SPI_FIRSTBIT_t  FirstBit;          /* SPI_FIRSTBIT_MSB(0x0000) / SPI_FIRSTBIT_LSB(0x0080) */
} SPI_InitTypeDef;
```

### 3.2 中断宏、状态标志与 DMA/寄存器位宏

| 分类 | 精确宏 | 值 | 含义与使用注意 |
| :--- | :--- | :--- | :--- |
| **中断使能（`LHL_SPI_ITConfig` 入参）** | `SPI_IT_TXE` | `0x71` | 发送缓冲空中断（`CR2.TXEIE`） |
| | `SPI_IT_RXNE` | `0x60` | 接收缓冲非空中断（`CR2.RXNEIE`） |
| | `SPI_IT_ERR` | `0x50` | 错误总中断使能（`CR2.ERRIR`，涵盖 OVR/MODF/CRCERR） |
| **中断查询（`LHL_SPI_GetPending` 入参）** | `SPI_IT_TXE` / `SPI_IT_RXNE` | `0x71` / `0x60` | 发送空 / 接收非空中断挂起 |
| | `SPI_IT_OVR` / `SPI_IT_MODF` / `SPI_IT_CRCERR` | `0x56` / `0x55` / `0x54` | 溢出 / 模式错 / CRC 错误中断挂起 |
| **状态标志（`LHL_SPI_GetFlag` 入参）** | `SPI_FLAG_RXNE` / `SPI_FLAG_TXE` | `0x0001` / `0x0002` | 接收非空 / 发送缓冲空 |
| | `SPI_FLAG_CRCERR` / `SPI_FLAG_MODF` / `SPI_FLAG_OVR` | `0x0010` / `0x0020` / `0x0040` | CRC 错 / 模式错 / 接收溢出 |
| | **`SPI_FLAG_BSY`** | **`0x0080`** | **总线忙（主机拉高 CS 或关闭 SPI 前必等此位清零！）** |
| **DMA 请求位（直接写 `pSPIx->CR2`）** | `SPI_DMAReq_Tx` / `SPI_CR2_TXDMAEN_Msk` | `0x0002` | 发送缓冲 DMA 请求使能 |
| | `SPI_DMAReq_Rx` / `SPI_CR2_RXDMAEN_Msk` | `0x0001` | 接收缓冲 DMA 请求使能 |
| **硬件 NSS 输出位（直接写 `pSPIx->CR2`）** | `SPI_CR2_SSOE_Msk` | `0x0004` | 主模式硬件 CSN 输出使能（单主单从硬件片选时用） |

### 3.3 有效函数与内联宏清单

```c
/* 初始化与启停 */
void              LHL_SPI_DeInit(SPI_TypeDef* pSPIx);
void              LHL_SPI_Init(SPI_TypeDef* pSPIx, SPI_InitTypeDef* SPI_Init); /* 内部自动置位 SPE！ */
void              LHL_SPI_Cmd(SPI_TypeDef* pSPIx, FunctionalState NewState);

/* 中断与标志 */
void              LHL_SPI_ITConfig(SPI_TypeDef* pSPIx, uint8_t SPI_IT, FunctionalState NewState);
ITStatus          LHL_SPI_GetPending(SPI_TypeDef* SPIx, uint8_t SPI_IT);
void              LHL_SPI_ClearPending(SPI_TypeDef* SPIx, uint8_t SPI_IT); /* 仅清 CRCERR */
FlagStatus        LHL_SPI_GetFlag(SPI_TypeDef* pSPIx, uint16_t SPI_FLAG);

/* 阻塞与单帧收发 */
LHL_StatusTypeDef LHL_SPI_TransmitReceive(SPI_TypeDef *SPIx, uint8_t *pTxData, uint8_t *pRxData, uint32_t Size, uint32_t Timeout);
void              LHL_SPI_SendData(SPI_TypeDef* SPIx, uint16_t Data);
uint16_t          LHL_SPI_ReceiveData(SPI_TypeDef* SPIx);
#define           LHL_SPI_ReadData(pSPIx)           ((pSPIx)->DR)
#define           LHL_SPI_WriteData(pSPIx, Data)    (((pSPIx)->DR) = (Data))
```

> **禁用符号警告**：
> 1. **`LHL_SPI_Transmit()`** 和 **`LHL_SPI_Receive()`** 在 `lh32m0g3x_spi.h` 第 251~252 行有原型声明，但在 `lh32m0g3x_spi.c` 中**完全未实现**，**禁止调用**（会导致链接报错）！单向收发请改用 `LHL_SPI_TransmitReceive()` 或基于 `SPI_FLAG_TXE`/`RXNE` 封装。
> 2. `lh32m0g3x_spi.c` 中以下旧版 StdPeriph 风格函数均已被注释掉且 `.h` 无声明：**`SPI_I2S_DMACmd`**、**`SPI_NSSInternalSoftwareConfig`**、**`SPI_SSOutputCmd`**、**`SPI_DataSizeConfig`**、**`SPI_BiDirectionalLineConfig`**、**`SPI_I2S_ClearFlag`** 以及全部 CRC 相关函数；如需启用 DMA 请求，请直接写 `pSPIx->CR2 |= SPI_DMAReq_Tx | SPI_DMAReq_Rx;`。

---

## 4. 标准初始化流水线

```text
1. SystemClock_Config()                        // 确定 PCLK2(SPI0) 或 PCLK1(SPI1)，以核算 SCLK 速率
2. LHL_GPIO_Init() 配置 MISO/SCLK/MOSI/CS 引脚  // 主机软 CS 配 GPIOx_AF_GPIO 并默认拉高；从机配 CSNx + 上拉
3. LHL_SPI_Init(pSPIx, &spiInit)               // 自动开时钟、二次写 CR1、并自动置位 SPE 使能外设
4. 按工作模式分支：
   ├─ [模式 1: 主机阻塞轮询] 拉低 CS -> LHL_SPI_TransmitReceive() -> 拉高 CS
   ├─ [模式 2: 主机中断收发] LHL_SPI_ITConfig(pSPIx, SPI_IT_RXNE, ENABLE) -> NVIC_EnableIRQ -> 拉低 CS -> 写首字节启动
   ├─ [模式 3: 从机中断收发] LHL_SPI_ITConfig(pSPIx, SPI_IT_RXNE, ENABLE) -> NVIC_EnableIRQ -> 预装首字节到 DR -> 通知主机
   └─ [模式 4: DMA 全双工]   配 DMAMUX(RX/TX) -> LHL_DMA_Init(RX/TX) -> 置位 pSPIx->CR2(RXDMAEN|TXDMAEN) -> 拉低 CS -> 启动 RX/TX DMA
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：SPI0 主机初始化 + 阻塞全双工收发（软件 CS）

```c
#define SPI0_CS_LOW()   LHL_GPIO_ResetPins(pGPIO1, GPIO_PIN_7)
#define SPI0_CS_HIGH()  LHL_GPIO_SetPins(pGPIO1, GPIO_PIN_7)

void SPI0_Master_Config(SPI_BAUDRATE_t prescaler)
{
    GPIO_InitTypeDef gpio;
    SPI_InitTypeDef  spi;

    /* P1.4 -> MISO0 (输入 + 施密特) */
    gpio.Pin = GPIO_PIN_4; gpio.Mode = GPIO_MODE_INPUT; gpio.Current = GPIO_CURRENT_4mA;
    gpio.Pull = GPIO_NOPULL; gpio.SchmittTrigger = ENABLE; gpio.Alternate = GPIO1_4_AF_MISO0;
    LHL_GPIO_Init(pGPIO1, &gpio);

    /* P1.5 -> SCLK0, P1.6 -> MOSI0 */
    gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.SchmittTrigger = DISABLE;
    gpio.Pin = GPIO_PIN_5; gpio.Alternate = GPIO1_5_AF_SCLK0; LHL_GPIO_Init(pGPIO1, &gpio);
    gpio.Pin = GPIO_PIN_6; gpio.Alternate = GPIO1_6_AF_MOSI0; LHL_GPIO_Init(pGPIO1, &gpio);

    /* P1.7 -> 软件 CS（普通推挽输出，空闲拉高） */
    gpio.Pin = GPIO_PIN_7; gpio.Current = GPIO_CURRENT_8mA; gpio.Alternate = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO1, &gpio);
    SPI0_CS_HIGH();

    /* SPI0 参数：Mode 3 (CPOL=1, CPHA=2Edge), 8-bit, MSB, 软 NSS */
    spi.Mode              = SPI_MODE_MASTER;
    spi.Direction         = SPI_DIR_2LINES_FULLDUPLEX;
    spi.DataSize          = SPI_DATASIZE_8BIT;
    spi.CPOL              = SPI_CPOL_HIGH;
    spi.CPHA              = SPI_CPHA_2EDGE;
    spi.BaudRatePrescaler = prescaler;         /* 例：PCLK2=4MHz + PSC_4 -> SCLK=1MHz */
    spi.NSS               = SPI_NSS_SOFT;
    spi.FirstBit          = SPI_FIRSTBIT_MSB;
    LHL_SPI_Init(pSPI0, &spi);                 /* 内部已自动置位 SPE */
}

/* 8-bit 阻塞全双工事务封装（txBuf 与 rxBuf 均不可为 NULL） */
LHL_StatusTypeDef SPI0_Master_Transfer(uint8_t *txBuf, uint8_t *rxBuf, uint32_t len)
{
    LHL_StatusTypeDef ret;
    SPI0_CS_LOW();
    ret = LHL_SPI_TransmitReceive(pSPI0, txBuf, rxBuf, len, LHL_NRM_TIMEOUT);
    SPI0_CS_HIGH();
    return ret;
}
```

### 5.2：SPI0 主机中断全双工收发（`RXNE` 字节接力）

```c
/* 全局变量（需在 lh32m0xx_lhl.h 中 extern 声明） */
#define SPI_XFER_LEN 8U
uint8_t       g_spiTxBuf[SPI_XFER_LEN] = {0xAA, 0x55, 0x08, 0, 0, 0, 0, 0};
uint8_t       g_spiRxBuf[SPI_XFER_LEN];
__RW uint16_t g_spiIdx  = 0;
__RW uint8_t  g_spiDone = 0;

void SPI0_Master_IT_Enable(void)
{
    LHL_SPI_ITConfig(pSPI0, SPI_IT_RXNE, ENABLE);
    NVIC_SetPriority(SPI0_IRQn, 1);
    NVIC_EnableIRQ(SPI0_IRQn);
}

void SPI0_Master_IT_Start(void)
{
    g_spiIdx  = 0;
    g_spiDone = 0;
    SPI0_CS_LOW();
    LHL_SPI_WriteData(pSPI0, g_spiTxBuf[0]); /* 写首字节触发硬件时钟并启动全双工交换 */
}

/* 放入 lh32m0xx_it.c */
void SPI0_IRQHandler(void)
{
    if (LHL_SPI_GetPending(pSPI0, SPI_IT_RXNE) == SET)
    {
        g_spiRxBuf[g_spiIdx++] = (uint8_t)LHL_SPI_ReadData(pSPI0);
        if (g_spiIdx >= SPI_XFER_LEN)
        {
            while (LHL_SPI_GetFlag(pSPI0, SPI_FLAG_BSY) == SET) {}
            SPI0_CS_HIGH();
            g_spiDone = 1;
        }
        else
        {
            LHL_SPI_WriteData(pSPI0, g_spiTxBuf[g_spiIdx]);
        }
    }
}
```

### 5.3：SPI0 从机硬件 NSS + 中断收发（含预装首字节与 RDY 握手）

```c
void SPI0_Slave_Config(void)
{
    GPIO_InitTypeDef gpio;
    SPI_InitTypeDef  spi;

    /* P2.0 -> RDY 输出，告知主机“从机已备好数据”（低电平有效，上电默认拉高） */
    gpio.Pin = GPIO_PIN_0; gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.Current = GPIO_CURRENT_4mA;
    gpio.Pull = GPIO_PULLUP; gpio.SchmittTrigger = DISABLE; gpio.Alternate = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO2, &gpio);
    LHL_GPIO_SetPins(pGPIO2, GPIO_PIN_0);

    /* 从机规范引脚方向：MISO0 输出，SCLK0/MOSI0/CSN0 输入+施密特 */
    gpio.Pin = GPIO_PIN_4; gpio.Mode = GPIO_MODE_OUTPUT_PP; gpio.Pull = GPIO_NOPULL;
    gpio.SchmittTrigger = DISABLE; gpio.Alternate = GPIO1_4_AF_MISO0;
    LHL_GPIO_Init(pGPIO1, &gpio);

    gpio.Mode = GPIO_MODE_INPUT; gpio.SchmittTrigger = ENABLE;
    gpio.Pin = GPIO_PIN_5; gpio.Pull = GPIO_NOPULL; gpio.Alternate = GPIO1_5_AF_SCLK0; LHL_GPIO_Init(pGPIO1, &gpio);
    gpio.Pin = GPIO_PIN_6; gpio.Pull = GPIO_NOPULL; gpio.Alternate = GPIO1_6_AF_MOSI0; LHL_GPIO_Init(pGPIO1, &gpio);
    gpio.Pin = GPIO_PIN_7; gpio.Pull = GPIO_PULLUP; gpio.Alternate = GPIO1_7_AF_CSN0;  LHL_GPIO_Init(pGPIO1, &gpio);

    spi.Mode              = SPI_MODE_SLAVE;
    spi.Direction         = SPI_DIR_2LINES_FULLDUPLEX;
    spi.DataSize          = SPI_DATASIZE_8BIT;
    spi.CPOL              = SPI_CPOL_HIGH;
    spi.CPHA              = SPI_CPHA_2EDGE;
    spi.BaudRatePrescaler = SPI_BAUDRATE_PSC_4;
    spi.NSS               = SPI_NSS_HARD;      /* 硬件片选 CSN0 */
    spi.FirstBit          = SPI_FIRSTBIT_MSB;
    LHL_SPI_Init(pSPI0, &spi);

    LHL_SPI_ITConfig(pSPI0, SPI_IT_RXNE, ENABLE);
    NVIC_SetPriority(SPI0_IRQn, 0);
    NVIC_EnableIRQ(SPI0_IRQn);
}

/* 每次发起从机应答前：先预装第 0 字节到 DR，再拉低 RDY 通知主机发时钟 */
void SPI0_Slave_PrepareFrame(void)
{
    g_spiIdx  = 0;
    g_spiDone = 0;
    LHL_SPI_SendData(pSPI0, g_spiTxBuf[0]);    /* 必须在主机来时钟前写入首字节！ */
    LHL_GPIO_ResetPins(pGPIO2, GPIO_PIN_0);    /* 拉低 RDY */
}
```

### 5.4：SPI0 双通道 DMA 全双工收发（直接操作 `pSPI0->CR2` 开启 DMA 请求）

```c
DMA_HandleTypeDef hDmaSpiRx, hDmaSpiTx;

void SPI0_DMA_Config(uint8_t *txBuf, uint8_t *rxBuf, uint16_t len)
{
    DMAMUX_InitTypeDef mux;

    /* 1. DMAMUX 绑定：RX -> CH0, TX -> CH1 */
    mux.Periodic_Trigger = DISABLE;
    mux.Cmd              = ENABLE;
    mux.DMA_Channel = DMA_CHANNEL_0; mux.Request_Source = REQUEST_SOURCE_SPI0_RX; LHL_DMAMUX_Init(&mux);
    mux.DMA_Channel = DMA_CHANNEL_1; mux.Request_Source = REQUEST_SOURCE_SPI0_TX; LHL_DMAMUX_Init(&mux);

    /* 2. RX DMA (外设 -> 内存) */
    hDmaSpiRx.Channel           = DMA_CHANNEL_0;
    hDmaSpiRx.Mode              = DMA_DIRECT_MODE;
    hDmaSpiRx.Request           = DMA_HARDWARE_REQUEST;
    hDmaSpiRx.Init.Direction    = DMA_PERIPH_TO_MEMORY;
    hDmaSpiRx.Init.Src_Address  = (uint32_t)(&pSPI0->DR);
    hDmaSpiRx.Init.Dest_Address = (uint32_t)rxBuf;
    hDmaSpiRx.Init.Data_Width   = DMA_DATA_WIDTH_1B;
    hDmaSpiRx.Init.Data_Size    = 1;
    hDmaSpiRx.Init.Repetition   = len;
    hDmaSpiRx.Init.Trans_Mode   = DMA_SINGLE_TRANSMISSION;
    if (LHL_DMA_Init(&hDmaSpiRx) != LHL_OK) { while (1); }

    /* 3. TX DMA (内存 -> 外设) */
    hDmaSpiTx.Channel           = DMA_CHANNEL_1;
    hDmaSpiTx.Mode              = DMA_DIRECT_MODE;
    hDmaSpiTx.Request           = DMA_HARDWARE_REQUEST;
    hDmaSpiTx.Init.Direction    = DMA_MEMORY_TO_PERIPH;
    hDmaSpiTx.Init.Src_Address  = (uint32_t)txBuf;
    hDmaSpiTx.Init.Dest_Address = (uint32_t)(&pSPI0->DR);
    hDmaSpiTx.Init.Data_Width   = DMA_DATA_WIDTH_1B;
    hDmaSpiTx.Init.Data_Size    = 1;
    hDmaSpiTx.Init.Repetition   = len;
    hDmaSpiTx.Init.Trans_Mode   = DMA_SINGLE_TRANSMISSION;
    if (LHL_DMA_Init(&hDmaSpiTx) != LHL_OK) { while (1); }

    /* 4. SDK 未提供 LHL_SPI_DMACmd，直接置位 CR2 的 RXDMAEN 与 TXDMAEN */
    pSPI0->CR2 |= (SPI_DMAReq_Rx | SPI_DMAReq_Tx);
}

/* 发起一次 DMA 事务：先启 RX 再启 TX，收完且 BSY==RESET 后拉高 CS */
void SPI0_DMA_StartTransfer(void)
{
    SPI0_CS_LOW();
    LHL_DMA_Start(&hDmaSpiRx);
    LHL_DMA_Start(&hDmaSpiTx);
    /* 在 DMA1_CH0_IRQHandler(RX完成) 中等待 SPI_FLAG_BSY==RESET 后拉高 CS */
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **SPI ↔ DMA** | `DMAMUX` + `DMA` | `REQUEST_SOURCE_SPIx_RX/TX` 绑定任意两条 DMA 通道，源/目的外设地址固定为 `&pSPIx->DR` | 必须直接写 `pSPIx->CR2 |= SPI_DMAReq_Rx \| SPI_DMAReq_Tx`；8-bit 配 `DMA_DATA_WIDTH_1B`，16-bit 配 `DMA_DATA_WIDTH_2B`；先 `Start(RX)` 再 `Start(TX)` 防丢首字节 |
| **SPI + GPIO（一主多从 / 握手）** | 任意 `GPIO` | `SPI_NSS_SOFT` 下用多路普通 GPIO 做各自从机 CS，或加 1 路输入/EXTI 做从机 `DRDY/RDY` 握手（如外部 Σ-Δ ADC、SPI Flash、LCD） | 切换不同 CPOL/CPHA 从机时，须先等 `SPI_FLAG_BSY == RESET` → `LHL_SPI_Cmd(DISABLE)` → 重配 `LHL_SPI_Init()` |
| **SPI0 + UART0** | `pUART0` | `SPI0` 用 `P1.4~P1.7`，`UART0` 用开发板默认 `P0.1/P0.2`，完全零冲突 | 最推荐的调试 + SPI 业务组合 |
| **SPI1 + UART0/1** | `pUART0` / `pUART1` | `SPI1` 固定占 `P0.0~P0.3`，必须把 `UART0` 改到 `P0.6/P0.7` 或 `P1.4/P1.5`，或把调试口切到 `UART1(P1.0/P1.1)` | 切勿同时开启默认 `P0.1/P0.2` UART0 与 `pSPI1` |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **禁止调用 `LHL_SPI_Transmit()` / `LHL_SPI_Receive()`**：这两个函数在 `lh32m0g3x_spi.h` 有声明，但在 `lh32m0g3x_spi.c` 中**无任何实现**，调用必然触发链接错误；单向收发请用 `LHL_SPI_TransmitReceive()`（传入哑缓冲）或手写 `TXE/RXNE` 轮询。
2. **`LHL_SPI_ITConfig()` 严禁按位或组合入参（高危！）**：源码采用高 4 位编码 `CR2` 位偏移（`SPI_IT_TXE=0x71`, `SPI_IT_RXNE=0x60`, `SPI_IT_ERR=0x50`），函数内部执行 `itpos = SPI_IT >> 4; itmask = 1 << itpos;`。若写成 `LHL_SPI_ITConfig(pSPI0, SPI_IT_RXNE | SPI_IT_TXE, ENABLE)`，`0x60 | 0x71 = 0x71`，只会开启 `TXE` 而彻底丢掉 `RXNE`！必须**逐个分开调用**。
3. **`LHL_SPI_TransmitReceive()` 的 16-bit 长度语义与空指针陷阱**：
   - 在 `SPI_DATASIZE_16BIT` 模式下，`Size` 表示 **16-bit 帧数量**（不是字节数！），每帧以小端序（`pTxData[0] | (pTxData[1] << 8)`）读写 2 字节，缓冲区长度必须 `>= Size * 2`。
   - `pTxData` 和 `pRxData` 内部均无 `NULL` 判断，**严禁传 `NULL`**。
   - `Timeout` 在整个多字节循环中**共享递减**且使用 `--Timeout`，大包或慢速时钟需给足超时值，且绝不可传 `0`（会下溢成 `0xFFFFFFFF`）。
4. **`LHL_SPI_Init()` 行为细节**：内部已二次写入 `CR1`（先配置常规位再写 `Mode`，且 `SPI_MODE_MASTER = 0x0104` 自动置位 `SSI=1` 避免软 NSS 触发 MODF），并在末尾自动置位 `SPI_CR1_SPE_Msk`。但因 `SPI_CR1_CLEAR_Msk = 0x3040` 保留了 `SPE` 位，若在运行时重配 SPI 参数，须先 `LHL_SPI_Cmd(pSPIx, DISABLE)` 或 `LHL_SPI_DeInit(pSPIx)`。
5. **错误中断/标志清除差异**：`LHL_SPI_ClearPending()` 仅能清除 `CRCERR`；`OVR`（溢出）必须依次执行**读 `DR` → 读 `SR`** 才能清除；`MODF`（模式错）需**读 `SR` → 写 `CR1`** 才能清除。
6. **主模式释放 CS 前必须确认 `SPI_FLAG_BSY == RESET`**：尤其是使用 `TXE` 中断或 DMA 发送完成中断时，`TXE=1` 仅代表发送缓冲空，移位寄存器仍在输出最后若干位，过早拉高 CS 会截断末尾 bit。
7. **从机例程中 GPIO 方向小瑕疵**：官方 `SPI_M_S_Slave_Interrupt/main.c` 直接沿用了主机的 GPIO 方向（把从机 `SCLK/MOSI` 配成 `OUTPUT_PP`、`MISO` 配成 `INPUT`），虽因硬件 AF 接管能通信，但上电瞬间存在总线争用风险；实际项目建议按第 5.3 节配置（从机 `MISO` 为输出，`SCLK/MOSI/CSN` 为输入+施密特）。
8. **官方主机中断例程中的多余行**：`SPI_M_S_Master_Interrupt/main.c` 第 97 行写了 `NVIC_SetPriority(EXTI0_1_IRQn, 0);`（实为模板遗留，与 SPI0 无关），实际应配置 `NVIC_SetPriority(SPI0_IRQn, ...)`。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `SPI_M_S_Master_Polling` | SPI0 主机轮询 + 软件 CS + RDY 握手 | `LHL_SPI_TransmitReceive` 标准阻塞全双工用法 |
| `SPI_M_S_Master_Interrupt` | SPI0 主机 `RXNE` 中断接力收发 | 写首字节启动 + `SPI0_IRQHandler` 异步全双工状态机 |
| `SPI_M_S_Slave_Interrupt` | SPI0 从机 `SPI_NSS_HARD` + `RXNE` 中断 | 硬件 `CSN0` 从机配置、预装首字节到 `DR` 与主从握手流程 |
