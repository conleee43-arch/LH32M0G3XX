# MCAL / MACL 驱动参考（硬件数学计算加速单元与 `qfplib-m0-full` 协同）

> **说明**：覆盖 `lh32m0g3x_mcal.h/.c`、`pMACL` 寄存器架构（地址编码触发的 32-bit 整数/Q-format 定点乘加、平方、除法）、中断 `MACL_IRQn (30)`，说明其与仓库内置 `qfplib-m0-full.h/.a` 轻量浮点库的分工；同时列出 SDK 现成 `lh32m0g3x_mcal.c` 存在的**缺时钟使能、缺 `volatile`、无返回值、以及 `lh32m0g3x.h` 双基址冲突**等问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_mcal.h`、`lib/lh32m0g3x_mcal.c`、`inc/qfplib-m0-full.h`、`lib/qfplib-m0-full.a`、`Device/LH32M0G3x/lh32m0g3x.h`、`inc/lh32m0g3x_lhl_config.h` 及全仓引用核查（`2CH3WRTD`、`High_REF3WRTD`、`CYX19` 等传感器例程）。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例与命名** | 1 个片上硬件数学加速单元：**`pMACL`**（基址 `MACL_BASE = 0x40024000`，AHB 总线）。<br>*注：驱动文件与时钟宏拼作 `MCAL`（`lh32m0g3x_mcal.h/.c`、`RCC_AHBENR_MCALEN_Msk`），外设实例与中断拼作 `MACL`（`pMACL`、`MACL_IRQn`）* |
| **硬件运算能力** | 支持 **32-bit 有符号/无符号** 的 **整数 (`INT`)** 与 **定点小数 (`Q-format`, 小数位数由 `pMACL->CFG[7:0]` `QN` 指定)** 运算，结果输出至 **64-bit 累加器 `{B1, B0}`**：<br>• **乘法 / 乘加（MAC）**：`A0*A1`、`B0*A0`、`B0*A1` 及累加版 `MULC_*`；<br>• **平方 / 平方累加**：`A0²`、`A1²`、`B0²`、`B1²` 及累加版 `SQUC_A0/A1`；<br>• **硬件除法**：32-bit / 64-bit 被除数除法（`DIV_A0/A1/B0A0/B1A0/B0A1/B1A1/BA0/BA1`） |
| **地址编码触发机制** | **无需写命令字寄存器**：在 `MACL_BASE (0x40024000)` 偏移基础上，将 **目标操作数寄存器地址** 与 **功能编码 (`MACL_MUL_*`/`SQU_*`/`DIV_*`)**、**符号位 (`SIGN`/`UNSIGN`)**、**格式位 (`INT`/`FRA`)** 按位或后发起一次 32-bit 写操作，即刻硬件触发计算 |
| **中断与状态标志** | 中断号 `MACL_IRQn` (30) → `MACL_IRQHandler`；支持 4 种标志/中断使能：`DRDYF/DIRE`（完成）、`DZF/DZIE`（除零）、`DMVF/DMVIE`（乘除溢出）、`ACVF/ACVIE`（累加溢出）；支持 `BUSY/DIV/MAC` 状态查询与 `DRE`（DMA 请求使能） |
| **与 `qfplib-m0-full` 关系** | • **MACL 是纯定点/整数硬件加速器**，**不执行** IEEE-754 `float`/`double` 浮点与 `sqrt/ln/exp/sin` 超越函数；<br>• **`qfplib-m0-full.h/.a`** 是专为 Cortex-M0 汇编优化的 IEEE-754 单/双精度软件浮点库（含四则、`sqrt`、三角、对数指数、定点↔浮点互转），体积远小于编译器默认软浮点库；<br>• **选型分工**：高频实时滤波/PID/多项式乘加/定标除法 → **优先 MACL（定点）**；低频非线性拟合（如 PT100 逆方程求根 `sqrt`、NTC Steinhart-Hart `ln`）→ **选 `qfplib-m0-full`（或查表插值）** |
| **能力边界与现状** | ① **全仓核查结论**：仓库所有工程 `.uvprojx` 均编译了 `lh32m0g3x_mcal.c` 且 `lh32m0g3x_lhl_config.h` 默认包含 `lh32m0g3x_mcal.h`，但当前所有例程（含 `2CH3WRTD`/`High_REF3WRTD`/`CYX19`）均未调用 `MACL_*` 或 `qfp_*`（RTD 例程当前采用 1051 点 `const float` 分度表 + 二分查表线性插值）；<br>② **SDK 现成函数不可直接用于生产计算**：`lh32m0g3x_mcal.c` 的 4 个乘法函数均返回 `void` 并直接 `printf`，未开时钟、未加 `volatile`、未封装除法与乘加，生产环境必须使用第 5 节自封装寄存器代码 |

---

## 2. 硬依赖与资源清单

| 资源项 | 硬件 MACL (`pMACL`) | 软件浮点库 `qfplib-m0-full` |
| :--- | :--- | :--- |
| **时钟源与使能** | AHB (`HCLK`)：**`RCC_AHBENR_MCALEN_Msk`** (`Bit 8`)<br>**注意：`lh32m0g3x_mcal.c` 未自动开启时钟，使用前必须显式调用 `RCC_AHBPeriphClockCmd(RCC_AHBENR_MCALEN_Msk, ENABLE);`！** | 无需外设时钟 |
| **寄存器基址** | **正确基址**：`MACL_BASE = 0x40024000`（`pMACL`：`A0/A1/B0/B1/CFG/CLR`）<br>*（切勿使用 `lh32m0g3x.h` 末尾过期的 `ADDR_MACL_* = 0x400234xx`！）* | — |
| **链接与头文件** | `lh32m0g3x_lhl_config.h` 已默认 `#include "lh32m0g3x_mcal.h"` | 需在代码中手动 `#include "qfplib-m0-full.h"`，并在工程链接器中手动添加 `Drivers/LHL/LH32M0G3x/lib/qfplib-m0-full.a`（**注意 GPL v2 许可声明！**） |
| **NVIC 中断** | `MACL_IRQn` (30) → `MACL_IRQHandler`（由 `pMACL->CFG` 的 `DIRE/DZIE/DMVIE/ACVIE` 使能，向 `pMACL->CLR` 写对应位清挂起） | 无 |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 地址编码宏与功能码（核对自 `lh32m0g3x_mcal.h`）

| 分类 | 精确宏 | 数值 | 说明 |
| :--- | :--- | :--- | :--- |
| **寄存器绝对地址** | `MACL_A0` / `MACL_A1` / `MACL_B0` / `MACL_B1` | `0x40024000` ~ `0x4002400C` | 32-bit 操作数/累加器寄存器 |
| | `MACL_CFR` / `MACL_CLR` | `0x40024010` / `0x40024014` | 配置状态寄存器（`pMACL->CFG`）/ 清除寄存器（`pMACL->CLR`） |
| **符号与格式配置** | `MACL_SIGN_CFG` / `MACL_UNSIGN_CFG` | `0x00000000` / `0x00000400` | 有符号 / 无符号（Addr[10]） |
| | `MACL_INT_CFG` / `MACL_FRA_CFG` | `0x00000000` / `0x00000800` | 整数 / Q-format 定点小数（Addr[11]，小数位数取 `pMACL->CFG[7:0]`） |
| **乘法 / 乘加码** | `MACL_MUL_A0A1` / `MACL_MUL_B0A0` / `MACL_MUL_B0A1` | `0x20` / `0x40` / `0x60` | 32×32 → `{B1, B0}` |
| | `MACL_MULC_A0A1B0` / `MACL_MULC_B0A0B0` / `MACL_MULC_B0A1B0` | `0x80` / `0xA0` / `0xC0` | 乘加（MAC）：结果累加到原累加器 |
| **平方 / 平方累加** | `MACL_SQU_A0` / `A1` / `B0` / `B1` | `0x300` / `0x320` / `0x340` / `0x360` | 平方 → `{B1, B0}` |
| | `MACL_SQUC_A0` / `MACL_SQUC_A1` | `0x380` / `0x3A0` | 平方累加（用于 RMS / 方差 / 能量计算） |
| **除法功能码** | `MACL_DIV_A0` / `A1` / `B0A0` / `B1A0` / `B0A1` / `B1A1` / `BA0` / `BA1` | `0x100` ~ `0x1E0` (步长 `0x20`) | 32-bit 与 64-bit(`BA0`/`BA1`) 硬件除法 |

### 3.2 `pMACL->CFG` 与 `pMACL->CLR` 关键位域（核对自 `Device/LH32M0G3x/lh32m0g3x.h`）

| 寄存器 | 精确位掩码宏 | 含义 |
| :--- | :--- | :--- |
| **`pMACL->CFG`** | `MACL_CFS_QN_Msk` (`0xFF`) | Q-format 定点小数位数 `QN`（仅 `MACL_FRA_CFG` 生效） |
| | `MACL_CFS_ACVF_Msk` / `DMVF_Msk` / `DZF_Msk` / `DRDYF_Msk` | 加法溢出 / 乘除溢出 / 除零 / 计算完成标志位 |
| | `MACL_CFS_ACVIE_Msk` / `DMVIE_Msk` / `DZIE_Msk` / `DIRE_Msk` | 上述 4 个事件对应的 `MACL_IRQn` 中断使能位 |
| | `MACL_CFS_DRE_Msk` (`0x01000000`) | DMA 请求使能位（空闲时可触发 DMA 取结果并装载新指令） |
| | `MACL_CFS_BUSY_Msk` (`0x80000000`) / `DIV_Msk` / `MAC_Msk` | 硬件忙状态与当前/上次运算类型指示（**除法必等 `BUSY == 0`！**） |
| **`pMACL->CLR`** | `MACL_CLR_CA0_Msk` / `CA1` / `CB0` / `CB1` (`0x100`~`0x800`) | 写 1 清除 `A0`/`A1`/`B0`/`B1` 寄存器 |
| | `MACL_CLR_CACVF_Msk` / `CDMVF` / `CDZF` / `CDRDYF` (`0x10000`~`0x80000`) | 写 1 清除 `CFG` 中对应状态与中断挂起标志 |

### 3.3 SDK 原始函数与 `qfplib-m0-full.h` 核心符号

```c
/* lh32m0g3x_mcal.h 原始声明（注意下方禁用/慎用警告！） */
void MACL_Reset(void);
void MACL_simula0a1(register int32_t a0, register int32_t a1);   /* 仅打印不返回值，勿用于业务！ */
void MACL_uimula0a1(register uint32_t a0, register uint32_t a1); /* 仅打印不返回值，勿用于业务！ */
void MACL_sfmula0a1(register int32_t a0, register int32_t a1);   /* 仅打印且硬编码 Q16，勿用于业务！ */
void MACL_ufmula0a1(register uint32_t a0, register uint32_t a1); /* 仅打印且硬编码 Q16，勿用于业务！ */

/* qfplib-m0-full.h 常用加速函数（需手动链接 qfplib-m0-full.a） */
float  qfp_fadd(float x, float y);     float  qfp_fsub(float x, float y);
float  qfp_fmul(float x, float y);     float  qfp_fdiv(float x, float y);
float  qfp_fsqrt(float x);             float  qfp_fexp(float x);
float  qfp_fln(float x);               float  qfp_fsin(float x);
float  qfp_fcos(float x);              float  qfp_fatan2(float y, float x);
i32    qfp_float2fix(float x, int f);  float  qfp_fix2float(i32 x, int f); /* Q-format 与 float 互转 */
/* 另有全套双精度 qfp_dadd/dsub/dmul/ddiv/dsqrt/dcos/dsin/dtan/datan2/dexp/dln/dcmp 及 int64 转换 */
```

> **禁用/慎用符号警告**：
> 1. **禁止使用 `lh32m0g3x.h:6710-6715` 的 `ADDR_MACL_a0` ~ `ADDR_MACL_CLR` (`0x400234xx`)**：与 `MACL_BASE (0x40024000)` 冲突，为过期错误地址宏！
> 2. **生产代码禁用 `MACL_simula0a1` / `MACL_uimula0a1` / `MACL_sfmula0a1` / `MACL_ufmula0a1`**：它们是 `void` 返回、内置阻塞 `printf`、未开时钟、指针未加 `volatile` 的调试演示函数；请改用第 5 节的 `volatile` 安全返回值封装。

---

## 4. 标准初始化流水线

```text
1. RCC_AHBPeriphClockCmd(RCC_AHBENR_MCALEN_Msk, ENABLE)        // 必须手动开启 MACL 时钟！
2. pMACL->CFG = 0U; pMACL->CLR = 0x000F0F00U;                  // 清零配置、累加器与全部历史状态标志
3. 若使用 Q-format 定点运算：写 pMACL->CFG = (qn & MACL_CFS_QN_Msk)
4. 若启用异步中断（如除零/溢出保护或耗时除法完成通知）：
   └─ pMACL->CFG |= (MACL_CFS_DZIE_Msk | MACL_CFS_DMVIE_Msk [| MACL_CFS_DIRE_Msk])
      -> NVIC_SetPriority(MACL_IRQn, 2) -> NVIC_EnableIRQ(MACL_IRQn)
5. 写入首个操作数（如 pMACL->A0），再向“地址 | 功能码 | 符号 | 格式”写触发操作数
6. 轮询 while (pMACL->CFG & MACL_CFS_BUSY_Msk);（除法必等）-> 读取 pMACL->B1 / pMACL->B0 组合结果
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：MACL 安全初始化 + 有符号 32×32→64 乘法与 Q16 定点乘法（带 `volatile` 与返回值）

```c
void MACL_Init_Safe(uint8_t qFracBits, bool enableErrIrq)
{
    RCC_AHBPeriphClockCmd(RCC_AHBENR_MCALEN_Msk, ENABLE);

    pMACL->CFG = (uint32_t)qFracBits & MACL_CFS_QN_Msk;
    pMACL->CLR = 0x000F0F00U; /* 清 A0/A1/B0/B1 与 ACVF/DMVF/DZF/DRDYF */

    if (enableErrIrq)
    {
        pMACL->CFG |= (MACL_CFS_DZIE_Msk | MACL_CFS_DMVIE_Msk | MACL_CFS_ACVIE_Msk);
        NVIC_SetPriority(MACL_IRQn, 2);
        NVIC_EnableIRQ(MACL_IRQn);
    }
}

/* 有符号 32x32 -> 64-bit 硬件整数乘法 */
int64_t MACL_MulS32(int32_t a0, int32_t a1)
{
    uint32_t b0, b1;
    *(__RW uint32_t *)(MACL_A0) = (uint32_t)a0;
    *(__RW uint32_t *)(MACL_A1 | MACL_MUL_A0A1 | MACL_SIGN_CFG | MACL_INT_CFG) = (uint32_t)a1;
    while (pMACL->CFG & MACL_CFS_BUSY_Msk) { }

    b1 = pMACL->B1;
    b0 = pMACL->B0;
    return (int64_t)(((uint64_t)b1 << 32) | b0);
}

/* Q16.16 定点有符号乘法（前提：MACL_Init_Safe(16, ...) 已设 QN=16） */
int32_t MACL_MulQ16(int32_t a0_q16, int32_t a1_q16)
{
    *(__RW uint32_t *)(MACL_A0) = (uint32_t)a0_q16;
    *(__RW uint32_t *)(MACL_A1 | MACL_MUL_A0A1 | MACL_SIGN_CFG | MACL_FRA_CFG) = (uint32_t)a1_q16;
    while (pMACL->CFG & MACL_CFS_BUSY_Msk) { }

    return (int32_t)pMACL->B0;
}
```

### 5.2：硬件乘加 MAC（FIR 滤波 / RTD 电阻多项式霍纳补偿）

```c
/* 计算 sum(x[i] * coeff[i])（有符号 32-bit 定点/整数向量点积，适用于 FIR 滤波或传感器加权校准） */
int64_t MACL_DotProductS32(const int32_t *x, const int32_t *coeff, uint16_t len)
{
    uint32_t b0, b1;

    pMACL->CLR = MACL_CLR_CB0_Msk | MACL_CLR_CB1_Msk | MACL_CLR_CACVF_Msk | MACL_CLR_CDMVF_Msk;

    for (uint16_t i = 0; i < len; i++)
    {
        *(__RW uint32_t *)(MACL_A0) = (uint32_t)x[i];
        /* MACL_MULC_A0A1B0：A0 * A1 累加到 {B1, B0} */
        *(__RW uint32_t *)(MACL_A1 | MACL_MULC_A0A1B0 | MACL_SIGN_CFG | MACL_INT_CFG) = (uint32_t)coeff[i];
    }
    while (pMACL->CFG & MACL_CFS_BUSY_Msk) { }

    b1 = pMACL->B1;
    b0 = pMACL->B0;
    return (int64_t)(((uint64_t)b1 << 32) | b0);
}
```

### 5.3：硬件除法与 `MACL_IRQHandler` 异常捕获（带除零检查）

```c
volatile uint32_t g_maclErrFlags = 0;

/* 有符号硬件除法：返回 quotient = numerator / denominator（除零返回 false） */
bool MACL_DivS32(int32_t numerator, int32_t denominator, int32_t *quotient)
{
    if (denominator == 0) { return false; }

    pMACL->CLR = MACL_CLR_CDZF_Msk | MACL_CLR_CDMVF_Msk | MACL_CLR_CDRDYF_Msk;
    *(__RW uint32_t *)(MACL_B0) = (uint32_t)numerator;
    *(__RW uint32_t *)(MACL_A0 | MACL_DIV_B0A0 | MACL_SIGN_CFG | MACL_INT_CFG) = (uint32_t)denominator;

    while (pMACL->CFG & MACL_CFS_BUSY_Msk) { }

    if (pMACL->CFG & (MACL_CFS_DZF_Msk | MACL_CFS_DMVF_Msk))
    {
        pMACL->CLR = MACL_CLR_CDZF_Msk | MACL_CLR_CDMVF_Msk;
        return false;
    }
    *quotient = (int32_t)pMACL->B0;
    return true;
}

/* 放入 lh32m0xx_it.c：捕获 MACL 除零 / 溢出 / 完成中断 */
void MACL_IRQHandler(void)
{
    uint32_t cfg = pMACL->CFG;
    uint32_t clr = 0U;

    if (cfg & MACL_CFS_DZF_Msk)   { g_maclErrFlags |= MACL_CFS_DZF_Msk;   clr |= MACL_CLR_CDZF_Msk;   }
    if (cfg & MACL_CFS_DMVF_Msk)  { g_maclErrFlags |= MACL_CFS_DMVF_Msk;  clr |= MACL_CLR_CDMVF_Msk;  }
    if (cfg & MACL_CFS_ACVF_Msk)  { g_maclErrFlags |= MACL_CFS_ACVF_Msk;  clr |= MACL_CLR_CACVF_Msk;  }
    if (cfg & MACL_CFS_DRDYF_Msk) {                                       clr |= MACL_CLR_CDRDYF_Msk; }

    pMACL->CLR = clr;
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设/库 | 协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **ADC → MACL（数字滤波/定标）** | `ADC0/1` + `DMA` | ADC DMA 采满 24-bit 码值块后，用 MACL `MACL_MULC_*` / `MACL_SQUC_*` 做 FIR 滤波、均方根 RMS、比例阻值定标（$R_{\text{RTD}} = R_{\text{ref}} \cdot \text{Code}_{\text{RTD}} / \text{Code}_{\text{ref}}$） | 24-bit 码值放大到 32-bit 符号扩展后再送入 MACL，注意防累加溢出（检查 `ACVF`） |
| **MACL + `qfplib-m0-full`** | `qfplib-m0-full.a` | 前端高采样率滤波与定标用 MACL（定点），低频温度/压力非线性解算（如 PT100 Callendar-Van Dusen 求根 `qfp_fsqrt` 或 NTC `qfp_fln`）用 `qfp_fix2float()` 转浮点后调用 `qfplib` | 需在链接器手动加入 `qfplib-m0-full.a`，商业闭源项目注意评估其 **GPL v2** 许可证 |
| **传感器补偿（RTD / 压力）** | `2CH3WRTD` / `High_REF3WRTD` / `CYX19` | 三线制 RTD 斩波校准、二阶/三阶温度多项式补偿 $T = c_0 + c_1 R + c_2 R^2 + c_3 R^3$ 可用 Q16/Q24 定点霍纳法则经 MACL 加速 | 现成 RTD 例程用 1051 点查表（占 ~4.2KB Flash）；改用 MACL 多项式可省 Flash 并降算力耗时 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **`lh32m0g3x_mcal.c` 现成函数不可直接用于生产**：
   - `MACL_simula0a1` / `MACL_uimula0a1` / `MACL_sfmula0a1` / `MACL_ufmula0a1` 全部返回 `void` 并直接调用 `printf(...)`，既不返回值又阻塞串口！
   - 内部完全**未开启 `RCC_AHBENR_MCALEN_Msk` 时钟**，直接调用读回全 0 或触发总线错误。
   - 寄存器访问未加 `volatile`（写成 `(*(uint32_t *)(MACL_A0))`），在 `-O2`/`-O3` 编译优化下会被误优化或指令重排。**请一律使用 §5 的 `volatile` 安全封装！**
2. **`lh32m0g3x.h` 存在相互矛盾的双基址宏**：第 578 行 `MACL_BASE = 0x40024000` 是正确基址（与 `lh32m0g3x_mcal.h` 一致），而第 6710~6715 行的 `ADDR_MACL_a0` ~ `ADDR_MACL_CLR` (`0x400234xx`) 是错误/遗留定义，**严禁使用 `ADDR_MACL_*`**。
3. **除法后必须等待 `MACL_CFS_BUSY_Msk == 0`**：乘法速度极快，但硬件除法需要多个时钟周期，不判 `BUSY` 直接读 `pMACL->B0` 会读到上一次运算的旧值。
4. **标志位必须写 `pMACL->CLR` 清除，且 `CFG` 的 `QN` 位会被整字覆盖**：`lh32m0g3x_mcal.c:111` 写了 `(*(uint32_t *)(MACL_CFR)) = 16;`，若之前已开了中断使能位（Bit 20~23），整字赋 `16` 会把中断使能全部清掉！修改 `QN` 必须用读-改-写 `MODIFY_REG(pMACL->CFG, MACL_CFS_QN_Msk, qn)`。
5. **非可重入硬件资源**：全芯片仅有一组 `A0/A1/B0/B1` 物理寄存器，严禁在主循环与中断（或 RTOS 多任务）之间无锁共享 MACL；并发调用必须加 `__disable_irq()` 临界区保护。
6. **`qfplib-m0-full.a` 未默认链接且采用 GPL v2**：仅 `#include "qfplib-m0-full.h"` 而不把 `Drivers/LHL/LH32M0G3x/lib/qfplib-m0-full.a` 加入工程链接器会导致 `Undefined symbol qfp_*` 报错；商用闭源固件引入前请确认 GPL v2 合规性。

### 7.2 仓库原始参考与关联例程索引

| 路径 | 状态与参考价值 |
| :--- | :--- |
| `Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_mcal.h` & `lib/lh32m0g3x_mcal.c` | MACL 地址编码功能码唯一权威定义（全仓无独立 MACL 例程，全部工程 `.uvprojx` 仅默认编译该文件） |
| `Drivers/LHL/LH32M0G3x/inc/qfplib-m0-full.h` & `lib/qfplib-m0-full.a` | Cortex-M0 汇编优化软件浮点库头文件与静态库 |
| `Example/LH32M0G3x/2CH3WRTD` / `High_REF3WRTD` / `CYX19` | 三线制 PT100 RTD 与传感器校准典型应用（当前采用标准 `float` 分度表插值，可按 §5/§6 改造引入 MACL 定点加速） |
