# NVR参数持久化存储实施报告

**项目**：2CH3WRTD_Modbus RTD 测量系统
**版本**：V2.6（追加日志式存储 + 双页切换 垃圾回收 + 延迟通信重配置）
**日期**：2026-04-28
**状态**：待实施

---

## 1. 背景与目标

### 1.1 问题描述

当前 `rtd_calibrate.c` 中 `RtdCalibrate_Save()` 函数为空实现，校准参数仅存储在 RAM 中，断电后丢失。

**注意**：当前架构中，从机地址和波特率是**编译期常量**，不存在运行时变量。这意味着"通信配置持久化"不是增量改造，需要补一条完整的端口层重配置路径。

### 1.2 实施方案

| 目标 | 描述 | 工作边界 |
|------|------|------|
| 校准参数持久化 | CH1/CH2 的 K/B 增益系数掉电保存 | ✅ 增量改造 |
| 通信配置持久化 | 从机地址、波特率、校验方式掉电保存 | ⚠️ 需要端口层重配置 |
| 数据安全 | 写入前校验，读取时验证完整性 | ✅ 增量改造 |
| 磨损均衡 | 追加日志写入 + 双页切换 垃圾回收，延长 Flash 寿命 | ✅ 增量改造 |
| 容错恢复 | CRC 校验 + 掉电回退到最近有效记录 | ✅ 增量改造 |

### 1.3 当前架构限制（重要）

```
当前架构：
┌─────────────────────────────────────────────────────────────────────┐
│ Modbus_port.h (编译期常量)                                          │
│   #define MODBUS_PORT_BAUD_RATE 9600U    ← 波特率                   │
│   #define MODBUS_PORT_DEVICE_ADDRESS 0x50U ← 从机地址               │
└─────────────────────────────────────────────────────────────────────┘
                              ↓
┌─────────────────────────────────────────────────────────────────────┐
│ Modbus_port.c:104                                                    │
│   ModbusRtuReceiver_Init(&s_receiver, MODBUS_PORT_DEVICE_ADDRESS,..) │
│ Modbus_port.c:184                                                    │
│   UART_InitStructure.UART_BaudRate = MODBUS_PORT_BAUD_RATE;         │
└─────────────────────────────────────────────────────────────────────┘
                              ↓
┌─────────────────────────────────────────────────────────────────────┐
│ modbus_app.c:346-351                                                 │
│   s_holdingRegisters[0/1/2] = 默认值   ← 只是寄存器镜像，无副作用   │
│                                                                     │
│ modbus_app.c:919-926                                                 │
│   写入寄存器 0/1/2 不会有任何实际生效的代码！                       │
└─────────────────────────────────────────────────────────────────────┘

结论：当前 modbus_app.c 中的寄存器 0/1/2 只是镜像，写入后不会触发 UART 重配置。
```

### 1.4 解决方案概述

1. **校准参数持久化**：直接增量改造，NVR 模块提供读写接口
2. **通信配置持久化**：需要在端口层添加运行时重配置路径

### 1.5 Flash 物理特性约束

```
Flash 物理特性：
1. 写入前必须先擦除整个页面（4KB）
2. 擦除后所有位变为 1 (0xFFFF 或 0xFFFFFFFF)
3. 写入只能将 1 变为 0，无法将 0 变为 1
4. 通过 AHB 总线写入 Flash 时，仅支持 32 位（4 字节）对齐写入
5. 擦写寿命有限（LH32M0G3x 典型值：10,000 次）
```

**核心问题**：只修改少量参数，也不能在原地址上反复改写标志位或版本号；必须按页擦除，并按 32 位字对齐方式编程。

### 1.6 解决方案：追加日志式存储 + 双页切换 垃圾回收

**设计原理**：将 NVR 保留区划分为两个 4KB 页面（Page 28 / Page 29），任一时刻只有一个页面作为活动页。活动页内部采用**追加日志**方式顺序写入记录，每次保存都写入页内下一个空白位置，不覆盖旧记录；当活动页写满后，执行**双页切换垃圾回收**，切换到备用页继续写入。

```
┌─────────────────────────────────────────────────────────────────────────────┐
│                    NVR Reserve Area (8KB)                                  │
├────────────────────────────────────┬────────────────────────────────────────┤
│ Active Page  (4KB, log records)    │ Backup Page (4KB, used by 垃圾回收)         │
│ Record 0                           │ 擦除后待命，垃圾回收时接收最新有效记录       │
│ Record 1                           │                                        │
│ Record 2                           │                                        │
│ ...                                │                                        │
│ Record N                           │                                        │
│ 其余空间保持 0xFF                  │                                        │
└────────────────────────────────────┴────────────────────────────────────────┘
```

**存储流程**：
1. 上电时分别扫描 Page 28 和 Page 29，找到各自最后一条 `magic` 正确且 CRC 通过的记录。
2. 选择“最新有效记录所在页”为活动页，并将该记录加载到 RAM。
3. 正常保存时，在活动页内寻找下一个空记录位置，按 32 位字对齐方式顺序写入新记录。
4. 写入时先写 `seq/crc/len/payload`，最后单独写入 `magic` 作为提交标记。
5. 当活动页剩余空间不足以容纳一条完整记录时，触发方案 B：**双页切换 垃圾回收**。
6. 垃圾回收时先擦除备用页，再将活动页中的最新有效记录复制到备用页，复制完成后将备用页作为新的活动页；原活动页保留为下一轮 垃圾回收 的备用页。

**关键改进**：

- 不再依赖“固定槽位切换”或“原地更新版本号”，避免违反 Flash 的 0->1 写入约束。
- 记录有效性由“提交标记 + CRC”共同判定，掉电时最多丢失最后一条未提交记录。
- 通过双页切换 垃圾回收，在页面迁移过程中始终保留至少一份完整有效数据。

---

## 2. 存储需求分析

### 2.1 参数列表

| 序号 | 参数 | 类型 | 大小 | 来源 |
|------|------|------|------|------|
| 1 | CH1 is_valid | uint8 | 1 byte | rtd_calibrate.c |
| 2 | CH1 gain | float | 4 bytes | rtd_calibrate.c |
| 3 | CH1 offset | float | 4 bytes | rtd_calibrate.c |
| 4 | CH2 is_valid | uint8 | 1 byte | rtd_calibrate.c |
| 5 | CH2 gain | float | 4 bytes | rtd_calibrate.c |
| 6 | CH2 offset | float | 4 bytes | rtd_calibrate.c |
| 7 | 从机地址 | uint16 | 2 bytes | modbus_app.c |
| 8 | 波特率编码 | uint16 | 2 bytes | modbus_app.c |
| 9 | 校验编码 | uint16 | 2 bytes | modbus_app.c |

### 2.2 存储结构设计

#### 2.2.1 参数结构体

```c
/* 业务参数结构体（24 bytes） */
typedef struct __attribute__((packed)) {
    /* 校准参数 */
    uint8_t  ch1_is_valid;       /* CH1 参数有效标志 (1 byte) */
    float    ch1_gain;           /* CH1 增益 (4 bytes) */
    float    ch1_offset;         /* CH1 偏置 (4 bytes) */
    uint8_t  ch2_is_valid;       /* CH2 参数有效标志 (1 byte) */
    float    ch2_gain;           /* CH2 增益 (4 bytes) */
    float    ch2_offset;         /* CH2 偏置 (4 bytes) */

    /* 通信配置 */
    uint16_t slave_addr;         /* 从机地址 (2 bytes) */
    uint16_t baud_code;          /* 波特率编码 (2 bytes) */
    uint16_t parity_code;        /* 校验编码 (2 bytes) */
    /* 总计：1+4+4+1+4+4+2+2+2 = 24 bytes */
} NVR_Params_t;

_Static_assert(sizeof(NVR_Params_t) == 24, "NVR_Params_t must be 24 bytes");
```

#### 2.2.2 日志记录结构体

```c
/* 追加日志记录结构（36 bytes，4 字节对齐，适配 AHB 32 位写入） */
#define NVR_RECORD_MAGIC_VALID  0xA5C3E9F1UL

typedef struct __attribute__((packed, aligned(4))) {
    uint32_t     seq;            /* 单调递增序号，用于辅助判定新旧 */
    uint16_t     crc16;          /* 参数区 CRC16 */
    uint16_t     len;            /* 参数长度或格式版本 */
    NVR_Params_t params;         /* 参数负载（24 bytes） */
    uint32_t     magic;          /* 提交标记，必须最后写入 */
} NVR_Record_t;

_Static_assert(sizeof(NVR_Record_t) == 36, "NVR_Record_t must be 36 bytes");
_Static_assert((sizeof(NVR_Record_t) % 4) == 0, "NVR_Record_t must be word aligned");
/* 记录结构布局（4+2+2+24+4=36 bytes）：
 *   seq:      4 bytes  (偏移 0)
 *   crc16:    2 bytes  (偏移 4)
 *   len:      2 bytes  (偏移 6)
 *   params:  24 bytes  (偏移 8, NVR_Params_t)
 *   magic:    4 bytes  (偏移 32, 提交标记，最后写入)
 *   Total:   36 bytes
 */
```

### 2.3 存储布局

```
Flash Page 28 (0x0801C000) - NVR Page A
Flash Page 29 (0x0801D000) - NVR Page B

┌─────────────────────────────────────────────────────────────────────────────────┐
│ Active Page（示例：Page A）                                                    │
├───────────────┬───────────────┬───────────────┬───────────────────────────────┤
│ Record 0      │ Record 1      │ Record 2      │ ...                           │
├───────────────┼───────────────┼───────────────┼───────────────────────────────┤
│ seq=100       │ seq=101       │ seq=102       │ 后续空白区域保持 0xFFFFFFFF    │
│ crc16=xxxx    │ crc16=xxxx    │ crc16=xxxx    │                               │
│ len=24        │ len=24        │ len=24        │                               │
│ params=旧值   │ params=新值   │ params=最新值 │                               │
│ magic=VALID   │ magic=VALID   │ magic=VALID   │                               │
└───────────────┴───────────────┴───────────────┴───────────────────────────────┘

┌─────────────────────────────────────────────────────────────────────────────────┐
│ Backup Page（示例：Page B）                                                    │
├─────────────────────────────────────────────────────────────────────────────────┤
│ 常态下保持擦除态；活动页写满时先擦除此页，再复制最新有效记录并切换为活动页      │
└─────────────────────────────────────────────────────────────────────────────────┘

单页可用记录数：4096 / 36 = 113 条（余 28 bytes 不使用）
```

---

## 3. 目录结构

```
2CH3WRTD_Modbus/
├── nvr/                              # 新增 NVR 模块
│   ├── nvr_params.c                  # NVR 驱动实现
│   └── nvr_params.h                  # NVR 驱动头文件
├── rtd/
│   └── rtd_calibrate.c              # 修改：集成 NVR
├── Modbus_port/
│   └── modbus_app.c                  # 修改：集成 NVR
├── docs/                             # 新增
│   └── NVR参数持久化存储实施报告.md   # 本文档
└── KEIL/
    └── 2CH3WRTD_Modbus.uvprojx      # 修改：添加 nvr 目录
```

---

## 4. 代码实现

> 说明：本节仅保留与 V2.6 方案一致的关键接口和关键流程。旧版“双槽滚动写入/立即重配置”示例已移除，避免与前文设计结论冲突。

### 4.1 nvr_params.h

```c
/******************************************************************************
 * nvr_params.h - V2.6 推荐接口骨架（关键定义）
 ******************************************************************************/

#define NVR_PAGE_A_ADDR            0x0801C000UL
#define NVR_PAGE_B_ADDR            0x0801D000UL
#define NVR_PAGE_A_ID              FLASH_PAGE_28
#define NVR_PAGE_B_ID              FLASH_PAGE_29
#define NVR_PAGE_SIZE              0x1000U

#define NVR_RECORD_MAGIC_VALID     0xA5C3E9F1UL

/* 默认值必须与现有固件和PC运行环境预期一致 */
#define NVR_DEFAULT_CH_GAIN        1.0f
#define NVR_DEFAULT_CH_OFFSET      0.0f
#define NVR_DEFAULT_CH_VALID       1U
#define NVR_DEFAULT_SLAVE_ADDR     0x50U
#define NVR_DEFAULT_BAUD_CODE      3U   /* 9600 */
#define NVR_DEFAULT_PARITY_CODE    0U

typedef struct __attribute__((packed)) {
    uint8_t  ch1_is_valid;
    float    ch1_gain;
    float    ch1_offset;
    uint8_t  ch2_is_valid;
    float    ch2_gain;
    float    ch2_offset;
    uint16_t slave_addr;
    uint16_t baud_code;
    uint16_t parity_code;
} NVR_Params_t;

typedef struct __attribute__((packed, aligned(4))) {
    uint32_t     seq;
    uint16_t     crc16;
    uint16_t     len;
    NVR_Params_t params;   /* 24 bytes */
    uint32_t     magic;    /* 最后写入，作为提交标记 */
} NVR_Record_t;

_Static_assert(sizeof(NVR_Params_t) == 24, "NVR_Params_t must be 24 bytes");
_Static_assert(sizeof(NVR_Record_t) == 36, "NVR_Record_t must be 36 bytes");
_Static_assert((sizeof(NVR_Record_t) % 4U) == 0U,
               "NVR_Record_t must be 4-byte aligned");

void     NVR_Init(void);
uint8_t  NVR_Load(void);
uint8_t  NVR_Save(void);
uint16_t NVR_CalcCRC16(const uint8_t* data, uint16_t len);

void     NVR_GetCalibParams(uint8_t channel, uint8_t* is_valid, float* gain, float* offset);
void     NVR_SetCalibParams(uint8_t channel, uint8_t is_valid, float gain, float offset);
uint16_t NVR_GetSlaveAddr(void);
void     NVR_SetSlaveAddr(uint16_t addr);
uint16_t NVR_GetBaudCode(void);
void     NVR_SetBaudCode(uint16_t code);
uint16_t NVR_GetParityCode(void);
void     NVR_SetParityCode(uint16_t code);
```

### 4.2 nvr_params.c

```c
/******************************************************************************
 * nvr_params.c - V2.6 推荐流程骨架（关键流程）
 ******************************************************************************/

static NVR_Params_t g_nvr_params;   /* RAM 镜像 */
static uint32_t     g_nextSeq;      /* 下一条记录序号 */
static FLASH_PAGE_t g_activePage;   /* 当前活动页 */
static FLASH_PAGE_t g_backupPage;   /* 当前备用页 */

static void NVR_LoadDefaults(NVR_Params_t* params);
static bool NVR_FindLatestRecord(FLASH_PAGE_t page, NVR_Record_t* outRecord,
                                 uint32_t* outOffset);
static uint32_t NVR_FindNextWriteOffset(FLASH_PAGE_t page);
static bool NVR_WriteRecord(FLASH_PAGE_t page, uint32_t offset,
                            const NVR_Record_t* record);
static bool NVR_RunGcAndSwitchPage(void);

/* 关键约束：
 * 1. 每次写入都只能追加到空白区域，不能回写旧记录；
 * 2. 通过 AHB 写 Flash 仅支持 32 位对齐，因此所有编程按 word 组织；
 * 3. 记录写入顺序必须是：seq/crc/len/params -> 最后单独写 magic；
 * 4. 垃圾回收 使用双页切换：先擦备用页，再复制最新有效记录，复制成功后切换活动页。
 */

uint8_t NVR_Save(void)
{
    NVR_Record_t record;
    uint32_t offset;

    record.seq    = g_nextSeq;
    record.len    = sizeof(record.params);
    record.params = g_nvr_params;
    record.crc16  = NVR_CalcCRC16((const uint8_t*)&record.params,
                                  sizeof(record.params));
    record.magic  = NVR_RECORD_MAGIC_VALID;

    offset = NVR_FindNextWriteOffset(g_activePage);
    if ((offset + sizeof(NVR_Record_t)) > NVR_PAGE_SIZE) {
        if (!NVR_RunGcAndSwitchPage()) {
            return 0U;
        }
        offset = NVR_FindNextWriteOffset(g_activePage);
    }

    if (!NVR_WriteRecord(g_activePage, offset, &record)) {
        return 0U;
    }

    g_nextSeq++;
    return 1U;
}

/* NVR_WriteRecord() 推荐实现：
 *   Step1: 写入 [seq|crc16|len|params]，共 32 bytes；
 *   Step2: 最后单独写入 1 个 32 位 word：magic；
 * 只有 Step1/Step2 都成功时，该记录才算“已提交记录”。
 */

/* NVR_RunGcAndSwitchPage() 推荐实现：
 *   1. 擦除 g_backupPage；
 *   2. 从 g_activePage 找到最后一条有效记录；
 *   3. 将该记录复制到 g_backupPage 的第 0 条；
 *   4. 复制成功后交换 g_activePage / g_backupPage；
 *   5. 原活动页保留为下一轮 垃圾回收 的备用页。
 */
```

---

## 5. 与现有模块集成

### 5.1 rtd_calibrate.c 改动

```c
/* 文件：rtd/rtd_calibrate.c */

/* 修改 RtdCalibrate_Init() */
void RtdCalibrate_Init(void)
{
    uint8_t  is_valid;
    float    gain, offset;

    /* 从 Flash 加载校准参数 */
    NVR_GetCalibParams(0U, &is_valid, &gain, &offset);
    g_rtd_calibration_params[0].is_valid     = is_valid;
    g_rtd_calibration_params[0].gain          = gain;
    g_rtd_calibration_params[0].offset_ohms  = offset;

    NVR_GetCalibParams(1U, &is_valid, &gain, &offset);
    g_rtd_calibration_params[1].is_valid     = is_valid;
    g_rtd_calibration_params[1].gain          = gain;
    g_rtd_calibration_params[1].offset_ohms  = offset;
}

/* 修改 RtdCalibrate_Save() */
uint8_t RtdCalibrate_Save(void)
{
    /* 同步当前 RAM 参数到 NVR 缓存 */
    NVR_SetCalibParams(0U,
        g_rtd_calibration_params[0].is_valid,
        g_rtd_calibration_params[0].gain,
        g_rtd_calibration_params[0].offset_ohms);

    NVR_SetCalibParams(1U,
        g_rtd_calibration_params[1].is_valid,
        g_rtd_calibration_params[1].gain,
        g_rtd_calibration_params[1].offset_ohms);

    /* 写入 Flash */
    return NVR_Save();
}
```

### 5.2 Modbus_port.h 改动（新增）

```c
/* 文件：Modbus_port/Modbus_port.h */

/* 在文件末尾添加以下声明（在 #ifdef __cplusplus 之前） */

/**
 * @brief       申请通信参数重配置（延迟到安全点生效）
 * @details     仅记录待应用配置，不在当前请求处理中立即改 UART/地址。
 *              端口层应在当前帧应答发送完成后，或广播写处理完成后，于安全点统一应用。
 * @param addr  从机地址（1-247）
 * @param baud  波特率编码（见 modbus_app.h 中的定义）
 * @param parity 校验编码（0=无, 1=奇, 2=偶）
 */
void ModbusPort_RequestCommReconfig(uint8_t addr, uint16_t baud, uint16_t parity);

/**
 * @brief       在端口层安全点应用待生效通信参数
 * @details     该函数由端口层在应答发送完成后调用，负责真正重配 UART/BTIM1/DMA/Receiver。
 */
void ModbusPort_ApplyPendingCommConfigIfNeeded(void);
```

### 5.3 Modbus_port.c 改动（新增运行时重配置）

```c
/* 文件：Modbus_port/Modbus_port.c */

/* 当前生效配置 + 待应用配置 */
static uint8_t  s_currentSlaveAddr = MODBUS_PORT_DEVICE_ADDRESS;
static uint16_t s_currentBaudCode  = MODBUS_APP_RTD_DEFAULT_BAUDRATE_CODE;
static uint16_t s_currentParityCode = MODBUS_APP_RTD_DEFAULT_PARITY_CODE;
static uint8_t  s_pendingSlaveAddr;
static uint16_t s_pendingBaudCode;
static uint16_t s_pendingParityCode;
static bool     s_commReconfigPending;

/* 波特率编码表必须与 PyModRTU/协议文档保持一致 */
static const uint32_t s_baudRateTable[] = {
    1200U,    /* 0 */
    2400U,    /* 1 */
    4800U,    /* 2 */
    9600U,    /* 3 - 默认 */
    14400U,   /* 4 */
    19200U,   /* 5 */
    38400U,   /* 6 */
    56000U,   /* 7 */
    57600U,   /* 8 */
    115200U,  /* 9 */
};

void ModbusPort_RequestCommReconfig(uint8_t addr, uint16_t baud, uint16_t parity)
{
    s_pendingSlaveAddr   = addr;
    s_pendingBaudCode    = baud;
    s_pendingParityCode  = parity;
    s_commReconfigPending = true;
}

void ModbusPort_ApplyPendingCommConfigIfNeeded(void)
{
    uint16_t idleFrameValue;
    UART_InitTypeDef UART_InitStructure;
    uint16_t currentOffset;

    if (!s_commReconfigPending) {
        return;
    }

    /* 1. 先停止当前接收路径，避免在重配置过程中混入半帧状态 */
    LHL_BTIM_ITConfig(BTIMER_1, DISABLE);
    /* 必要时停止并重启 DMA0 环形接收，或至少清理软件侧 frame pending / wrap 计数 */

    /* 2. 重新配置 UART */
    UART_InitStructure.UART_BaudRate = s_baudRateTable[s_pendingBaudCode];
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;
    UART_InitStructure.UART_StopBits = UART_StopBits_1;
    UART_InitStructure.UART_Parity =
        (s_pendingParityCode == 1U) ? UART_Parity_Odd :
        (s_pendingParityCode == 2U) ? UART_Parity_Even :
                                      UART_Parity_None;
    (void)LHL_UART_Init(MODBUS_RTD_UART_INSTANCE, &UART_InitStructure);

    /* 3. 按新波特率重算 BTIM1 的 3.5 字符时间阈值 */
    idleFrameValue = (uint16_t)(((uint32_t)LHL_RCC_GetHCLKFreq() *
                                 MODBUS_PORT_IDLE_FRAME_BITS /
                                 s_baudRateTable[s_pendingBaudCode]) - 1U);
    LHL_BTIM_SetPeriod(BTIMER_1, idleFrameValue);

    /* 4. 重新同步 Receiver / DMA 接收状态 */
    currentOffset = (uint16_t)GetCurrentBufferOffset();
    ModbusRtuReceiver_Init(&s_receiver, s_pendingSlaveAddr,
                           MODBUS_PORT_MAX_COMM_SIZE, currentOffset);
    /* 若 DMA0 在目标实现中需要显式停启，应在此处完成重启和状态清零 */

    /* 5. 提交为当前生效配置 */
    s_currentSlaveAddr   = s_pendingSlaveAddr;
    s_currentBaudCode    = s_pendingBaudCode;
    s_currentParityCode  = s_pendingParityCode;
    s_commReconfigPending = false;

    LHL_BTIM_ITConfig(BTIMER_1, ENABLE);
    Log_Printf("ModbusPort: applied addr=%u baud_code=%u parity=%u\r\n",
               s_currentSlaveAddr, s_currentBaudCode, s_currentParityCode);
}

/* 端口层调用时序要求：
 * 1. ProcessReceivedFrame() 先处理请求；
 * 2. 若需要回复，先由 TransmitFrame() 完成当前帧应答；
 * 3. 应答完全发出、RS-485 恢复接收后，再调用 ModbusPort_ApplyPendingCommConfigIfNeeded()；
 * 4. 对广播写，同样在“本帧处理完成”后再 生效，避免中途切换通信参数。
 */
```

### 5.4 modbus_app.c 改动（触发重配置）

```c
/* 文件：Modbus_port/modbus_app.c */

/* 添加头文件 */
#include "Modbus_port.h"

/* 通信参数只暂存，不立即重配置 */
static void ModbusApp_WriteHoldingRegister(uint16_t address, uint16_t value) {
    s_holdingRegisters[address] = value;

    if (ModbusApp_IsCalibrationHoldingRegister(address)) {
        ModbusApp_SyncHoldingCalibrationParamsToRuntime();
    } else if ((address == MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS) ||
               (address == MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE) ||
               (address == MODBUS_APP_RTD_HOLDING_PARITY_CODE)) {
        /* 只更新镜像和 NVR RAM 缓存，不在当前请求处理中立即 生效 */
        NVR_SetSlaveAddr(s_holdingRegisters[MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS]);
        NVR_SetBaudCode(s_holdingRegisters[MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE]);
        NVR_SetParityCode(s_holdingRegisters[MODBUS_APP_RTD_HOLDING_PARITY_CODE]);

        ModbusPort_RequestCommReconfig(
            (uint8_t)s_holdingRegisters[MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS],
            s_holdingRegisters[MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE],
            s_holdingRegisters[MODBUS_APP_RTD_HOLDING_PARITY_CODE]);
    } else if ((address == MODBUS_APP_RTD_HOLDING_SAVE) && (value == 1U)) {
        /* 保存命令 */
        (void)RtdCalibrate_Save();
    }
}

/* 关键说明：
 * - FC06/FC16 都沿用现有逐寄存器写逻辑；
 * - 但对 0/1/2 三个通信寄存器，写阶段只“暂存 + 标脏”；
 * - 当前帧所有寄存器处理完成后，由端口层在应答发送完成后统一 生效；
 * - 这样 FC16 一次写 0/1/2 时不会暴露中间态，也不会打断当前请求回包。
 */
```

### 5.5 main.c 改动

```c
/* 文件：main.c */

int main(void)
{
    /* ... 时钟、GPIO、日志初始化 ... */

    /* 上电后先初始化 NVR（加载 Flash 参数） */
    NVR_Init();

    /* RTD 初始化 - 会从 NVR 获取校准参数 */
    if (RtdMeasurement_Init() == 0U)
    {
        Log_Printf("RTD Measurement Init Failed!\r\n");
        while (1) { }
    }

#ifdef MODBUS_ENABLED
    /* Modbus 初始化 - 会从 NVR 获取通信配置 */
    ModbusPort_Init();
#endif

    /* ... 主循环 ... */
}
```

---

## 6. KEIL 工程配置

### 6.1 添加文件到工程

1. 在 KEIL 工程中新建分组 `nvr`
2. 添加文件：`../nvr/nvr_params.c`
3. 添加头文件搜索路径：`../nvr`

### 6.2 Flash 地址确认

| 区域 | 地址 | 大小 | 用途 |
|------|------|------|------|
| Page 28 | 0x0801C000 | 4 KB | **NVR Page A（活动/备用页之一）** |
| Page 29 | 0x0801D000 | 4 KB | **NVR Page B（活动/备用页之一）** |

### 6.3 链接器分散加载文件修改（关键）

**问题**：

1. 当前工程未启用自定义 scatter 文件，`2CH3WRTD_Modbus.uvprojx` 中 `<ScatterFile>` 为空；
2. `KEIL/Objects/2CH3WRTD_Modbus.sct` 是 uVision 构建时自动生成文件，不适合作为手工维护源文件；
3. 当前 IROM 范围 `0x08000000 + 0x1E000`（120KB）覆盖 Page 0-29，后续代码增长可能覆盖 Page 28-29。

**解决方案**：在 `KEIL/` 目录下新增并启用手工维护的 scatter 文件，例如 `KEIL/2CH3WRTD_Modbus_nvr.sct`，显式将 IROM 缩减到 `0x0801C000`，从而保留 Page 28-29 作为 NVR 双页区。

**当前自动生成 scatter 文件（仅用于说明问题，不建议直接修改）**：
```sct
; KEIL/Objects/2CH3WRTD_Modbus.sct
LR_IROM1 0x08000000 0x0001E000  {    ; ← 覆盖到 Page 29
  ER_IROM1 0x08000000 0x0001E000  {
   *.o (RESET, +First)
   *(InRoot$$Sections)
   .ANY (+RO)
   .ANY (+XO)
  }
  RW_IRAM1 0x20000000 UNINIT 0x00002000  {
   .ANY (+RW +ZI)
  }
}
```

**建议新增的手工 scatter 文件**：
```sct
; KEIL/2CH3WRTD_Modbus_nvr.sct
; *************************************************************
; *** Scatter-Loading Description File ***
; NVR 区域保留：Page 28-29 (0x0801C000 - 0x0801DFFF)
; *************************************************************

LR_IROM1 0x08000000 0x0001C000  {    ; ← 缩小到 Page 27 末尾 (0x0801C000)
  ER_IROM1 0x08000000 0x0001C000  {  ; load address = execution address
   *.o (RESET, +First)
   *(InRoot$$Sections)
   .ANY (+RO)
   .ANY (+XO)
  }
  RW_IRAM1 0x20000000 UNINIT 0x00002000  {  ; RW data
   .ANY (+RW +ZI)
  }
}
```

**启用方式**：

1. 在 uVision 中打开 `Options for Target -> Linker`；
2. 关闭默认的 `Use Memory Layout from Target Dialog`，改为启用 `Scatter File`；
3. 指向 `.\2CH3WRTD_Modbus_nvr.sct`；
4. 保存工程后，确认 `2CH3WRTD_Modbus.uvprojx` 中：

```xml
<useFile>1</useFile>
<ScatterFile>.\2CH3WRTD_Modbus_nvr.sct</ScatterFile>
```

**关键修改说明**：

| 项目 | 原值 | 新值 | 说明 |
|------|------|------|------|
| LR_IROM1 大小 | 0x1E000 (120KB) | **0x1C000 (112KB)** | 排除 Page 28-29 |
| IROM 结束地址 | 0x0801E000 | **0x0801C000** | 刚好到 NVR 区起点 |
| NVR 保留区 | 无显式约束 | **Page 28-29 保留不用** | 由 IROM 缩减后空出双页区 |

**重要**：
1. 只要 `LR_IROM1` 缩减到 `0x0001C000`，链接器就不会再把代码放入 Page 28-29
2. `KEIL/Objects/*.sct` 为自动生成文件，后续构建可能覆盖，不应作为实施修改目标
3. Page 28-29 作为 NVR 保留区，由地址规划约定，不参与代码放置
4. 代码增长超过 112KB 时，链接器会报错，而不是覆盖 NVR 双页区

### 6.4 下载算法确认

**确认 KEIL 下载算法包含 Page 28-29**：
1. 打开 KEIL 工程选项 → Utilities → Settings
2. 确保 Flash Download 配置包含 `Erase Full Chip` 或 `Erase Needed Pages`
3. 烧录时会自动擦除并写入整个 Flash

当前工程文件已记录完整下载算法配置：

- `KEIL/2CH3WRTD_Modbus.uvprojx` 中 `FlashDriverDll` 为 `LH32M0G3x_FLASH.FLM`
- 起始地址 `-FS08000000`
- 覆盖长度 `-FL020000`（128 KB，范围 `0x08000000-0x0801FFFF`）

因此下载算法覆盖整个片上 Flash，包含 NVR 保留区 `Page 28-29 (0x0801C000-0x0801DFFF)`；链接布局与烧录范围一致，不存在“链接器保留了 NVR 区，但下载算法跳过这些页面”的配置错位。

---

## 7. 存储空间占用

| 项目 | 大小 | 说明 |
|------|------|------|
| NVR 双页保留区 | 8 KB | Page 28 + Page 29 |
| 单条日志记录 | 36 bytes | 4 字节对齐，适配 AHB 32 位写入 |
| 单页可用记录数 | 113 条 | 4096 / 36，余 28 bytes 不使用 |
| 代码增量 | ~2 KB | CRC + 读写逻辑 |
| **应用代码空间** | **112 KB** | 从 120KB 减少到 112KB |
| **Flash 总占用** | **8 KB（NVR）+ 应用代码** | |

---

## 8. 性能与寿命分析

### 8.1 写入时间

| 操作 | 时间 |
|------|------|
| 擦除一页 (4KB) | ~8 ms |
| 写入一条记录 (36 bytes, 9 words) | ~1.1 ms |
| **单次保存总计（正常路径）** | **~1.1 ms** |
| **单次保存总计（触发 垃圾回收）** | **~10-11 ms** |

### 8.2 追加写入周期

| 项目 | 值 |
|------|------|
| 单页可用记录数 | 113 条 |
| 垃圾回收 触发条件 | 活动页剩余空间不足 1 条记录 |
| 每次页面切换间隔 | **约 113 次保存切换一次活动页** |
| 单个物理页擦除间隔 | **约 226 次保存擦除一次** |

### 8.3 Flash 寿命计算

| 参数 | 值 |
|------|------|
| Flash 擦写寿命 | 10,000 次 |
| 每个物理页平均擦除间隔 | 226 次保存 |
| 双页总可保存次数 | 226 × 10,000 = **2,260,000 次保存** |
| 每天保存次数 | 10 次 |
| 可用天数 | 226,000 天 ≈ **619 年** |

### 8.4 磨损均衡效果

| 方案 | 每天10次保存的寿命 |
|------|---------------------|
| 原始方案（每次保存都擦除） | ~2.7 年 |
| **追加日志 + 双页切换 垃圾回收** | **~619 年** |

**结论**：追加日志 + 双页切换 垃圾回收 方案使 Flash 寿命不再是系统瓶颈。

---

## 9. 调试建议

### 9.1 上电日志观察

```
成功加载：
NVR: PageA last valid seq=42, PageB empty
NVR: Init done, active_page=PageA, next_seq=43
NVR: CH1 gain=1.000000 offset=0.000000
NVR: CH2 gain=1.000000 offset=0.000000
NVR: SlaveAddr=80 Baud=3 Parity=0

使用默认值（首次烧录）：
NVR: No valid record found, using defaults
NVR: Init done, active_page=PageA, next_seq=1
...
```

### 9.2 保存操作日志

```
保存完成：
NVR: Save completed, page=PageA, seq=43, gc=no

页面写满触发 垃圾回收：
NVR: Active page full, starting 垃圾回收 to PageB
NVR: 垃圾回收 completed, active_page=PageB, seq=114

通信参数延迟重配置：
ModbusPort: request addr=81 baud_code=5 parity=0
RTU app: replied func=0x10 len=8 bytes
ModbusPort: applied addr=81 baud_code=5 parity=0

保存失败：
NVR: Backup page erase failed
NVR: Record payload write failed
NVR: Record commit magic write failed
```

### 9.3 手动测试步骤

1. **首次烧录**：观察 Log 确认使用默认值
2. **修改参数**：通过 Modbus 写入新的 K/B 值
3. **触发保存**：写寄存器 17 = 1
4. **观察日志**：确认 "NVR: Save completed"
5. **断电重启**：确认参数恢复正确
6. **多次断电重启**：确认稳定性

---

## 10. 注意事项

### 10.1 写入时机

| 场景 | 是否写入 |
|------|----------|
| 校准完成后 | ✔ 写入 |
| 通信配置修改并确认保存后 | ✔ 写入 |
| 每次测量循环 | ✗ 不写入 |
| 频繁参数修改 | ✗ 避免连续写入 |

### 10.2 异常处理

| 场景 | 处理方式 |
|------|----------|
| 两页均无有效记录 | 使用默认参数 |
| 写入失败 | 返回错误码，PC运行环境可重试 |
| Flash 物理损坏 | 需更换芯片 |

### 10.3 兼容性说明

- 首次烧录后若检测到两页都无有效记录，会自动使用默认值
- 后续保存会以追加日志方式写入活动页
- `len` 字段可用于未来数据格式升级

---

## 11. 实施检查清单

### 11.1 代码实现

- [x] 创建 `nvr/` 目录
- [x] 实现 `nvr_params.h`
- [x] 实现 `nvr_params.c`
- [x] 修改 `rtd_calibrate.c` 集成 NVR
- [x] **修改 `Modbus_port.h` 添加 `ModbusPort_RequestCommReconfig()` / `ModbusPort_ApplyPendingCommConfigIfNeeded()` 声明**
- [x] **修改 `Modbus_port.c` 实现安全点通信重配置：UART + BTIM1 + DMA/Receiver 状态同步**
- [x] 修改 `modbus_app.c` 集成 NVR，并将通信参数改为“先暂存、后 生效”
- [x] 修改 `main.c` 添加 `NVR_Init()`

### 11.2 工程配置

- [x] 添加 KEIL 工程分组 `nvr`
- [x] 添加 `nvr_params.c` 到工程
- [x] 添加头文件搜索路径 `../nvr`
- [x] **新增 `KEIL/2CH3WRTD_Modbus_nvr.sct` 并在工程中启用**
  - 缩减 IROM 大小：0x1E000 → 0x1C000（排除 Page 28-29）
  - 明确保留 Page 28-29 作为 NVR 双页区
- [x] **修改 `KEIL/2CH3WRTD_Modbus.uvprojx` 启用自定义 scatter 文件**
- [x] 确认 Flash 下载算法包含 Page 28-29
- [x] 编译验证代码大小不超过 112KB

### 11.3 测试验证

说明：以下为板级手工验收清单。当前会话已完成 PC 运行环境自动化验证和 Keil 全量编译验证，实板步骤仍需按下面清单逐项执行。

- [ ] 烧录后观察上电 Log
- [ ] 通过 Modbus 修改校准参数
- [ ] 触发保存命令（寄存器 17 = 1）
- [ ] 观察保存成功日志
- [ ] **通过 FC06 写寄存器 0/1/2，确认当前请求先正常回包，再在下一帧使用新通信参数**
- [ ] **通过 FC16 一次写入寄存器 0/1/2，确认不会出现中间态，只在帧结束后一次 生效**
- [ ] **验证改波特率后 BTIM1 帧边界判断和 DMA 接收仍正常**
- [ ] 断电重启验证参数恢复
- [ ] 多次断电重启确认稳定性

### 11.4 文档更新

- [x] 更新 CLAUDE.md 中的 NVR 模块说明
- [x] 更新协议文档中的保存命令说明

### 11.5 2026-05-02 自动化验收记录

- Host tests：
  `powershell -ExecutionPolicy Bypass -File .\tests\host\run_host_tests_clang.ps1`
  - `modbus_app_test: ok`
  - `modbus_rtu_test: ok`
  - `nvr_params_test: ok`
  - `rtd_calibrate_test: ok`
  - `modbus_port_real_test: ok`
- Keil 命令行编译：
  `C:\Keil_v5\UV4\UV4.exe -b .\KEIL\2CH3WRTD_Modbus.uvprojx`
  - `0 Error(s), 0 Warning(s)`
  - `Program Size: Code=17928 RO-data=5672 RW-data=148 ZI-data=3380`
  - `Total ROM Size = 23748 bytes (23.19 kB) < 112 kB`
- 下载算法：
  - `FlashDriverDll = LH32M0G3x_FLASH.FLM`
  - 覆盖范围 `0x08000000-0x0801FFFF`
  - 包含 NVR 保留区 `Page 28-29`

---

## 12. 参考文件

| 文件 | 说明 |
|------|------|
| `Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_flash.h` | Flash 驱动头文件 |
| `Drivers/LHL/LH32M0G3x/lib/lh32m0g3x_flash.c` | Flash 驱动实现 |
| `Modbus_port/Modbus_port.h` | **端口层头文件（新增延迟重配置接口）** |
| `Modbus_port/Modbus_port.c` | **端口层实现（新增安全点 生效 逻辑）** |
| `Modbus_port/modbus_app.c` | Modbus 应用层（已接入 NVR RAM 镜像与保存命令） |
| `rtd/rtd_calibrate.c` | 校准模块（已接入 NVR 读写） |
| `KEIL/2CH3WRTD_Modbus_nvr.sct` | **已启用的手工 scatter 文件** |
| `KEIL/2CH3WRTD_Modbus.uvprojx` | **已启用自定义 scatter 文件路径并纳入 `nvr_params.c`** |

---

## 13. 版本历史

| 版本 | 日期 | 修改内容 |
|------|------|----------|
| V1.0 | 2026-04-28 | 初始版本（原地更新方案） |
| V2.7 | 2026-05-02 | 补充 Task 8 收尾记录：工程接线、下载算法确认、host tests 与 Keil 构建验收 |
| V2.0 | 2026-04-28 | 改为双槽滚动写入方案，提升寿命 |
| V2.1 | 2026-04-28 | 修正通信配置持久化：增加端口层运行时重配置路径（解决编译期常量问题） |
| V2.2 | 2026-04-28 | 修正链接器配置：修改 scatter 文件保留 NVR Page 28（解决代码覆盖问题） |
| V2.3 | 2026-04-28 | 修正 NVR_Params_t 大小：24 bytes（非 34 bytes）；修正 NVR_BuildSlot flags 参数传递逻辑 |
| V2.4 | 2026-04-28 | 修正 data.raw[60] 为 data.raw[24]：解决 CRC 计算包含未初始化内存的问题 |
| V2.5 | 2026-04-28 | 将总体设计改为“追加日志式存储 + 双页切换 垃圾回收”；补充 AHB 仅支持 32 位 Flash 写入约束；同步修正文档容量、寿命与链接器保留区说明 |
| V2.6 | 2026-04-28 | 修正通信重配置时序：由立即生效改为“先暂存、应答发送完成后统一 生效”；补充 BTIM1/DMA/Receiver 一并重配要求；修正文档中残留的旧版双槽/34-byte/scatter 描述 |

---

## 附录A：代码实现要点说明

### A.1 追加日志与双页切换原理

```
正常保存流程:
┌──────────────────────────────────────────────────────────────┐
│ 1. 扫描活动页，找到下一个空白记录位置                         │
│ 2. 准备新数据，seq = 上一条有效记录 + 1                       │
│ 3. 先按 32 位字写入 seq/crc/len/params                        │
│ 4. 最后单独写入 magic 提交标记                                │
│ 5. 旧记录保持不变，新记录成为最新有效参数                     │
└──────────────────────────────────────────────────────────────┘

页面写满后的 垃圾回收 流程:
┌──────────────────────────────────────────────────────────────┐
│ 1. 擦除备用页                                                 │
│ 2. 将活动页最后一条有效记录复制到备用页                       │
│ 3. 复制成功后，备用页切换为新的活动页                         │
│ 4. 后续保存继续追加到新活动页                                 │
│ 5. 原活动页保留为下一轮 垃圾回收 的备用页                           │
└──────────────────────────────────────────────────────────────┘
```

### A.2 掉电恢复机制

```
掉电发生在写入过程中：
├── payload 已写入，但 magic 未写入
│   └── 该记录视为未提交，启动时自动忽略，回退到上一条有效记录
│
├── payload 和 magic 都写入成功
│   └── 该记录成为新的最新有效记录
│
└── 垃圾回收 复制过程中掉电
    └── 至少仍保留旧活动页中的完整有效记录，系统可从旧页恢复

掉电发生在写入前：
└── 原数据保持不变，下次上电正常加载
```

### A.3 序号与提交标记设计

```c
#define NVR_RECORD_MAGIC_VALID  0xA5C3E9F1UL

/* 只有 magic 正确且 CRC 校验通过时，记录才算有效 */
static bool NVR_IsRecordValid(const NVR_Record_t* record)
{
    return (record->magic == NVR_RECORD_MAGIC_VALID) &&
           (record->crc16 == NVR_CalcCRC16((const uint8_t*)&record->params,
                                           sizeof(record->params)));
}
```

**为什么用追加位置 + 提交标记，而不是固定槽位 + 版本号切换？**
- 追加写入更贴合 Flash “只能 1->0” 的物理模型
- `magic` 最后写入，可天然区分“已提交记录”和“半写入记录”
- `seq` 只用于辅助排序，不承担单独的数据有效性责任

---

## 附录B：通信配置持久化架构说明

### B.1 问题分析

当前架构中，从机地址和波特率是编译期常量：

```
Modbus_port.h:
    #define MODBUS_PORT_BAUD_RATE 9600U        // 编译期常量
    #define MODBUS_PORT_DEVICE_ADDRESS 0x50U   // 编译期常量

Modbus_port.c:104:
    ModbusRtuReceiver_Init(&s_receiver, MODBUS_PORT_DEVICE_ADDRESS, ...); // 使用编译期常量

Modbus_port.c:184:
    UART_InitStructure.UART_BaudRate = MODBUS_PORT_BAUD_RATE; // 使用编译期常量
```

这意味着：
1. `modbus_app.c` 中 `s_holdingRegisters[0/1/2]` 只是寄存器镜像
2. 写入这些寄存器**不会有任何实际副作用**
3. 波特率和从机地址在初始化后**不可更改**

### B.2 解决方案

需要在端口层添加**延迟到安全点生效**的运行时重配置路径：

```
写入寄存器 0/1/2 后的调用链：
┌─────────────────────────────────────────────────────────────────────────────┐
│ ModbusApp_WriteHoldingRegister()                                           │
│   ├── 写入 s_holdingRegisters[address] = value                            │
│   ├── NVR_SetXxx() → 同步到 NVR RAM 缓存                                  │
│   └── ModbusPort_RequestCommReconfig() → 只记录 pending 配置              │
│                                                                             │
│ ProcessReceivedFrame()                                                      │
│   ├── ModbusApp_ProcessRequest() 处理完整请求                              │
│   ├── 若需要应答：TransmitFrame() 发完当前帧                               │
│   └── ModbusPort_ApplyPendingCommConfigIfNeeded()                          │
│                                                                             │
│ ModbusPort_ApplyPendingCommConfigIfNeeded()                                │
│   ├── 重新配置 UART（波特率/校验位）                                       │
│   ├── 重算 BTIM1 空闲帧阈值                                                 │
│   ├── 重新同步 DMA 接收状态 / 软件 offset / wrap 状态                      │
│   └── ModbusRtuReceiver_Init() → 使用新从机地址重新初始化 Receiver         │
└─────────────────────────────────────────────────────────────────────────────┘
```

### B.3 注意事项

1. **当前请求不能被打断**：不能在 `ModbusApp_ProcessRequest()` 处理中立即修改地址/波特率，否则当前应答可能用新参数发出，导致主站丢失回包。
2. **FC16 必须闭环处理**：现有 FC16 路径会逐寄存器调用 `ModbusApp_WriteHoldingRegister()`；因此 0/1/2 必须采用“先暂存、帧结束后一次 生效”，而不是逐项即时生效。
3. **重配置范围不能只改 UART**：BTIM1 的 3.5 字符时间阈值依赖波特率，DMA 环形接收和 `ModbusRtuReceiver` 的 offset/wrap 状态也必须一并同步。
4. **默认值要与现有系统一致**：首次无有效 NVR 数据时，应回落到 `0x50 / baud_code=3 / parity=0`，与现有固件和PC运行环境预期保持一致。

---

---

## 附录C：链接器保留区详解

### C.1 问题根因

```
当前 scatter 文件:
  LR_IROM1 0x08000000 0x0001E000  {  ; 120KB, Page 0-29
    ER_IROM1 ...
  }

NVR 指定地址:
  Page 28-29 @ 0x0801C000-0x0801DFFF ; ← 在 IROM 范围内！

链接器行为:
  - .ANY (+RO) 会填充整个 LR_IROM1 区域
  - 链接器不知道 NVR 区的存在
  - 代码增长时可能覆盖 Page 28-29
```

### C.2 解决方案对比

| 方案 | 优点 | 缺点 |
|------|------|------|
| A. 仅缩减 IROM 到 0x1C000 | 配置简单，能直接避免代码覆盖 Page 28-29 | 应用代码空间减少 8KB |
| B. 缩减 IROM + 额外符号标注 | 文档表达更明确 | 工具链写法更复杂，易引入歧义 |
| C. 分散加载多个段 | 灵活 | 复杂，不推荐 |

**推荐方案 A**：直接将 `LR_IROM1` 缩减到 `0x0001C000`，让 Page 28-29 自然留空作为 NVR 双页区。这样代码超过 112KB 时会在链接阶段报错，而不是静默覆盖 NVR。

### C.3 验证方法

修改 scatter 文件后，执行以下验证：

1. **编译验证**：确保代码能正常编译链接（无溢出警告）
2. **代码大小检查**：编译输出应显示 Code + RO + RW 不超过 112KB
3. **手动溢出测试**（可选）：在代码中添加大量数据，确认链接器报错位置在 NVR 区之外

### C.4 迁移路径

如果将来应用代码超过 112KB，考虑以下方案：

1. **启用 IAP 升级**：将引导加载程序放在 Page 0，应用程序从 Page 1 开始
2. **外置 EEPROM**：将 NVR 移到外部 I2C EEPROM
3. **减少功能**：裁剪不需要的功能模块

---

**报告结束**
