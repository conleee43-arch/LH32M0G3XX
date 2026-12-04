# CRC 驱动参考（硬件 CRC-32/MPEG-2 与软件 CRC8 / CRC16）

> **说明**：覆盖 `lh32m0g3x_crc.h/.c` 的片上硬件 **CRC32** 引擎（`pCRC32`）、独立 8-bit 暂存寄存器 `IDR`、配套软件 **CRC8** / **CRC16** 算法，并说明 **CRC-32/MPEG-2 与标准以太网 CRC-32 的差异**、**小端字节序问题** 以及 **CRC16-XMODEM ≠ Modbus RTU CRC16** 等常见易错点。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_crc.h`、`lib/lh32m0g3x_crc.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及 `Example/LH32M0G3x/CRC/main.c`。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **硬件引擎实例** | 1 个硬件 CRC32 计算单元：**`pCRC32`**（基址 `CRC32_BASE = 0x40023000`，AHB 总线），含 `DR`（32-bit 数据/结果）、`IDR`（8-bit 独立通用寄存器）、`CR`（控制/复位） |
| **硬件 CRC32 模型** | **固定模型：CRC-32/MPEG-2**（不可通过寄存器更改多项式/初值/翻转）：<br>• 多项式：`0x04C11DB7`（`LHL_CRC32_POLYNOMIAL`）；<br>• 初值：`0xFFFFFFFF`（写 `CR.RESET = 1` 装载）；<br>• 输入/输出位反转：**无（`RefIn = false, RefOut = false`）**；<br>• 最终异或值：**`0x00000000`** |
| **硬件计算速度** | 每次向 `pCRC32->DR` 写入 1 个 **32-bit Word**，硬件固定耗时 **4 个 AHB 时钟周期（HCLK）**；计算期间硬件自动挂起后续总线写访问，支持 CPU 背靠背连续写-写或写-读，**无需轮询忙标志** |
| **配套软件 CRC** | SDK 同文件附带 2 个**纯软件**字节流校验函数：<br>• `LHL_CRC8_Calculate()`：**CRC-8/SMBUS**（多项式 `0x07`，初值 `0x00`，无翻转，异或 `0x00`）；<br>• `LHL_CRC16_Calculate()`：**CRC-16/XMODEM**（多项式 `0x1021`，初值 `0x0000`，无翻转，异或 `0x0000`，循环 8 次展开加速） |
| **能力边界** | ① **硬件 CRC32 仅支持 32-bit Word 写入**，且每次按 MSB-first（Bit31 → Bit0）移位，不支持单字节直接写入；<br>② **硬件模型不是标准以太网/ZIP/PNG 的 CRC-32**（后者为 `RefIn=true, RefOut=true, XorOut=0xFFFFFFFF`），与 PC 端对接需明确模型或按 §5.3 转换；<br>③ **`LHL_CRC16_Calculate()` 不是 Modbus RTU 的 CRC-16**（Modbus RTU 为多项式 `0x8005`/反转 `0xA001`、初值 `0xFFFF`、低字节在前） |

---

## 2. 硬依赖与资源清单

| 资源项 | 硬件 CRC32 (`pCRC32`) | 软件 CRC8 / CRC16 |
| :--- | :--- | :--- |
| **时钟源与使能** | AHB (`HCLK`)：**`RCC_AHBENR_CRCEN_Msk`** (`Bit 6`)<br>（`LHL_CRC32_Calculate()` 内部自动开启；若直接操作寄存器流式计算须手动开启） | 无需外设时钟（纯 CPU 计算） |
| **寄存器清单** | • `pCRC32->DR` (`0x40023000`)：写新 Word 输入，读当前 CRC32 结果<br>• `pCRC32->IDR` (`0x40023004`)：低 8 位通用暂存，不受 `CR.RESET` 影响<br>• `pCRC32->CR` (`0x40023008`)：Bit 0 `CRC32_CR_RESET_Msk`（写 1 复位 DR 为 `0xFFFFFFFF`，硬件自动清 0） | 无 |
| **DMA / 中断** | 无独立 NVIC 中断；可通过 DMA `MEMORY_TO_MEMORY` 配合适当目标固定策略，但一般 CPU 写 4 HCLK/Word 已极快 | 无 |
| **对齐约束** | `pData` 指针**必须 4 字节对齐**，且 `Size` 单位为 **32-bit Word** | 任意字节对齐，`Size` 单位为 **Byte** |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 多项式宏与有效函数清单（核对自 `lh32m0g3x_crc.h`）

```c
/* 多项式定义 */
#define LHL_CRC8_POLYNOMIAL     0x07u       /* CRC-8: x^8 + x^2 + x + 1 */
#define LHL_CRC16_POLYNOMIAL    0x1021u     /* CRC-16/XMODEM: x^16 + x^12 + x^5 + 1 */
#define LHL_CRC32_POLYNOMIAL    0x04C11DB7u /* CRC-32/MPEG-2 */

/* 硬件 CRC32（注意：Size 单位是 32-bit Word！每次调用均自动 RESET 重算） */
uint32_t LHL_CRC32_Calculate(uint32_t *pData, uint16_t Size);

/* 软件 CRC8（Size 单位是 Byte，多项式 0x07，初值 0x00） */
uint8_t  LHL_CRC8_Calculate(uint8_t *pData, uint16_t Size);

/* 软件 CRC16（Size 单位是 Byte，多项式 0x1021，初值 0x0000，非 Modbus CRC16！） */
uint16_t LHL_CRC16_Calculate(uint8_t *pData, uint16_t Size);
```

> **禁用/易混淆提醒**：
> - `lh32m0g3x_crc.h/.c` 不存在初始化结构体或分段累计 API（如 `LHL_CRC32_Accumulate`）；如需分段流式计算（例如逐包校验 IAP 固件），请直接操作 `pCRC32->CR` 和 `pCRC32->DR`（见 §5.2）。

---

## 4. 标准初始化流水线

```text
1. [一次性整块校验（Word 数组 / Flash 区间）]
   └─ 直接调用 LHL_CRC32_Calculate(wordPtr, wordCount)    // 内部自动开时钟 + RESET + 逐字计算
2. [分段流式校验（IAP 分包 / 跨多段缓冲区）]
   ├─ RCC_AHBPeriphClockCmd(RCC_AHBENR_CRCEN_Msk, ENABLE)
   ├─ pCRC32->CR |= CRC32_CR_RESET_Msk                    // 仅在首包前复位一次
   ├─ 每收到一段数据：按大端/字序连续写入 pCRC32->DR
   └─ 末包写完直接读取 uint32_t crc = pCRC32->DR
3. [串口/协议短帧字节校验]
   ├─ 8-bit 校验：LHL_CRC8_Calculate(byteBuf, byteLen)
   └─ 16-bit XMODEM 校验：LHL_CRC16_Calculate(byteBuf, byteLen)
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：Flash 固件区 / 参数块一次性硬件 CRC32 校验

```c
/* 校验指定 Flash 起始地址（4 字节对齐）起共 wordCount 个 32-bit 字的 CRC-32/MPEG-2 */
uint32_t CRC32_CheckFlashBlock(uint32_t flashStartAddr, uint16_t wordCount)
{
    return LHL_CRC32_Calculate((uint32_t *)flashStartAddr, wordCount);
}
```

### 5.2：硬件 CRC32 分段流式计算（适用于 IAP 分包升级或超大 Flash 校验）

```c
void CRC32_StreamBegin(void)
{
    RCC_AHBPeriphClockCmd(RCC_AHBENR_CRCEN_Msk, ENABLE);
    pCRC32->CR |= CRC32_CR_RESET_Msk; /* 仅首包前复位为 0xFFFFFFFF */
}

void CRC32_StreamFeedWords(const uint32_t *words, uint32_t wordCount)
{
    for (uint32_t i = 0; i < wordCount; i++)
    {
        pCRC32->DR = words[i]; /* 硬件自动插入 4 HCLK 等待，可直接背靠背写 */
    }
}

/* 若输入是字节流，按网络字节序（b0 为最高字节）打包喂入硬件，与 PC 端标准 CRC-32/MPEG-2 字节流一致 */
void CRC32_StreamFeedBytesBE(const uint8_t *bytes, uint32_t byteLen4Aligned)
{
    for (uint32_t i = 0; i + 4U <= byteLen4Aligned; i += 4U)
    {
        uint32_t w = ((uint32_t)bytes[i]     << 24) |
                     ((uint32_t)bytes[i + 1] << 16) |
                     ((uint32_t)bytes[i + 2] << 8)  |
                     ((uint32_t)bytes[i + 3]);
        pCRC32->DR = w;
    }
}

uint32_t CRC32_StreamEnd(void)
{
    return pCRC32->DR;
}
```

### 5.3：借助硬件 CRC32 计算标准以太网/ZIP/PNG CRC-32（`RefIn=true, RefOut=true, XorOut=0xFFFFFFFF`）

```c
/* Cortex-M0+ 无硬件 RBIT 指令，使用 32-bit 快速软件位反转 */
static uint32_t crc_bitrev32(uint32_t x)
{
    x = ((x & 0x55555555U) << 1) | ((x >> 1) & 0x55555555U);
    x = ((x & 0x33333333U) << 2) | ((x >> 2) & 0x33333333U);
    x = ((x & 0x0F0F0F0FU) << 4) | ((x >> 4) & 0x0F0F0F0FU);
    x = ((x & 0x00FF00FFU) << 8) | ((x >> 8) & 0x00FF00FFU);
    return (x << 16) | (x >> 16);
}

/* 4 字节对齐块的标准以太网 CRC-32（与 zlib.crc32 / Python binascii.crc32 对齐） */
uint32_t CRC32_StandardEth_Words(const uint32_t *words, uint32_t wordCount)
{
    RCC_AHBPeriphClockCmd(RCC_AHBENR_CRCEN_Msk, ENABLE);
    pCRC32->CR |= CRC32_CR_RESET_Msk;

    for (uint32_t i = 0; i < wordCount; i++)
    {
        /* 小端内存中 b0 在最低字节；crc_bitrev32(w) 等价于先字节反转再每字节内位反转！ */
        pCRC32->DR = crc_bitrev32(words[i]);
    }
    return crc_bitrev32(pCRC32->DR) ^ 0xFFFFFFFFU;
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **CRC32 + FLASH (IAP/参数)** | `FLASH` | 写参数页或 IAP 固件后计算 CRC32 存入页尾，启动时复核校验 | 长度大于 `65535 Word`（256KB）时用 §5.2 流式接口（本芯片 Flash 120KB = 30720 Word，`uint16_t` 刚好覆盖） |
| **CRC + UART / SPI 通信** | `UART` / `SPI` | 短字节协议帧用 `LHL_CRC8_Calculate` / `LHL_CRC16_Calculate`，大块二进制帧用硬件 CRC32 | 若上位机使用 Modbus RTU，切勿直接用 `LHL_CRC16_Calculate`（见 §7.1 #4） |
| **CRC32 `IDR` 暂存** | 系统通用 | `pCRC32->IDR` 可保存 1 字节状态，即使执行 `CR.RESET` 也不会丢失 | 需保持 `RCC_AHBENR_CRCEN_Msk` 开启，且休眠掉电或芯片复位后清零 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **小端字节序陷阱（PC 端算出来对不上！）**：Cortex-M0+ 是小端架构，若把字节数组 `{0x11, 0x22, 0x33, 0x44}` 强转 `uint32_t*` 传给 `LHL_CRC32_Calculate()`，读取出的 Word 是 `0x44332211`，硬件从最高位开始依次喂入 `0x44 -> 0x33 -> 0x22 -> 0x11`！与 PC 端逐字节计算 CRC-32/MPEG-2 对齐时，必须按大端拼字（见 §5.2 `CRC32_StreamFeedBytesBE`）。
2. **CRC-32/MPEG-2 ≠ 标准以太网/ZIP CRC-32**：硬件没有输入/输出反转，也没有最终异或 `0xFFFFFFFF`。在在线 CRC 计算器核对 `LHL_CRC32_Calculate()` 时，必须选 **`CRC-32/MPEG-2`**；若上位机固定用标准以太网 CRC-32，请用第 5.3 节代码。
3. **非 4 字节对齐指针强转导致 HardFault**：`LHL_CRC32_Calculate()` 内部执行 `*pData++`（32-bit 加载），如果把任意偏移的 `uint8_t*` 强转为 `uint32_t*` 传入会直接触发 HardFault。
4. **`LHL_CRC16_Calculate()` 不是 Modbus RTU CRC16**：源码多项式 `0x1021`、初值 `0x0000`、高位优先，属于 **CRC-16/XMODEM**；而工业 Modbus RTU 要求多项式 `0x8005`（低位优先 `0xA001`）、初值 `0xFFFF`（例如 `2CH3WRTD_Modbus` 需使用独立 Modbus CRC16 函数）。
5. **`Size` 单位差异**：`LHL_CRC32_Calculate(uint32_t *pData, uint16_t Size)` 的 `Size` 是 **Word 个数（每项 4 字节）**，而 `LHL_CRC8_Calculate` / `LHL_CRC16_Calculate` 的 `Size` 是 **Byte 个数**。
6. **并发/中断重入风险**：芯片只有 1 个 `pCRC32` 硬件引擎，且 `LHL_CRC32_Calculate()` 开头会写 `CR.RESET`，若主循环正在计算 CRC32 时被 ISR 打断且 ISR 也调用 `LHL_CRC32_Calculate()`，会直接破坏主循环的中间状态！

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `CRC` | 10 Word 硬件 CRC32 + 4 Byte 软件 CRC8 计算并串口打印 | `LHL_CRC32_Calculate` 与 `LHL_CRC8_Calculate` 基础调用 |
