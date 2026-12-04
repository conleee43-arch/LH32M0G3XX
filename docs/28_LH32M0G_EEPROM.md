# EEPROM 驱动参考（片内双页 Flash 虚拟 EEPROM 与磨损均衡）

> **说明**：本 SDK 的 `lh32m0g3x_eeprom.h/.c` **不是片外或 AFE 硬件 EEPROM 驱动，而是基于片内 2 个 4KB Flash 页（`PageA` + `PageB`）实现的日志型虚拟 EEPROM**（支持掉电保护、多实例、版本号递减仲裁与垃圾回收 GC）。本文同时给出 `LHL_EEPROM_Init()` 首次初始化写 `0xFFFFFFFF` 引发 HardFault 的 Bug 说明与安全绕行写法。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_eeprom.h`、`lib/lh32m0g3x_eeprom.c`、`inc/lh32m0g3x_flash.h`、`KEIL/startup_lh32m0g3x.s` 及 `Example/LH32M0G3x/EEPROM/{main.c,lh32m0xx_it.c}`、`I2C_Master_EEPROM`。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **底层介质与架构** | **软件虚拟 EEPROM（底层为片内主 Flash）**：每个实例占用 **2 个 4KB Flash 页**（`PageA`、`PageB`，共 8KB），通过 `Device_ID` 可划分多个独立实例；两页乒乓交替写入以实现磨损均衡与掉电安全 |
| **条目编码格式** | 每条记录占 **4 字节**（`EEPROM_MEMORY_SIZE = 0x04u`）：<br>• `Bit[31:24]`：8-bit 虚拟地址（有效范围 **`0x00` ~ `0xFE`**，**`0xFF` 保留禁用**，最多 **255 个独立槽位**）；<br>• `Bit[23:0]`：**24-bit 有效数据**（写入时高 8 位被 `& 0x00FFFFFF` 静默截断） |
| **页头与容量布局** | 每页 `0x1000` 字节 = **1024 个 4 字节条目**（注：源码注释误写为“1000 个条目”）：<br>• 偏移 `0x000`（条目 0）：`MagicNumber`（有效页为 `EEPROM_PAGE_VALID = 0xA5A5A5A5u`，擦除态为 `0xFFFFFFFFu`）；<br>• 偏移 `0x004`（条目 1）：`Version`（从 `EEPROM_INITIAL_VERSION = 0x00FFFFFFu` 起每次 GC 递减 1，两页均有效时以较小者为最新活动页）；<br>• 偏移 `0x008` ~ `0xFFC`（1022 个条目）：顺序追加写入的数据日志，由 `LHL_EEPROM_GetCursor()` 通过 $O(\log n)$ 二分查找定位 |
| **性能与等待时间** | • 读操作：从 `Cursor - 4` 倒序线性扫描（$O(n)$），首次命中即取最新值；<br>• 写操作：单字追加约 **120μs**，多字约 $120 \times n\ \mu\text{s}$；<br>• **垃圾回收（GC）**：活动页剩余空间不足时自动触发 `LHL_EEPROM_GarbageCollection()`（擦除备用页约 8ms + 256-bit 位图去重迁移 + 写页头，**最长阻塞约 50ms**） |
| **能力边界与澄清** | ① **关于 AFE EEPROM 中断**：启动文件 IRQ 23 虽存在 `EEPROM_IRQHandler`（注释为 `AFE EEPROM prog`），但 `lh32m0g3x_lhl_config.h` **未定义其 IRQn 枚举**，SDK 亦无 AFE 硬件 EEPROM 驱动；若需外接片外 EEPROM，请用 I2C 外设（参考 `Example/LH32M0G3x/I2C_Master_EEPROM`）；<br>② **24-bit 数值限制与哨兵冲突**：每个虚拟地址仅能存 24-bit 无符号数，且 **不能存 `0x00FFFFFF`**（被读函数当作“未找到”哨兵值！）；<br>③ **致命 Bug 警告**：原生 `LHL_EEPROM_Init()` 在双页全擦除（首次运行）分支会把读取值 `0xFFFFFFFF` 当地址写 Flash，直接 HardFault（见 §7.1 #1 与第 5.1 节安全绕行写法） |

---

## 2. 硬依赖与资源清单

| 资源项 | 规格与说明 |
| :--- | :--- |
| **底层外设依赖** | 完全依赖片内 `FLASH` 控制器（`pFLASH`、`LHL_FLASH_Erase`、`LHL_FLASH_ProgramWord`、`__LHL_FLASH_PROGRAM_ENABLE/DISABLE`）；建议初始化前显式开启 `RCC_APB1PeriphClockCmd(RCC_APB1ENR_FLASHEN_Msk, ENABLE)` |
| **Flash 空间规划** | 必须为每个实例预留 **2 个不与代码区重叠的独立 Flash 页**（推荐最末尾两页：`FLASH_PAGE_28` `0x0801C000` + `FLASH_PAGE_29` `0x0801D000`），并在 Keil IROM1 / 链接脚本中把固件上限从 `0x1E000` (120KB) 缩减至 `0x1C000` (112KB) |
| **中断与看门狗依赖** | • 虚拟 EEPROM 本身不使用 NVIC 中断；<br>• `LHL_EEPROM_Write()` 与 `LHL_EEPROM_GarbageCollection()` 内部**未关闭全局中断**，应用层调用前后应自行保护临界区；<br>• GC 最长耗时约 50ms，开启 IWDG 时调用前应先喂狗 |
| **位图宏依赖** | `lh32m0g3x_eeprom.c` 的 GC 使用 `BITMAP_GET` / `BITMAP_SET`（定义于 `lh32m0g3x_lhl_config.h`）对 256 个虚拟地址去重 |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 宏与状态机枚举（核对自 `lh32m0g3x_eeprom.h`）

```c
#define EEPROM_PAGE_ERASE       0xFFFFFFFFu /* 页面擦除标志 */
#define EEPROM_PAGE_VALID       0xA5A5A5A5u /* 页面有效魔数 */
#define EEPROM_MEMORY_SIZE      0x04u       /* 单条目 4 字节 */
#define EEPROM_PAGE_SIZE        0x1000u     /* 页字节大小 4096B (1024 条目) */
#define EEPROM_INITIAL_VERSION  0x00FFFFFFu /* 初始版本号（每次 GC 递减 1） */

typedef enum {
    EEPROM_STATE_INIT = 0u,      /* PageA 与 PageB 均为 0xFFFFFFFF（首次运行） */
    EEPROM_STATE_PAGE_A_ACTIVE,  /* PageA 有效且版本最新 */
    EEPROM_STATE_SWAP_A_TO_B,    /* 预留状态 */
    EEPROM_STATE_PAGE_B_ACTIVE,  /* PageB 有效且版本最新 */
    EEPROM_STATE_SWAP_B_TO_A,    /* 预留状态 */
    EEPROM_STATE_ERROR,          /* 两页魔数均非法（未格式化或损坏） */
} EEPROM_FSM_t;
```

### 3.2 初始化结构体与操作句柄

```c
typedef struct {
    uint8_t      Device_ID;   /* 虚拟 EEPROM 实例 ID（用于多实例区分） */
    uint8_t      Reserved[3];
    FLASH_PAGE_t PageA;       /* 页面 A 起始地址（如 FLASH_PAGE_28） */
    FLASH_PAGE_t PageB;       /* 页面 B 起始地址（如 FLASH_PAGE_29） */
} EEPROM_InitTypeDef;

typedef struct {
    EEPROM_FSM_t       State;      /* 状态机当前状态 */
    uint8_t            Reserved[3];
    uint32_t           Cursor;     /* 活动页下一个可写偏移（0x0008 ~ 0x1000） */
    uint32_t           Version;    /* 当前活动页版本号 */
    FLASH_PAGE_t       ActivePage; /* 当前活动页基址 */
    FLASH_PAGE_t       BackupPage; /* 备用页基址 */
    EEPROM_InitTypeDef Init;       /* 初始化参数 */
} EEPROM_HandleTypeDef;
```

### 3.3 有效函数清单

```c
LHL_StatusTypeDef LHL_EEPROM_Init(EEPROM_HandleTypeDef* EEPROM_Handle);             /* 注意：全擦除首次运行有致命 Bug，见 §5.1！ */
LHL_StatusTypeDef LHL_EEPROM_Read(EEPROM_HandleTypeDef* EEPROM_Handle, uint8_t address, uint32_t* data, uint8_t size);
LHL_StatusTypeDef LHL_EEPROM_Write(EEPROM_HandleTypeDef* EEPROM_Handle, uint8_t address, uint32_t* data, uint8_t size);
void              LHL_EEPROM_GarbageCollection(EEPROM_HandleTypeDef* EEPROM_Handle); /* 手动触发整理搬迁（约 50ms） */
void              LHL_EEPROM_ChipErase(EEPROM_HandleTypeDef* EEPROM_Handle);         /* 擦除 PageA 与 PageB（约 8~16ms） */
uint32_t          LHL_EEPROM_GetCursor(EEPROM_HandleTypeDef* EEPROM_Handle);         /* 二分查找当前活动页写游标 */

/* 弱定义回调函数（用户可在 main.c 重写） */
__WEAK void       LHL_EEPROM_InitCallback(EEPROM_HandleTypeDef *handle);
__WEAK void       LHL_EEPROM_InitErrorCallback(EEPROM_HandleTypeDef *handle);
```

> **禁用/高危调用警告**：
> 1. **严禁对全擦除的全新芯片直接调用原生 `LHL_EEPROM_Init()`**：在 `EEPROM_STATE_INIT` 分支（`lh32m0g3x_eeprom.c:72-73`）会把 `status_A1`/`status_A0` 的值（`0xFFFFFFFF`）当作 Flash 地址写入，直接触发 **HardFault**！必须先按 §5.1 的 `EEPROM_SafeInit()` 完成安全首次格式化，再交由 `LHL_EEPROM_Init()` 接管。
> 2. **禁止使用虚拟地址 `0xFF`**，且写入数据禁止使用 **`0x00FFFFFF`**。

---

## 4. 标准初始化流水线

```text
1. 在链接脚本中预留末尾双页（如 Page 28 + Page 29），确保固件不会越界覆盖
2. RCC_APB1PeriphClockCmd(RCC_APB1ENR_FLASHEN_Msk, ENABLE)
3. 填充 hEEPROM.Init（Device_ID / PageA / PageB）
4. 调用安全初始化包装 EEPROM_SafeInit(&hEEPROM)：
   ├─ 检查 PageA[0] 与 PageB[0] 魔数：
   │   ├─ 若均为 0xFFFFFFFF（首次上电）或均非法（损坏） -> 擦除两页 -> 关中断写入 PageA+4 (Version) 与 PageA (Magic)
   │   └─ 若至少一页有效 -> 直接继续
   └─ 调用 LHL_EEPROM_Init(&hEEPROM) 装载 ActivePage / BackupPage / Version / Cursor
5. 日常读取：LHL_EEPROM_Read()（若返回 0x00FFFFFF 表示该虚拟地址从未写入过）
6. 日常写入：关中断 + 校验 (address + size <= 0xFF) 且数据 != 0x00FFFFFF -> LHL_EEPROM_Write() -> 恢复中断
7. 系统空闲且 Cursor 接近 0x1000（如 > 0x0E00）时，主动在主循环调用 LHL_EEPROM_GarbageCollection() 避免关键业务期抖动
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：安全初始化与掉电安全读写封装（规避 `LHL_EEPROM_Init` HardFault Bug）

```c
EEPROM_HandleTypeDef g_hEeprom;

/* 安全初始化：规避 lh32m0g3x_eeprom.c:72-73 将 status_A1/A0(0xFFFFFFFF) 当地址写的 HardFault Bug */
LHL_StatusTypeDef EEPROM_SafeInit(EEPROM_HandleTypeDef *h, uint8_t devId, FLASH_PAGE_t pageA, FLASH_PAGE_t pageB)
{
    uint32_t magicA, magicB;
    uint32_t primask;

    RCC_APB1PeriphClockCmd(RCC_APB1ENR_FLASHEN_Msk, ENABLE);

    h->Init.Device_ID = devId;
    h->Init.PageA     = pageA;
    h->Init.PageB     = pageB;

    magicA = *(__RO uint32_t *)pageA;
    magicB = *(__RO uint32_t *)pageB;

    /* 若双页全擦除（首次运行）或魔数均无效（损坏），在应用层安全写入初始页头，避开库函数 INIT 分支 */
    if ((magicA != EEPROM_PAGE_VALID) && (magicB != EEPROM_PAGE_VALID))
    {
        if ((magicA != EEPROM_PAGE_ERASE) || (magicB != EEPROM_PAGE_ERASE))
        {
            LHL_EEPROM_ChipErase(h);
        }

        primask = __get_PRIMASK();
        __disable_irq();
        __LHL_FLASH_PROGRAM_ENABLE();
        LHL_FLASH_ProgramWord((uint32_t)pageA + EEPROM_MEMORY_SIZE, EEPROM_INITIAL_VERSION);
        LHL_FLASH_ProgramWord((uint32_t)pageA, EEPROM_PAGE_VALID);
        __LHL_FLASH_PROGRAM_DISABLE();
        __set_PRIMASK(primask);
    }

    /* 此时 PageA 必为 EEPROM_PAGE_VALID，进入正常的 PAGE_A_ACTIVE / PAGE_B_ACTIVE 分支 */
    return LHL_EEPROM_Init(h);
}

/* 安全写入：带地址越界检查、24-bit 哨兵检查与全局中断保护 */
LHL_StatusTypeDef EEPROM_SafeWrite(EEPROM_HandleTypeDef *h, uint8_t addr, uint32_t *data, uint8_t size)
{
    uint32_t          primask;
    LHL_StatusTypeDef ret;

    if ((data == NULL) || (size == 0U))             { return LHL_ERROR; }
    if (((uint16_t)addr + (uint16_t)size) > 0xFFU)  { return LHL_ERROR; } /* 拦截地址回绕或误写 0xFF */

    for (uint8_t i = 0; i < size; i++)
    {
        if ((data[i] & 0x00FFFFFFU) == 0x00FFFFFFU) { return LHL_ERROR; } /* 禁止写入与 Read 哨兵冲突的值 */
    }

    primask = __get_PRIMASK();
    __disable_irq();
    ret = LHL_EEPROM_Write(h, addr, data, size);
    __set_PRIMASK(primask);
    return ret;
}
```

### 5.2：32-bit 整数 / `float` 拆分为 2 个 24-bit 槽位存取（突破 24-bit 位宽限制）

```c
/* 将 1 个 32-bit 数据（或 float 的位模式）拆为低 16 位 + 高 16 位存入相邻 2 个虚拟地址（天然规避 0x00FFFFFF！） */
LHL_StatusTypeDef EEPROM_WriteU32(EEPROM_HandleTypeDef *h, uint8_t baseAddr, uint32_t val)
{
    uint32_t pair[2];
    pair[0] = val & 0x0000FFFFU;         /* 范围 0x0000~0xFFFF，绝不等于 0x00FFFFFF */
    pair[1] = (val >> 16) & 0x0000FFFFU;
    return EEPROM_SafeWrite(h, baseAddr, pair, 2U);
}

LHL_StatusTypeDef EEPROM_ReadU32(EEPROM_HandleTypeDef *h, uint8_t baseAddr, uint32_t *outVal)
{
    uint32_t pair[2];
    if (LHL_EEPROM_Read(h, baseAddr, pair, 2U) != LHL_OK) { return LHL_ERROR; }
    if ((pair[0] == 0x00FFFFFFU) || (pair[1] == 0x00FFFFFFU))
    {
        return LHL_ERROR; /* 该参数尚未初始化写入 */
    }
    *outVal = (pair[0] & 0xFFFFU) | ((pair[1] & 0xFFFFU) << 16);
    return LHL_OK;
}
```

### 5.3：主循环主动碎片整理（预防业务高峰触发 50ms GC 卡顿）

```c
void EEPROM_IdleMaintenance(EEPROM_HandleTypeDef *h)
{
    /* 当活动页剩余空间不足 512 字节（128 条目）时，在主循环安全时机主动 GC */
    if (h->Cursor >= (EEPROM_PAGE_SIZE - 512U))
    {
        uint32_t primask = __get_PRIMASK();
        /* 如开启 IWDG，此处先 LHL_IWDG_Reload(); */
        __disable_irq();
        LHL_EEPROM_GarbageCollection(h);
        __set_PRIMASK(primask);
    }
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **EEPROM → FLASH** | `FLASH` | 底层直接调用 `LHL_FLASH_Erase` 与 `LHL_FLASH_ProgramWord` 操作 `PageA`/`PageB` | 禁止对虚拟 EEPROM 占用的页再调用独立 `LHL_FLASH_*` |
| **传感器校准 → EEPROM** | `ADC` / `RTD` | 保存零点/增益校准系数、Modbus 从站地址、波特率等掉电保持参数 | 32-bit `float` 校准系数用 §5.2 拆成两个 16-bit 槽位存储，安全无截断 |
| **EEPROM + IWDG** | `IWDG` | 触发 GC 时最长阻塞约 50ms 且关中断 | 必须在写/GC 前喂狗，且看门狗超时配置应远大于 100ms |
| **片外大容量 EEPROM** | `I2C` | 需要 >255 条或大块字节存储时，改用片外 AT24Cxx 经 `pI2C` 挂载 | 参考 `Example/LH32M0G3x/I2C_Master_EEPROM` |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **致命 HardFault Bug — `LHL_EEPROM_Init()` 首次运行写 `0xFFFFFFFF` 地址**：`lh32m0g3x_eeprom.c:72-73` 原文为：
   ```c
   LHL_FLASH_ProgramWord((uint32_t)status_A1, EEPROM_Handle->Version);
   LHL_FLASH_ProgramWord((uint32_t)status_A0, EEPROM_PAGE_VALID);
   ```
   `status_A0`/`status_A1` 是读出来的**数据内容**（全擦除时为 `0xFFFFFFFF`），而不是 Flash 页地址！执行必触发 Cortex-M0+ 非对齐/总线错误 HardFault（正确应为 `EEPROM_Handle->Init.PageA + EEPROM_MEMORY_SIZE` 和 `EEPROM_Handle->Init.PageA`）。**在未修改 SDK 库源码前，务必使用 §5.1 的 `EEPROM_SafeInit()` 绕过 `EEPROM_STATE_INIT` 分支！**
2. **24-bit 截断 + `0x00FFFFFF` 哨兵值冲突**：
   - `LHL_EEPROM_Write()` 强制 `*data++ & 0x00FFFFFF`，写入 32-bit 整数或 `float` 会丢失高 8 位。
   - `LHL_EEPROM_Read()` 把 `data[i] = 0x00FFFFFF` 当作“尚未找到”的初值，若某虚拟地址最新值恰好是 `0x00FFFFFF`，扫描循环不会将其视为已找到，反而会继续往前扫出更老的历史值覆盖！**用 §5.2 拆成双 16-bit 槽位可同时彻底规避上述两个问题**。
3. **`LHL_EEPROM_Write()` 缺少 `address + size > 0xFF` 越界检查**：`LHL_EEPROM_Read()` 有边界检查，但 `Write()` 仅检查了 `address == 0xFF`，若传入 `address = 0xFE, size = 3`，循环中 `address++` 会写出 `0xFF` 甚至回绕到 `0x00` 污染其他槽位！
4. **写操作与 GC 全程无 `__disable_irq()` 保护**：`LHL_EEPROM_Write()` 与 `LHL_EEPROM_GarbageCollection()` 直接操作 `__LHL_FLASH_PROGRAM_ENABLE()` 与 `LHL_FLASH_ProgramWord()`，期间若被 Flash 中的 ISR 打断会导致取指冲突，应用层必须加临界区保护。
5. **切勿在 ISR 中调用 `LHL_EEPROM_GarbageCollection()`**：官方案例 `EEPROM/lh32m0xx_it.c` 在按键中断里直接调 GC 并 `printf` 仅作教学演示；GC 阻塞长达 50ms，量产项目只应在主循环空闲期执行（见 §5.3）。
6. **页容量注释误差与 `State` 未更新**：`EEPROM_PAGE_SIZE = 0x1000u` 实际是 4096 字节 = 1024 个条目（有效数据槽 1022 个），非头文件注释的“1000个条目”；另 `EEPROM_STATE_INIT` 分支结束后未将 `State` 改为 `EEPROM_STATE_PAGE_A_ACTIVE`。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `EEPROM` | Page 28 + Page 29 虚拟 EEPROM 读写与手动 GC 演示 | 了解双页配置与回调机制（实机量产须引入 §5.1 安全初始化） |
| `I2C_Master_EEPROM` | I2C 外挂片外硬件 EEPROM | 需要外接真硬件 EEPROM 时的参考 |
