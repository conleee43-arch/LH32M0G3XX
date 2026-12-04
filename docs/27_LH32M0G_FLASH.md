# FLASH 驱动参考（120KB 片内主闪存擦除、编程与写保护）

> **说明**：覆盖 `lh32m0g3x_flash.h/.c` 的 30 页存储地址映射、页擦除/全片擦除、32-bit 字编程、写保护寄存器 `USER_WR_PROT`、中断向量拼写异常及源码中 **2 处严重 Bug**（含 `LHL_FLASH_Program()` 等待循环内误清 `PROGRAM_EN` 导致多字写入异常的问题）。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_flash.h`、`lib/lh32m0g3x_flash.c`、`Device/LH32M0G3x/lh32m0g3x.h`、`KEIL/startup_lh32m0g3x.s` 及 `Example/LH32M0G3x/FLASH/main.c`。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 1 个闪存控制器：**`pFLASH`**（基址 `FLASH_BASE = 0x40003C00`） |
| **存储容量与分页** | **120KB 用户空间**（`0x08000000` ~ `0x0801DFFF`），按 **4KB / 页**（`FLASH_PAGE_SIZE = 0x1000u`）划分，共 **30 页**：`FLASH_PAGE_0` (`0x08000000`) ~ `FLASH_PAGE_29` (`0x0801D000`) |
| **读写擦除粒度** | • **读操作**：直接通过 AHB 总线按 8/16/32-bit 指针读取（无需解锁）；<br>• **编程（写）**：**仅支持 32-bit Word（4 字节对齐）写入**，写前目标地址必须已擦除为 `0xFFFFFFFF`；单字耗时约 120μs；<br>• **擦除**：按 4KB 页擦除（`FLASH_CMD_PAGE_ERASE = 1u`，耗时约 4~8ms/页）或全用户区擦除（`FLASH_CMD_USER_SPACE_ERASE = 16u`） |
| **写保护与缓存** | • `pFLASH->USER_WR_PROT`（32-bit，复位值 `0xFFFFFFFF`）：某 bit 写 `0` 使能对应 block 写保护（`block = avail_flash_size / 32`）；<br>• `pFLASH->CTRL.CACHE_EN`（Bit 8）：`0 = 使能 Cache`，`1 = 关闭 Cache`；<br>• `pFLASH->CTRL.DEEP_SLEEP_AUTO`（Bit 5）：允许随 CPU 休眠自动进入深睡 |
| **能力边界** | ① **不支持单字节/半字编程**，且非 4 字节对齐写会直接触发 Cortex-M0+ HardFault；<br>② **在片执行（XIP）限制**：擦除/编程期间总线访问 Flash 会停顿，必须关闭全局中断（防止 ISR 从 Flash 取指），且**严禁擦写当前代码正在运行的页**；<br>③ **SDK 源码 `LHL_FLASH_Program()` 含严重 Bug**（见 §7.1 #1），多字编程强烈建议改用第 5.1 节安全写入封装 |

---

## 2. 硬依赖与资源清单

| 资源项 | 规格与说明 |
| :--- | :--- |
| **时钟源与使能** | • APB1 寄存器接口：`RCC_APB1ENR_FLASHEN_Msk` (`Bit 15`)；<br>• AHB 闪存接口电路：`RCC_AHBENR_FLITFEN_Msk` (`Bit 4`)；<br>• **注意**：`lh32m0g3x_flash.c` 内部**未调用**时钟使能函数，建议操作前显式调用 `RCC_APB1PeriphClockCmd(RCC_APB1ENR_FLASHEN_Msk, ENABLE);` |
| **解锁密钥** | `FLASH_UNLOCK_KEY = 0x789A0123u`（写 `pFLASH->USERKEY` 解锁，命令完成后硬件自动重新上锁）；`FLASH_LOCK_KEY = 0x8765FEDCu` |
| **DMAMUX 请求源** | `REQUEST_SOURCE_FLASH` (24) |
| **NVIC 中断** | `FLASH_IRQn` (15) → **启动文件函数名拼写异常为 `QSPI_IRQHandlern`**（末尾多一个 `n`！）；中断使能位在 `pFLASH->CTRL`（`CMD_DONE_INT_EN` / `PG_DONE_INT_EN` / `ERR_INT_EN`），中断/状态标志在 `pFLASH->STAT`（读清） |
| **看门狗约束** | 擦除/多字编程全程关闭全局中断且阻塞耗时数毫秒，若已开启 IWDG 必须在擦写前喂狗，避免看门狗复位损坏数据 |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 地址宏、页枚举与状态标志（核对自 `lh32m0g3x_flash.h`）

```c
#define FLASH_UNLOCK_KEY                0x789A0123u
#define FLASH_LOCK_KEY                  0x8765FEDCu
#define FLASH_CMD_PAGE_ERASE            1u
#define FLASH_CMD_USER_SPACE_ERASE      16u
#define FLASH_PAGE_SIZE                 0x1000u       /* 4096 字节 */
#define FLASH_PAGE_MASK                 0xFFFFF000u
#define FLASH_START_ADDRESS             0x08000000u
#define FLASH_END_ADDRESS               0x0801DFFFu   /* 120KB 末字节地址 */

/* 页起始地址枚举：FLASH_PAGE_0 (0x08000000u) ~ FLASH_PAGE_29 (0x0801D000u)，步长 0x1000u */
typedef enum { FLASH_PAGE_0 = 0x8000000u, /* ... */ FLASH_PAGE_29 = 0x801D000u } FLASH_PAGE_t;
```

| 状态标志枚举（`FLASH_FLAG_t`） | 对应寄存器位（`pFLASH->STAT`） | 含义与清除方式 |
| :--- | :--- | :--- |
| `FLASH_FLAG_CMDBUSY` | `FLASH_STAT_CMDBUSY_Msk` (`0x10`) | 擦除等命令正忙 |
| `FLASH_FLAG_PGBUSY` | `FLASH_STAT_PGBUSY_Msk` (`0x20`) | 编程正忙 |
| `FLASH_FLAG_CMDDONE` | `FLASH_STAT_CMDDONE_Msk` (`0x40`) | 擦除命令完成（**读清**） |
| `FLASH_FLAG_PGDONE` | `FLASH_STAT_PGDONE_Msk` (`0x80`) | 单字编程完成（**读清**） |
| `FLASH_FLAG_ERASEERROR` | `FLASH_STAT_WR_ERASE_ERROR_Msk` (`0x100`) | 写入/擦除受保护区域错误（**读清**） |
| **`FALSH_FLAG_VERIFYERROR`** | `FLASH_STAT_UPLD_VERIFYERR_Msk` (`0x800`) | 复位后 INFO 签名检查失败（**注意 SDK 原始拼写为 `FALSH`！**） |

### 3.2 有效函数与内联宏清单

```c
/* 编程使能控制宏（单字编程前开、编程后必关） */
#define __LHL_FLASH_PROGRAM_ENABLE()    SET_BIT(pFLASH->CTRL, FLASH_CTRL_PROGRAM_EN_Msk)
#define __LHL_FLASH_PROGRAM_DISABLE()   CLEAR_BIT(pFLASH->CTRL, FLASH_CTRL_PROGRAM_EN_Msk)

/* 擦除（内部自动关全局中断、解锁/上锁） */
LHL_StatusTypeDef LHL_FLASH_Erase(FLASH_PAGE_t StartPage, FLASH_PAGE_t EndPage, uint32_t Timeout);
LHL_StatusTypeDef LHL_FLASH_MassErase(uint32_t Timeout); /* 极高危！仅限 SRAM 运行的 IAP/Bootloader */

/* 编程（注意下方慎用警告） */
LHL_StatusTypeDef LHL_FLASH_Program(uint32_t Address, uint32_t* Data, uint16_t Size, uint32_t Timeout);
void              LHL_FLASH_ProgramWord(uint32_t Address, uint32_t Data); /* 无锁/无 PROGRAM_EN/无超时，须外层包裹 */

/* 查询与加解锁 */
FlagStatus        LHL_FLASH_GetFlag(FLASH_FLAG_t Flag);
FLASH_PAGE_t      LHL_FLASH_GetPage(uint32_t FlashAddress);
LHL_StatusTypeDef LHL_FLASH_WaitForLastOperation(uint32_t Timeout);
void              LHL_FLASH_Unlock(void);
void              LHL_FLASH_Lock(void);
```

> **禁用/高危符号警告**：
> 1. **慎用 `LHL_FLASH_Program()`**：`lh32m0g3x_flash.c:132-137` 在 `while (LHL_FLASH_GetFlag(FLASH_FLAG_PGDONE) != SET)` 循环体内无条件清除了 `PROGRAM_EN` 并恢复全局中断，**多字写入（`Size > 1`）存在严重缺陷**！请改用 §5.2 提供的安全封装 `FLASH_ProgramWords_Safe()`。
> 2. **拼写陷阱**：标志枚举为 **`FALSH_FLAG_VERIFYERROR`**（非 `FLASH_FLAG_VERIFYERROR`）；中断向量 15 的函数名为 **`QSPI_IRQHandlern`**（非 `FLASH_IRQHandler`）。
> 3. **严禁在 Flash 运行态调用 `LHL_FLASH_MassErase()`**：会擦除自身全部指令导致立刻死机。

---

## 4. 标准初始化流水线

```text
1. 在链接脚本/工程配置中为参数区预留独立高地址页（如 Page 29: 0x0801D000~0x0801DFFF，将 IROM1 缩至 116KB）
2. RCC_APB1PeriphClockCmd(RCC_APB1ENR_FLASHEN_Msk, ENABLE)   // 确保 FLASH 控制器寄存器时钟已开
3. 喂狗（如开启了 IWDG）+ 校验目标地址范围与 4 字节对齐
4. LHL_FLASH_Erase(StartPage, EndPage, LHL_LNG_TIMEOUT)       // 写前必先按页擦除（内部关中断）
5. 使用安全字编程函数（关中断 -> __LHL_FLASH_PROGRAM_ENABLE() -> 逐字写并等 PGDONE -> __LHL_FLASH_PROGRAM_DISABLE() -> 恢复中断）
6. 通过 volatile uint32_t* 指针直接回读并校验（推荐配合 CRC32 校验完整性）
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：单页擦除 + 安全多字写入 + 回读校验（规避 `LHL_FLASH_Program` 源码 Bug）

```c
/* 安全多字编程：修复 SDK LHL_FLASH_Program 在等待 PGDONE 循环中提前关 PROGRAM_EN 与开中断的 Bug，
 * 同时修复末字边界 > FLASH_END_ADDRESS 差 1 错误，并增加 4 字节对齐检查 */
LHL_StatusTypeDef FLASH_ProgramWords_Safe(uint32_t addr, const uint32_t *data, uint16_t wordCount, uint32_t timeout)
{
    uint32_t primask;

    if ((data == NULL) || (wordCount == 0U)) { return LHL_ERROR; }
    if ((addr & 0x3U) != 0U)                 { return LHL_ERROR; } /* 强制 4 字节对齐 */
    if (addr < FLASH_START_ADDRESS)          { return LHL_ERROR; }
    if ((addr + ((uint32_t)wordCount * 4U)) > (FLASH_END_ADDRESS + 1U)) { return LHL_ERROR; }

    RCC_APB1PeriphClockCmd(RCC_APB1ENR_FLASHEN_Msk, ENABLE);
    if (LHL_FLASH_WaitForLastOperation(timeout) != LHL_OK) { return LHL_BUSY; }

    primask = __get_PRIMASK();
    __disable_irq();

    __LHL_FLASH_PROGRAM_ENABLE();
    for (uint16_t i = 0; i < wordCount; i++)
    {
        uint32_t cnt = timeout;
        *(__RW uint32_t *)(addr + ((uint32_t)i * 4U)) = data[i];
        __LHL_DSB
        __LHL_ISB

        while (LHL_FLASH_GetFlag(FLASH_FLAG_PGDONE) != SET)
        {
            if ((cnt--) == 0U)
            {
                __LHL_FLASH_PROGRAM_DISABLE();
                __set_PRIMASK(primask);
                return LHL_ERROR;
            }
        }
    }
    __LHL_FLASH_PROGRAM_DISABLE();
    __set_PRIMASK(primask);

    /* 回读校验 */
    for (uint16_t i = 0; i < wordCount; i++)
    {
        if (*(__RO uint32_t *)(addr + ((uint32_t)i * 4U)) != data[i])
        {
            return LHL_ERROR;
        }
    }
    return LHL_OK;
}

/* 使用示例：保存配置结构体到 Page 29（0x0801D000） */
LHL_StatusTypeDef FLASH_SaveConfigPage29(const uint32_t *words, uint16_t wordCount)
{
    RCC_APB1PeriphClockCmd(RCC_APB1ENR_FLASHEN_Msk, ENABLE);

    if (LHL_FLASH_Erase(FLASH_PAGE_29, FLASH_PAGE_29, LHL_LNG_TIMEOUT) != LHL_OK)
    {
        return LHL_ERROR;
    }
    return FLASH_ProgramWords_Safe(FLASH_PAGE_29, words, wordCount, LHL_LNG_TIMEOUT);
}
```

### 5.2：配置用户空间写保护与错误标志检测

```c
/* 使能指定 block (0~31) 的写保护：对应位清 0 保护，置 1 允许写（复位默认 0xFFFFFFFF 全不保护） */
void FLASH_SetBlockWriteProtect(uint32_t protectMaskZeroToProtect)
{
    RCC_APB1PeriphClockCmd(RCC_APB1ENR_FLASHEN_Msk, ENABLE);
    LHL_FLASH_Unlock();
    pFLASH->USER_WR_PROT = protectMaskZeroToProtect;
    LHL_FLASH_Lock();
}

/* 检查是否发生误写/误擦受保护区错误（读 STAT 自动清标志） */
bool FLASH_CheckAndClearWriteProtectError(void)
{
    return (LHL_FLASH_GetFlag(FLASH_FLAG_ERASEERROR) == SET);
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接/协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **FLASH + EEPROM** | `EEPROM` | 虚拟 EEPROM 底层完全基于 2 个 4KB Flash 页（如 `FLASH_PAGE_28` + `FLASH_PAGE_29`）实现 | 虚拟 EEPROM 所用双页禁止再被应用层直接调用 `LHL_FLASH_Erase` |
| **FLASH + CRC32** | `CRC` | 对参数页或 IAP 固件区按 Word 流直接喂给 `LHL_CRC32_Calculate((uint32_t*)pageAddr, wordCnt)` 做掉电完整性校验 | 参数区末尾预留 1 个 Word 存魔数 + 1 个 Word 存 CRC32 |
| **FLASH + PWR** | `PWR` | `LHL_PWR_SetPowerMode()` 会开启 `RCC_APB1ENR_FLASHEN_Msk` 并操作 `FLASH_CTRL_DEEP_SLEEP_AUTO_Msk` | DeepSleep/Shutdown 下 Flash 自动断电省电，唤醒自动恢复 |
| **FLASH + IAP/UART** | `UART` / `SPI` | Bootloader（放低页 `Page 0~N`）接收固件分包后按页擦写 App 区（高页），校验通过后跳转 | 擦写期间关闭全局中断，串口协议需支持“分包应答/流控”，防止擦页期间丢失后续串口字节 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **致命 Bug — `LHL_FLASH_Program()` 轮询循环误关 `PROGRAM_EN` 与提前开中断**：`lh32m0g3x_flash.c:132-137` 原文如下：
   ```c
   while (LHL_FLASH_GetFlag(FLASH_FLAG_PGDONE) != SET)
   {
       pFLASH->CTRL &= ~FLASH_CTRL_PROGRAM_EN_Msk; // <-- 误写在 if 外部！
       __set_PRIMASK(primask_bit);                 // <-- 误写在 if 外部！
       if ((Timeout--) == 0) return LHL_ERROR;
   }
   ```
   只要单字编程未在第一次检查时就立即完成，就会提前清除 `PROGRAM_EN` 并打开中断，导致多字写入第 2 字起编程失效或被中断打断。**务必改用 §5.1 的 `FLASH_ProgramWords_Safe()`**。
2. **末 4 字节边界检查差 1 Bug**：`LHL_FLASH_Program()` 第 107 行写 `if ((Address + Size * sizeof(Data)) > FLASH_END_ADDRESS)`，由于 `FLASH_END_ADDRESS = 0x0801DFFFu`，写最后一字 `0x0801DFFC`（`+4 = 0x0801E000`）会被误拒返回 `LHL_ERROR`。
3. **非 4 字节对齐写直接 HardFault**：驱动未做 `Address & 0x3` 校验，强制把 `uint8_t*` 转 `uint32_t*` 传参或写非对齐地址会立刻触发异常。
4. **`LHL_FLASH_GetFlag()` 读清副作用**：硬件 `STAT` 寄存器的 `CMDDONE`、`PGDONE`、`WR_ERASE_ERROR` 均为**读清**（Read-to-Clear），读一次 `pFLASH->STAT` 会同时清除已置位的相关标志，不要分多次调用 `LHL_FLASH_GetFlag()` 检查同一轮操作的多个读清标志（应一次性读取 `uint32_t st = pFLASH->STAT;` 后按位判断）。
5. **中断向量拼写异常**：`FLASH_IRQn` (15) 在 `startup_lh32m0g3x.s` 中的 Handler 名字是 **`QSPI_IRQHandlern`**（拼写多了一个 `n`），若自己写 `FLASH_IRQHandler()` 永远不会进入。
6. **`LHL_FLASH_Erase()` 多页超时递减不重置 & 下界未校验**：传入多页擦除时 `Timeout` 在所有页之间共享递减（建议传 `LHL_LNG_TIMEOUT` 或 `LHL_MAX_TIMEOUT`）；且未检查 `StartPage < FLASH_PAGE_0`。
7. **`LHL_FLASH_ProgramWord()` 无任何保护**：不设 `PROGRAM_EN`、不关中断、死等 `PGDONE`（无超时），切勿裸调。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `FLASH` | 串口接收 20 字节 → 擦除 Page 29 → 编程 → 回读 | 官方基础擦写流程（量产请将 `LHL_FLASH_Program` 替换为 §5.1 安全版） |
| `EEPROM` | 双页 Flash 模拟掉电安全参数存储 | 频繁改写参数时的推荐上层架构 |
