# DAC 驱动参考（16-bit 电压输出 / 4-20mA 电流环变送）

> **说明**：覆盖 `lh32m0g3x_dac.h/.c` 的有效 API、电压输出模式、4-20mA 电流环模式、ADC→DMA(SGA)→DAC 硬件联动及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_dac.h`、`lib/lh32m0g3x_dac.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及 `DAC_Voltage_Output`、`DAC_Current_Loop`、`ADC_DMA_Scatter_Gather`、`G314_HART` 等例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 单路 16-bit 精密 DAC：**`pDAC`**（数字控制挂 APB1，模拟前端依赖 APB2 的 `AFE`） |
| **核心工作模式** | `DAC_OUTPUT`（标准 DAC 模拟输出）、`OWI_OUTPUT`（单线通信复用）、`PWM_VOLTAGE_OUTPUT`（PWM 模拟电压）、`PWM_DIGITAL_OUTPUT`（PWM 数字输出，带 4 档驱动强度） |
| **输出类型** | ① **电压模式 (`DAC_VOLTAGE_MODE`)**：4 档量程可选 `5V` / `2.5V` / `1.2V` / `AVDD`，支持 5 档容性负载补偿（0~100pF 至 75~100nF）；<br>② **电流环模式 (`DAC_CURRENT_MODE`)**：工业 4-20mA 变送输出（全码 `0~65535` 对应 `0~24mA`，支持 `LoopN_Div` 回路负端电阻分压回读与 `Filter` 外部 HART 滤波电容） |
| **分辨率与写保护** | 16-bit 无符号码值（`0x0000 ~ 0xFFFF`）；硬件要求写 `pDAC->DATA` 时高 16 位必须携带固定钥匙 **`DAC_KEY` (`0x6E940000`)**，否则写入无效 |
| **触发方式** | `DAC_TRIGGER_SOFTWARE`（写 `DATA` 即更新输出）、`DAC_TRIGGER_HARDWARE`（外部引脚硬件触发输出） |
| **能力边界** | ① **无独立 DMA 请求源**（`DMAMUX_REQ_SRC_t` 中不存在 DAC 请求，若需 DMA 刷新 `pDAC->DATA`，需借由 `ADC`/`TIM` 触发或 DMA Scatter-Gather 链式写入）；② 无驱动级 `LHL_DAC_DeInit()` 函数（复位需直接操作 `RCC_APB1RSTR_DACRST_Msk`）；③ 电流环模式需外部环路电源（如 9V~24V）与板级跳线配合，不能仅靠 MCU 数字供电驱动环路 |

---

## 2. 硬依赖与资源清单

| 资源项 | 规格与配置说明 |
| :--- | :--- |
| **时钟源与使能** | `LHL_DAC_Init()` 自动同时使能两路外设时钟：<br>① APB2：`RCC_APB2ENR_AFEEN_Msk`（模拟前端时钟）<br>② APB1：`RCC_APB1ENR_DACEN_Msk`（DAC 数字接口时钟） |
| **引脚与硬件依赖** | 专用模拟输出引脚（DAC 输出 / LOOP / HART 滤波电容引脚），**无需也不要做数字 GPIO 初始化**；在 LH32M0G314 开发板上：<br>- 电压输出测试需短接 `JP18 P2-3`、`JP16 P2-3`、`JP14 P1-2`、`JP15 P2-3`，在 `JP25 P2-AGND` 量测；<br>- 3 线制电流环测试需短接 `JP23 P1-2`、`JP18 P1-2`、`JP24 P2-3`、`JP15 P1-2`、`JP19 P1-2`、`JP8 P1-2`，外部 9V 电源接 `J8 P1(LOOP+)` / `P2(LOOP-)` |
| **DMA 目标寄存器** | `(uint32_t)(&pDAC->DATA)`（32-bit 写入，`DMA_DATA_WIDTH_4B`，内存源值高 16 位必须预置 `DAC_KEY = 0x6E940000`） |
| **ADC 内部回读通道** | ADC1 内置专用监控通道：`ADC1_AINP_DACP` / `ADC1_AINM_DACN`（DAC 内部回读）、`ADC1_AINP_LOOPP` / `ADC1_AINM_LOOPN`（电流环回读，配合 `LoopN_Div = ENABLE`） |
| **NVIC 中断** | 无独立 DAC NVIC 中断 |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 写保护宏与枚举类型

| 类型 | 精确宏 / 枚举值 | 含义说明 |
| :--- | :--- | :--- |
| **写钥匙宏** | `DAC_KEY` (`0x6E940000`) | 写 `pDAC->DATA` 时高 16 位必须固定的校验钥匙 |
| **`DAC_OUT_MODE_t`** | `DAC_OUTPUT` (`0u`) | 标准 DAC 模拟输出模式 |
| | `OWI_OUTPUT` (`1u`) | OWI 单线通信输出模式 |
| | `PWM_VOLTAGE_OUTPUT` (`2u`) | PWM 电压输出模式 |
| | `PWM_DIGITAL_OUTPUT` (`6u`) | PWM 数字输出模式（仅此模式下 `PWM_Drive_Strength` 生效） |
| **`DAC_MODE_t`** | `DAC_VOLTAGE_MODE` (`0u`) | 电压输出模式 |
| | `DAC_CURRENT_MODE` (`1u`) | 电流输出模式（4-20mA 电流环） |
| **`DAC_VOLTAGE_RANGE_t`** | `DAC_VOLTAGE_RANGE_5V` (`0u`) | 电压满量程 5.0V |
| | `DAC_VOLTAGE_RANGE_2P5V` (`1u`) | 电压满量程 2.5V |
| | `DAC_VOLTAGE_RANGE_1P2V` (`2u`) | 电压满量程 1.2V |
| | `DAC_VOLTAGE_RANGE_AVDD` (`3u`) | 电压满量程 AVDD |
| **`DAC_CLOAD_CAPABILITY_t`** | `DAC_CLOAD_0_to_100pF` (`0u`) | 容性负载 0 ~ 100pF（未置 `CLOAD_100NF_EN`） |
| | `DAC_CLOAD_0_to_25nF` (`4u`) | 容性负载 0 ~ 25nF（枚举值已含 `CLOAD_100NF_EN` 位） |
| | `DAC_CLOAD_25_to_50nF` (`5u`) | 容性负载 25 ~ 50nF |
| | `DAC_CLOAD_50_to_75nF` (`6u`) | 容性负载 50 ~ 75nF |
| | `DAC_CLOAD_75_to_100nF` (`7u`) | 容性负载 75 ~ 100nF |
| **`DAC_TRIGGER_t`** | `DAC_TRIGGER_SOFTWARE` (`0u`) | 软件触发（写 `DATA` 立即生效） |
| | `DAC_TRIGGER_HARDWARE` (`1u`) | 外部引脚硬件触发 |
| **`DAC_PWM_DRIVE_STRENGTH_t`** | `DAC_DRV_STR_WEAKEST` (`0u`) / `DAC_DRV_STR_WEAK` (`1u`) / `DAC_DRV_STR_STRONG` (`2u`) / `DAC_DRV_STR_STRONGEST` (`3u`) | 数字输出模式驱动强度（最弱→最强） |

### 3.2 初始化结构体

```c
typedef struct {
    DAC_OUT_MODE_t           Output_Mode;        /* DAC 使用模式 */
    DAC_MODE_t               DAC_Mode;           /* 电压模式 / 电流模式 */
    DAC_VOLTAGE_RANGE_t      DAC_Voltage_Range;  /* 电压输出量程（电流模式下忽略） */
    DAC_CLOAD_CAPABILITY_t   CLoad_Capability;   /* 电压输出容性负载档位（电流模式下忽略） */
    FunctionalState          LoopN_Div;          /* LOOPN 电阻分压使能（仅电流模式有效） */
    FunctionalState          Filter;             /* DAC 输出滤波使能（HART 外接电容） */
    DAC_TRIGGER_t            Trigger;            /* 软件 / 硬件引脚触发 */
    DAC_PWM_DRIVE_STRENGTH_t PWM_Drive_Strength; /* 仅 PWM_DIGITAL_OUTPUT 有效 */
} DAC_InitTypeDef;
```

### 3.3 有效函数清单

```c
LHL_StatusTypeDef LHL_DAC_Init(DAC_InitTypeDef *DAC_Init); /* 自动开 AFE/DAC 时钟、关 DAC 并写 CTRL */
void              LHL_DAC_Start(void);                     /* 置位 CTRL.DAC_EN 启动输出 */
void              LHL_DAC_Stop(void);                      /* 清零 CTRL.DAC_EN 停用输出，保留其余配置 */
void              LHL_DAC_SetData(uint16_t data);          /* 自动拼接 DAC_KEY | data 写入 pDAC->DATA */
void              LHL_DAC_SetRange(DAC_VOLTAGE_RANGE_t range); /* 动态切换电压输出量程 */
```

> **禁用符号警告**：`lh32m0g3x_dac.h` 中声明的 5 个函数在 `.c` 中全部已实现，无断链符号；但驱动库**未提供** `LHL_DAC_DeInit()` 或 `LHL_DAC_GetData()`，切勿编造调用。

---

## 4. 标准初始化流水线

```text
1. SystemClock_Config()                        // 确保 APB1/APB2 时钟稳定
2. 完整填充 DAC_InitTypeDef 所有字段           // 避免未初始化栈垃圾值被直接移位写进 CTRL
3. LHL_DAC_Init(&dacInit)                      // 自动开启 AFEEN + DACEN，关闭 DAC_EN 后整体重写 CTRL
4. 按需求预写初始码值（可选，防上电阶跃）      // LHL_DAC_SetData(initCode)
5. LHL_DAC_Start()                             // 使能 DAC_EN，输出生效
6. 运行期更新：
   ├─ [软件更新] LHL_DAC_SetData(code)         // 自动携带 DAC_KEY (0x6E940000)
   ├─ [动态切量程] LHL_DAC_SetRange(range)     // 仅电压模式使用
   └─ [DMA 更新] 预置缓冲高 16 位为 DAC_KEY -> DMA 4B 写 &pDAC->DATA
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：精密电压输出模式（0 ~ 2.5V，支持按电压 mV 设置）

```c
void DAC_Voltage_Config(DAC_VOLTAGE_RANGE_t range)
{
    DAC_InitTypeDef DAC_InitStructure;

    DAC_InitStructure.Output_Mode        = DAC_OUTPUT;
    DAC_InitStructure.DAC_Mode           = DAC_VOLTAGE_MODE;
    DAC_InitStructure.DAC_Voltage_Range  = range;                 /* 如 DAC_VOLTAGE_RANGE_2P5V */
    DAC_InitStructure.CLoad_Capability   = DAC_CLOAD_0_to_25nF;   /* 按实际负载电容选档 */
    DAC_InitStructure.LoopN_Div          = DISABLE;
    DAC_InitStructure.Filter             = DISABLE;
    DAC_InitStructure.Trigger            = DAC_TRIGGER_SOFTWARE;
    DAC_InitStructure.PWM_Drive_Strength = DAC_DRV_STR_WEAKEST;

    LHL_DAC_Init(&DAC_InitStructure);
    LHL_DAC_SetData(0U);
    LHL_DAC_Start();
}

/* 按目标电压(mV)与当前满量程(mV)换算并输出 16-bit DAC 码值 */
void DAC_SetVoltage_mV(float target_mv, float full_scale_mv)
{
    float code_f;
    uint16_t code;

    if (target_mv <= 0.0f)
    {
        code = 0U;
    }
    else if (target_mv >= full_scale_mv)
    {
        code = 0xFFFFU;
    }
    else
    {
        code_f = (target_mv / full_scale_mv) * 65535.0f + 0.5f;
        code   = (uint16_t)code_f;
    }
    LHL_DAC_SetData(code);
}
```

### 5.2：工业 4-20mA 电流环模式（支持 HART 滤波与 LoopN 回读选配）

```c
/* 满量程电流(mA) 取决于硬件采样电阻，LH32M0G314 开发板默认约 24.0mA */
#define DAC_LOOP_FULL_SCALE_MA  24.0f

void DAC_CurrentLoop_Config(FunctionalState hartFilter, FunctionalState loopNDiv)
{
    DAC_InitTypeDef DAC_InitStructure;

    DAC_InitStructure.Output_Mode        = DAC_OUTPUT;
    DAC_InitStructure.DAC_Mode           = DAC_CURRENT_MODE;
    DAC_InitStructure.DAC_Voltage_Range  = DAC_VOLTAGE_RANGE_5V;  /* 电流模式忽略，填确定值防脏数据 */
    DAC_InitStructure.CLoad_Capability   = DAC_CLOAD_0_to_100pF;  /* 电流模式忽略 */
    DAC_InitStructure.LoopN_Div          = loopNDiv;              /* 需 ADC1 回读 LOOPN 时置 ENABLE */
    DAC_InitStructure.Filter             = hartFilter;            /* 接外部 HART 电容时置 ENABLE */
    DAC_InitStructure.Trigger            = DAC_TRIGGER_SOFTWARE;
    DAC_InitStructure.PWM_Drive_Strength = DAC_DRV_STR_WEAKEST;

    LHL_DAC_Init(&DAC_InitStructure);
    /* 上电预置 4.0mA 静态环路电流，避免输出 0mA 触发上位机断线报警 */
    LHL_DAC_SetData((uint16_t)((4.0f / DAC_LOOP_FULL_SCALE_MA) * 65535.0f + 0.5f));
    LHL_DAC_Start();
}

/* 设置环路输出电流（建议限制在 3.6mA ~ 22.0mA，具体按工艺要求裁剪） */
void DAC_SetCurrent_mA(float target_ma)
{
    uint16_t code;

    if (target_ma <= 0.0f)
    {
        code = 0U;
    }
    else if (target_ma >= DAC_LOOP_FULL_SCALE_MA)
    {
        code = 0xFFFFU;
    }
    else
    {
        code = (uint16_t)((target_ma / DAC_LOOP_FULL_SCALE_MA) * 65535.0f + 0.5f);
    }
    LHL_DAC_SetData(code);
}
```

### 5.3：DMA 刷新 DAC 缓冲约定（用于 ADC/TIM → DMA → DAC 零 CPU 联动）

```c
/* 供 DMA 写向 pDAC->DATA 的 32-bit 镜像变量：高 16 位必须永久保留 DAC_KEY */
__RW uint32_t g_dacDmaWord = DAC_KEY; /* 0x6E940000 */

/* 若由 CPU 更新低 16 位：*/
static inline void DAC_UpdateDmaShadow(uint16_t code)
{
    g_dacDmaWord = (DAC_KEY | (uint32_t)code);
}
/* 若由 DMA TCD 裁剪 24-bit ADC 结果的高 16 位直接写入 g_dacDmaWord 低 16 位：
 *   TCD.Direction    = DMA_MEMORY_TO_MEMORY;
 *   TCD.Src_Address  = (uint32_t)(&g_adcRawWord) + 1U;  // 跳过最低 8-bit，取 bit[23:8]
 *   TCD.Dest_Address = (uint32_t)(&g_dacDmaWord);       // 小端序下仅覆写低 2 字节，高 2 字节保持 0x6E94
 *   TCD.Data_Width   = DMA_DATA_WIDTH_1B;
 *   TCD.Data_Size    = 2;
 * 随后下一个 TCD 以 DMA_DATA_WIDTH_4B 将 g_dacDmaWord 整字写到 (uint32_t)(&pDAC->DATA)。
 */
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接 / 协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **ADC → DMA(SGA) → DAC** | `ADC0` + `DMAMUX` + `DMA` | `ADC0` 转换完成触发 `DMA_CHANNEL_0` 执行 3 个 Scatter-Gather TCD：① 读 `pADC->ADC_DATA_0`→内存；② 拷贝 bit[23:8] 到 `DACBuffer` 低 16 位；③ 4B 写 `DACBuffer`（高 16 位固定 `0x6E94`）→ `pDAC->DATA` | `ADC` 必须配 **`ADC_CODE_UNIPOLAR`**（否则负数补码高位为 1 会导致 DAC 满偏跳变）；`DACBuffer` 初始化前必须先赋 `DAC_KEY` |
| **DAC → ADC1 回读自检** | `ADC1` | 将 `ADC1` 输入通道切至 `ADC1_AINP_DACP` / `ADC1_AINM_DACN` 或 `ADC1_AINP_LOOPP` / `ADC1_AINM_LOOPN` 回读实际输出 | 仅 **`ADC_1`** 具备内部 DAC/LOOP 通道，**`ADC_0` 不可选**；回读 LOOPN 时按需使能 `DAC_Init.LoopN_Div` |
| **DAC + 电流环 + RTD/传感器** | `ADC0/1` + `EEPROM`/`FLASH` | 采集温度/压力后，按标定后的两点线性系数（4mA 零点码值、20mA 满度码值，存于 EEPROM/Flash）换算并调用 `LHL_DAC_SetData()` | 量产变送器切勿硬编码理论 `24mA`，必须做 4mA / 20mA 两点校准以消除采样电阻和基准温漂误差 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **未初始化结构体字段直接污染 `pDAC->CTRL`**：`LHL_DAC_Init()`（`lh32m0g3x_dac.c:41-48`）将所有 8 个结构体成员无掩码直接左移按位或后**整字覆写** `pDAC->CTRL`。若结构体定义在栈上且漏填 `LoopN_Div`、`Filter`、`CLoad_Capability` 等字段，随机栈值会篡改其他控制位！使用前务必全字段显式赋值或 `memset(&dacInit, 0, sizeof(dacInit))`。
2. **`LHL_DAC_Init()` 会原地修改入参结构体**：源码第 32-39 行在非 `PWM_DIGITAL_OUTPUT` 时会改写 `DAC_Init->PWM_Drive_Strength = DAC_DRV_STR_WEAKEST`，在非 `DAC_CURRENT_MODE` 时会改写 `DAC_Init->LoopN_Div = DISABLE`。因此不能向 `LHL_DAC_Init()` 传入 `const` 或位于 Flash 的只读结构体指针。
3. **写 `pDAC->DATA` 必须带 `DAC_KEY` (`0x6E940000`)**：使用 `LHL_DAC_SetData()` 时库函数已自动拼接；但如果通过 **DMA** 或直接寄存器写 `pDAC->DATA`，漏掉高 16 位 `0x6E94` 会导致写入被硬件静默丢弃！
4. **设备头文件注释笔误提醒**：`lh32m0g3x.h:3392` 注释把 `AVDD range` 误写成了 `0x1=AVDD range`，而 `lh32m0g3x_dac.h:41` 正确枚举值为 **`DAC_VOLTAGE_RANGE_AVDD = 3u`**（即 `0x3`），请一律使用枚举名，勿手写魔数。
5. **容性负载档位枚举已内含 `CLOAD_100NF_EN` 位**：`DAC_CLOAD_0_to_25nF ~ 75_to_100nF` 枚举值 `4u~7u` 左移 `DAC_CTRL_CLOAD_MODE_Pos (13)` 后自动把 bit15 (`CLOAD_100NF_EN`) 置 1，驱动外接大容性负载（滤波电容）时务必选对档位，否则电压输出可能振荡不稳定。
6. **无 `LHL_DAC_DeInit()`**：如需彻底复位 DAC 寄存器，请调用 `LHL_DAC_Stop()` 后执行 `RCC_APB1PeriphResetCmd(RCC_APB1RSTR_DACRST_Msk, ENABLE); RCC_APB1PeriphResetCmd(RCC_APB1RSTR_DACRST_Msk, DISABLE);`。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `DAC_Voltage_Output` | 电压模式 0 ~ 2.5V 锯齿波扫描 | 基础电压输出配置与开发板跳线说明 |
| `DAC_Current_Loop` | 3 线制电流环 0 ~ 24mA 扫描 | 4-20mA 电流模式配置、外部供电与跳线说明 |
| `ADC_DMA_Scatter_Gather` | **ADC0 → DMA(3-TCD SGA) → DAC 硬件直通** | 零 CPU 拷贝与 DMA 保留高 16 位 `DAC_KEY` 技巧 |
| `G314_HART` | 电流环定值输出与 HART 滤波预留 | 结合 `Template_Minimal` 的电流环输出示例 |
