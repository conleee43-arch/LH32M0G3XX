# ADC 驱动参考（双路 24-bit Sigma-Delta ADC0/1 / REF / PGA / IDAC / 测温 / RTD / DMA 定序器）

> **说明**：覆盖 `lh32m0g3x_adc.h/.c` 的有效 API，包含内部基准 `REF`、单/双路独立与同步采集、软件/硬件触发、偏置电压 Bias、激励电流 IDAC、断线检测 Burnout、片上温度传感器、3 线 RTD 比例测温与斩波测温、DMA 双缓冲/分散聚合/单双路通道定序器及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_adc.h`、`lib/lh32m0g3x_adc.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及 16 个 ADC/RTD 相关例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 双独立 24-bit Sigma-Delta ADC：**`ADC_0`** 与 **`ADC_1`**（共享控制块 **`pADC`**，模拟前端控制块 **`pAFE`**，均挂 APB2） |
| **基准源 (`REF`)** | ① 片上双缓冲基准：`VREF`（REF0）与 `VDRIVE`（REF1）各自独立可选 **`1.25V / 2.048V / 2.5V / 4.096V / OFF`**，支持 `Boost` 增强驱动；<br>② ADC 参考输入 4 选 1：`REFP-REFN`（片内基准或外部基准引脚）、`EXTREFP-EXTREFN`、`REFP-AVSS`、`VDRIVE-AVSS`；支持 `REF_BUFP/M` 缓冲与 `REF_Precharge` 预充 |
| **PGA 与采样率** | 低噪声可编程增益放大器：**`x1 / x2 / x4 / x8 / x16 / x32 / x64 / x128`** 及 **`ADC_PGA_BYPASS`**；输出速率 17 档（**`2.5 SPS ~ 7813 SPS`**），支持单极性 (`UNIPOLAR`) / 双极性 (`BIPOLAR`) 24-bit 码值 |
| **输入通道分工** | **`ADC_0`**：`AIN0 ~ AIN11`、`AVSS`、`REFP`（任意全差分/伪差分组合）；<br>**`ADC_1`**：除上述外，**独享内部诊断通道**：片上温度传感器 (`TEMPP/TEMPN`)、DAC 回读 (`DACP/DACN`)、电流环回读 (`LOOPP/LOOPN`)、电源监控 (`AVDDP/AVDDN`、`IOVDDP/IOVDDN`) |
| **片上模拟激励与诊断** | ① **双路激励电流 IDAC**：`SRC0`/`SRC1`/`DUAL`，16 档 `0 ~ 1000uA`（双源合并至同引脚可达 2000uA），可输出至 8 个指定引脚（`AIN2/3/4/5/7/8/10/11`）；<br>② **偏置电压 VBIAS**：向 `AIN0 ~ AIN11`（按位掩码）输出 `AVDD/2` 共模偏置（热电偶浮空测量必备）；<br>③ **断线检测 Burnout**：`0.5uA / 2uA / 4uA` 检测电流 + 硬件 `ERROR_STATUS`（过压 OV/欠压 UV/PGA 溢出/数字比较器/寄存器 CRC） |
| **采集架构与 DMA** | 轮询、单/双路独立中断、双路同步中断、Cross Link 硬件触发（LPTIM/GPIO）、**DMA 乒乓双缓冲**、**DMA 分散聚合 (SGA) 直通 DAC/UART**、**单/双路硬件级通道定序器（最多 8 通道自动扫描）** |
| **能力边界** | ① 片上温度传感器、DAC/LOOP/AVDD/IOVDD 监控**仅 `ADC_1` 支持**；② 激励电流仅能输出到 `AIN2/3/4/5/7/8/10/11`（**`AIN0/1/6/9` 不支持**）；③ 定序器要求通道数 `2 ~ 8`，且双路定序器须额外手调 `LHL_ADC_SetSync(ENABLE)`；④ `LHL_ADC_GetPending()` 存在严重源码 Bug（见第 7 节） |

---

## 2. 硬依赖与资源清单

| 资源项 | `ADC_0` | `ADC_1` |
| :--- | :--- | :--- |
| **时钟使能** | `LHL_ADC_Init(ADC_0, ...)` 自动开启 `RCC_APB2ENR_AFEEN_Msk` + `RCC_APB2ENR_ADC0EN_Msk` | `LHL_ADC_Init(ADC_1, ...)` 自动开启 `RCC_APB2ENR_AFEEN_Msk` + `RCC_APB2ENR_ADC1EN_Msk` |
| **模拟引脚约定** | `AIN0 ~ AIN11` 为专用模拟输入/激励引脚，**无需也不要做数字 GPIO 初始化** | 同左 |
| **数据与状态寄存器** | `pADC->ADC_STATUS_0` / `pADC->ADC_DATA_0`（连续相邻，便于 DMA 一次搬 2 字） | `pADC->ADC_STATUS_1` / `pADC->ADC_DATA_1` |
| **硬件触发路由 (XLINK)** | `XLINK0_OUTPUT_ADC0_TRIG`（源可选 LPTIM/TIM/GPIO `XB_INx`） | `XLINK0_OUTPUT_ADC1_TRIG`（同步模式下自动复用 ADC0 触发源） |
| **DMAMUX 请求源** | `REQUEST_SOURCE_ADC0` (25) | `REQUEST_SOURCE_ADC1` (26) |
| **NVIC 中断** | `ADC0_IRQn`(18) → `ADC0_IRQHandler`<br>共享错误中断：`ADC_ERR_IRQn`(2) → `ADC_ERR_IRQHandler` | `ADC1_IRQn`(19) → `ADC1_IRQHandler`<br>共享错误中断：`ADC_ERR_IRQn`(2) |
| **低功耗唤醒线** | `EXTI_LINE_12`（ADC0/ADC1 数据就绪或错误输出，用于 `PWR_MODE_SNOOZE`） | 同左 |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 核心初始化结构体

```c
/* 基准源初始化结构体 */
typedef struct {
    REF_VOLTAGE_t   VREF;         /* REF0: REF_INTERNAL_2P5V / _2P048V / _1P25V / _4P096V / _OFF */
    FunctionalState VREF_Boost;   /* REFBUF0 增强驱动 */
    REF_VOLTAGE_t   VDRIVE;       /* REF1: 同 VREF 可选档位 */
    FunctionalState VDRIVE_Boost; /* REFBUF1 增强驱动 */
} REF_InitTypeDef;

/* ADC 初始化结构体 */
typedef struct {
    ADC_MODE_t       Mode;            /* ADC_MODE_IDLE / _CONTINUOUS_CONVERSION / _SINGLE_CONVERSION */
    ADC_TRIGGER_t    Trigger;         /* ADC_TRIGGER_SOFTWARE / _HARDWARE */
    uint8_t          AINP;            /* ADC0: ADC0_AINP_xxx; ADC1: ADC1_AINP_xxx */
    uint8_t          AINM;            /* ADC0: ADC0_AINM_xxx; ADC1: ADC1_AINM_xxx */
    ADC_PGA_t        PGA;             /* ADC_PGA_GAIN_1 ~ _128 / ADC_PGA_BYPASS */
    ADC_DATA_RATE_t  FS;              /* ADC_SPS_7813 ~ ADC_SPS_2P5（共 17 档） */
    ADC_CODE_t       Code;            /* ADC_CODE_UNIPOLAR / ADC_CODE_BIPOLAR */
    ADC_REF_SELECT_t ReferenceSelect; /* ADC_REF_REFP_to_REFN / _EXTREFP_to_EXTREFN / _REFP_to_AVSS / _VDRIVE_to_AVSS */
    FunctionalState  REF_BUFP;        /* 基准正端缓冲器 */
    FunctionalState  REF_BUFM;        /* 基准负端缓冲器 */
    FunctionalState  REF_Precharge;   /* 基准采样电容预充电（共享位，微增功耗） */
    uint8_t          Reserved;        /* 保留位，填 0 */
    float            Reference;       /* 基准数值：GetTemperature 强制要求单位 mV（如 2500.0f）；GetVoltage 返回值单位与之一致 */
} ADC_InitTypeDef;
```

### 3.2 关键枚举与标志宏速查

| 分类 | 精确宏 / 枚举值 | 说明 |
| :--- | :--- | :--- |
| **ADC 编号 (`ADC_ID_t`)** | `ADC_0` (`1u`)、`ADC_1` (`2u`) | 枚举值即位掩码，切勿传 `0` |
| **采样率 (`ADC_DATA_RATE_t`)** | `ADC_SPS_7813`(0) / `3906`(1) / `1953`(2) / `977`(3) / `488`(4) / `244`(5) / `122`(6) / `61`(7) / `60`(8) / `30`(9) / `15`(10) / `50`(16) / `25`(17) / `12P5`(18) / `10`(24) / `5`(25) / `2P5`(26) | 50Hz/60Hz 工频抑制推荐 `ADC_SPS_12P5` / `10` / `5` / `2P5` |
| **ADC1 独享通道** | `ADC1_AINP_TEMPP` / `ADC1_AINM_TEMPN` (`0x10`)<br>`ADC1_AINP_DACP` / `DACN`、`LOOPP` / `LOOPN`、`AVDDP` / `AVDDN`、`IOVDDP` / `IOVDDN` | 内部温度与电源/DAC 自检通道 |
| **中断使能 (`ITConfig`)** | `ADC_IT_RDY` (`0x1`)、`ADC_IT_ERR` (`0x2`)、`ADC_IT_ALL` (`0x3`) | 控制 `INTERRUPT_CONTROL_0/1` |
| **状态标志 (`ADC_STATUS_x`)** | `ADC_FLAG_RDY` (`0x1000`，读 `ADC_DATA` 清零)<br>`ADC_FLAG_ERR` (`0x0800`，读 `ERROR_STATUS` 清零)<br>`ADC_FLAG_POR` (`0x0400`，读清) | **不要传给有 Bug 的 `LHL_ADC_GetPending()`，请直接与寄存器按位与！** |
| **错误诊断 (`ErrorConfig`/`GetError`)** | `ADC0_ERROR_PGA_OV` / `AINM_UV` / `AINM_OV` / `AINP_UV` / `AINP_OV` / `COMP_OV` / `COMP_UV`<br>`ADC1_ERROR_PGA_OV` ~ `COMP_UV`、`ADC_ERROR_MEM_CRC`、`ADC_ERROR_ALL` (`0x7FFF`) | 断线与超量程硬件诊断位 |
| **激励电流 IDAC** | 源：`EXC_CURRENT_SRC0`(1) / `SRC1`(2) / `DUAL`(3)<br>档位：`EXC_CURRENT_0uA` / `50uA` ~ `500uA`(步进 50uA) / `600uA` ~ `1000uA`(步进 100uA)<br>通道：`EXC_CURRENT_AIN2/3/4/5/7/8/10/11` | `DUAL` 将 SRC0+SRC1 同引脚叠加，电流翻倍 |
| **偏置电压 / 断线电流** | `BIAS_VOLTAGE_AIN0` (`0x0001u`) ~ `BIAS_VOLTAGE_AIN11` (`0x0800u`)<br>`BURNOUT_CURRENT_0uA` / `0_5uA` / `2uA` / `4uA` | Bias 为位掩码；Burnout 选电流档位 |
| **通道定序器结构体** | 单路：`ADC_Config_t`、`ADC_Data_t`、`ADC_SingleCSInitTypeDef`<br>双路：`ADC_DualConfig_t`、`ADC_DualData_t`、`ADC_DualCSInitTypeDef` | 最大通道数 `ADC_MAX_SEQUENCER_CHANNELS` (默认 8) |

### 3.3 有效函数清单

```c
/* 基准与基础初始化 */
LHL_StatusTypeDef LHL_REF_Init(REF_InitTypeDef* REF_Init);
void              LHL_ADC_SetVREF(REF_VOLTAGE_t voltage, FunctionalState NewState);
void              LHL_ADC_SetVDRIVE(REF_VOLTAGE_t voltage, FunctionalState NewState);
LHL_StatusTypeDef LHL_ADC_Init(ADC_ID_t ADCx, ADC_InitTypeDef* ADC_Init);
void              LHL_ADC_DeInit(ADC_ID_t ADCx);

/* 启停、同步、DMA 与中断 */
void              LHL_ADC_Start(ADC_ID_t ADCx);
void              LHL_ADC_Stop(ADC_ID_t ADCx);
void              LHL_ADC_SetSync(FunctionalState NewState); /* 同步后 ADC0 启动源同时控 ADC1 */
void              LHL_ADC_DMACmd(ADC_ID_t ADCx, FunctionalState NewState);
void              LHL_ADC_ITConfig(ADC_ID_t ADCx, uint32_t ADC_ITs, FunctionalState NewState);
ITStatus          LHL_ADC_GetPending(ADC_ID_t ADCx, uint32_t ADC_IT_FLAG); /* 警告：源码有严重 Bug，见 7.1！ */

/* 轮询、读数与换算 */
LHL_StatusTypeDef LHL_ADC_PollForConversion(ADC_ID_t ADCx, uint32_t Timeout);
uint32_t          LHL_ADC_GetData(ADC_ID_t ADCx);
float             LHL_ADC_GetVoltage(const uint32_t raw_data, ADC_InitTypeDef* ADC_Init);
float             LHL_ADC_GetTemperature(const uint32_t raw_data, ADC_InitTypeDef* ADC_Init);

/* 温度传感器、激励电流、偏置电压、断线与错误诊断 */
void              LHL_ADC_SetTempSensor(FunctionalState NewState);
void              LHL_ADC_StartExcitationCurrent(IEXC_SOURCE_t source, IEXC_RANGE_t range, IEXC_CHANNEL_t channel);
void              LHL_ADC_StopExcitationCurrent(IEXC_SOURCE_t source);
void              LHL_ADC_StartBiasVoltage(VBIAS_CHANNEL_t channel);
void              LHL_ADC_StopBiasVoltage(void);
void              LHL_ADC_StartBurnoutCurrent(ADC_ID_t ADCx, BURNOUT_CURRENT_t current);
void              LHL_ADC_StopBurnoutCurrent(ADC_ID_t ADCx);
void              LHL_ADC_ErrorConfig(uint32_t ADC_ERRs, FunctionalState NewState);
FlagStatus        LHL_ADC_GetError(uint32_t ADC_ERR);

/* 单/双路硬件通道定序器（配合 DMA 链式搬运） */
LHL_StatusTypeDef LHL_ADC_SingleChannelSequencerInit(ADC_InitTypeDef* ADC_Init, ADC_SingleCSInitTypeDef* ADC_CSInit);
LHL_StatusTypeDef LHL_ADC_DualChannelSequencerInit(ADC_InitTypeDef* ADC_Init, ADC_DualCSInitTypeDef* ADC_DualCSInit);
```

> **禁用符号警告**：`LHL_ADC_GetmVoltage()` 和 `LHL_ADC_ChannelSequencer0Init()` 已在 `.c` 中被注释废弃，**禁止调用**；**`LHL_ADC_GetPending()`** 存在源码逻辑缺陷（见第 7.1 节），中断中建议直接判断 `(pADC->ADC_STATUS_0 & ADC_FLAG_RDY)`。

---

## 4. 标准初始化流水线

```text
1. SystemClock_Config()                        // 确保 APB2 时钟稳定
2. LHL_ADC_DeInit(ADCx)                        // (可选，高精度/RTD 推荐) 复位清干净残留状态
3. LHL_REF_Init(&refInit)                      // 配置内部 VREF/VDRIVE（外部比例参考时均设 REF_INTERNAL_OFF）
4. [模拟前端附加功能，须在 REF/ADC 初始化开 AFEEN 后]
   ├─ 测片温：LHL_ADC_SetTempSensor(ENABLE)
   ├─ 测 RTD：LHL_ADC_StartExcitationCurrent(...) + LHL_ADC_ErrorConfig(...)
   └─ 测浮空热电偶：LHL_ADC_StartBiasVoltage(BIAS_VOLTAGE_AINx)
5. LHL_ADC_Init(ADCx, &adcInit)                // 写 CONTROL / CHANNEL / CONFIG / FILTER / DRDY
6. 按工作模式分支：
   ├─ [模式 1: 轮询]       LHL_ADC_Start(ADCx) -> LHL_ADC_PollForConversion -> LHL_ADC_GetData
   ├─ [模式 2: 同步双路]   ADC0/1 同配(FS/Mode/Trigger) -> LHL_ADC_SetSync(ENABLE) -> 仅开 ADC0 中断与 Start(ADC_0)
   ├─ [模式 3: 硬件触发]   Trigger=HARDWARE, Mode=SINGLE -> 配 LPTIM/GPIO -> LHL_XLINK_Init(->ADCx_TRIG)
   ├─ [模式 4: DMA 双缓冲] LHL_ADC_DMACmd(ENABLE) -> DMAMUX -> DMA(DIRECT, CYCLIC, 2*N, HALF|MAJOR) -> DMA_Start -> ADC_Start
   └─ [模式 5: 通道定序器] LHL_ADC_Single/DualChannelSequencerInit -> [双路补 LHL_ADC_SetSync(ENABLE)] ->
                           LHL_ADC_DMACmd -> DMAMUX -> DMA0(读数据, Chaining->DMA1) + DMA1(写下一通道配置) -> DMA_Start(DMA0) -> ADC_Start(ADC_0)
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：单通道差分轮询 + 同步双路中断

```c
static ADC_InitTypeDef g_adc0Init;

void ADC0_Diff_Polling_Config(void)
{
    REF_InitTypeDef refInit;

    refInit.VREF         = REF_INTERNAL_2P5V;
    refInit.VREF_Boost   = DISABLE;
    refInit.VDRIVE       = REF_INTERNAL_OFF;
    refInit.VDRIVE_Boost = DISABLE;
    LHL_REF_Init(&refInit);

    g_adc0Init.AINP            = ADC0_AINP_AIN0;
    g_adc0Init.AINM            = ADC0_AINM_AIN1;
    g_adc0Init.FS              = ADC_SPS_12P5;
    g_adc0Init.PGA             = ADC_PGA_GAIN_1;
    g_adc0Init.Code            = ADC_CODE_BIPOLAR;
    g_adc0Init.Mode            = ADC_MODE_CONTINUOUS_CONVERSION;
    g_adc0Init.Trigger         = ADC_TRIGGER_SOFTWARE;
    g_adc0Init.ReferenceSelect = ADC_REF_REFP_to_REFN;
    g_adc0Init.REF_BUFP        = ENABLE;
    g_adc0Init.REF_BUFM        = ENABLE;
    g_adc0Init.REF_Precharge   = DISABLE;
    g_adc0Init.Reserved        = 0U;
    g_adc0Init.Reference       = 2500.0f; /* 单位 mV，LHL_ADC_GetVoltage() 返回值即为 mV */
    LHL_ADC_Init(ADC_0, &g_adc0Init);

    LHL_ADC_Start(ADC_0);
}

/* 轮询读电压 (mV) */
bool ADC0_ReadMillivolt(float *out_mv)
{
    if (LHL_ADC_PollForConversion(ADC_0, LHL_MAX_TIMEOUT) != LHL_OK)
    {
        return false;
    }
    *out_mv = LHL_ADC_GetVoltage(LHL_ADC_GetData(ADC_0), &g_adc0Init);
    return true;
}

/* 同步双路中断要点：ADC0 与 ADC1 的 FS/Mode/Trigger 必须完全一致，随后：
 *   LHL_ADC_SetSync(ENABLE);
 *   LHL_ADC_ITConfig(ADC_0, ADC_IT_RDY, ENABLE);
 *   NVIC_EnableIRQ(ADC0_IRQn);
 *   LHL_ADC_Start(ADC_0); // 仅启动 ADC0，硬件同步触发 ADC1
 * 在 ADC0_IRQHandler 中同时读走两路（直接判寄存器位，绕开 GetPending Bug）：
 *   if (pADC->ADC_STATUS_0 & ADC_FLAG_RDY) {
 *       raw0 = LHL_ADC_GetData(ADC_0);
 *       raw1 = LHL_ADC_GetData(ADC_1);
 *   }
 */
```

### 5.2：片上温度传感器测温（强制 `ADC_1` + `PGA=1` + `BIPOLAR` + `mV` 基准）

```c
static ADC_InitTypeDef g_tempAdcInit;

void ADC1_InternalTemp_Config(void)
{
    REF_InitTypeDef refInit;

    refInit.VREF         = REF_INTERNAL_2P5V;
    refInit.VREF_Boost   = DISABLE;
    refInit.VDRIVE       = REF_INTERNAL_OFF;
    refInit.VDRIVE_Boost = DISABLE;
    LHL_REF_Init(&refInit); /* 先开 AFE 时钟与内部基准 */

    LHL_ADC_SetTempSensor(ENABLE);

    g_tempAdcInit.AINP            = ADC1_AINP_TEMPP;  /* 仅 ADC_1 支持 */
    g_tempAdcInit.AINM            = ADC1_AINM_TEMPN;
    g_tempAdcInit.FS              = ADC_SPS_2P5;
    g_tempAdcInit.PGA             = ADC_PGA_GAIN_1;   /* 必须 x1 */
    g_tempAdcInit.Code            = ADC_CODE_BIPOLAR; /* 必须双极性 */
    g_tempAdcInit.Mode            = ADC_MODE_CONTINUOUS_CONVERSION;
    g_tempAdcInit.Trigger         = ADC_TRIGGER_SOFTWARE;
    g_tempAdcInit.ReferenceSelect = ADC_REF_REFP_to_REFN;
    g_tempAdcInit.REF_BUFP        = ENABLE;
    g_tempAdcInit.REF_BUFM        = ENABLE;
    g_tempAdcInit.REF_Precharge   = DISABLE;
    g_tempAdcInit.Reserved        = 0U;
    g_tempAdcInit.Reference       = 2500.0f;          /* 必须填 mV！不可填 2.5f */
    LHL_ADC_Init(ADC_1, &g_tempAdcInit);

    LHL_ADC_Start(ADC_1);
}

/* 读取芯片结温 (°C) */
bool ADC1_ReadChipTempC(float *out_temp_c)
{
    if (LHL_ADC_PollForConversion(ADC_1, LHL_MAX_TIMEOUT) != LHL_OK)
    {
        return false;
    }
    *out_temp_c = LHL_ADC_GetTemperature(LHL_ADC_GetData(ADC_1), &g_tempAdcInit);
    return true;
}
```

### 5.3：3 线高边比例参考 RTD (PT100) 测温 + 硬件三线断线诊断（源自 `High_REF3WRTD`）

```c
#define RTD_RREF_OHMS          2210.0f
#define RTD_ERR_MASK           (ADC_ERROR_MEM_CRC | ADC0_ERROR_PGA_OV | \
                                ADC0_ERROR_AINP_OV | ADC0_ERROR_AINP_UV | \
                                ADC0_ERROR_AINM_OV | ADC0_ERROR_AINM_UV)
#define RTD_FULL_SCALE_98      ((int32_t)(((1UL << 23) * 98UL) / 100UL))

static ADC_InitTypeDef g_rtdAdcInit;

void ADC0_3WireRTD_Config(void)
{
    REF_InitTypeDef refInit;

    LHL_ADC_DeInit(ADC_0);

    /* 比例测量：关闭片内基准，使用流经外部高精度参考电阻 Rref 的压降作为 REFP-REFN */
    refInit.VREF         = REF_INTERNAL_OFF;
    refInit.VREF_Boost   = DISABLE;
    refInit.VDRIVE       = REF_INTERNAL_OFF;
    refInit.VDRIVE_Boost = DISABLE;
    LHL_REF_Init(&refInit);

    g_rtdAdcInit.Mode            = ADC_MODE_SINGLE_CONVERSION;
    g_rtdAdcInit.Trigger         = ADC_TRIGGER_SOFTWARE;
    g_rtdAdcInit.AINP            = ADC0_AINP_AIN0;
    g_rtdAdcInit.AINM            = ADC0_AINM_AIN1;
    g_rtdAdcInit.PGA             = ADC_PGA_GAIN_1;
    g_rtdAdcInit.FS              = ADC_SPS_12P5;
    g_rtdAdcInit.Code            = ADC_CODE_BIPOLAR;
    g_rtdAdcInit.ReferenceSelect = ADC_REF_REFP_to_REFN;
    g_rtdAdcInit.REF_BUFP        = ENABLE;
    g_rtdAdcInit.REF_BUFM        = ENABLE;
    g_rtdAdcInit.REF_Precharge   = DISABLE;
    g_rtdAdcInit.Reserved        = 0U;
    g_rtdAdcInit.Reference       = RTD_RREF_OHMS; /* 比例测量中基准等价于 Rref (Ω) */
    LHL_ADC_Init(ADC_0, &g_rtdAdcInit);

    LHL_ADC_ErrorConfig(RTD_ERR_MASK, ENABLE);

    /* 固定开启双路 250uA 匹配激励电流（AIN4 驱高边+Rref，AIN5 抵消引线电阻），避免频繁启停引起 UV 误报 */
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC0, EXC_CURRENT_250uA, EXC_CURRENT_AIN4);
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC1, EXC_CURRENT_250uA, EXC_CURRENT_AIN5);
    LHL_Delay_uS(20000); /* 20ms 上电 RC 建立时间，首采建议做一次 Dummy Read 丢弃 */
}

/* 返回值：0=正常, 1=高边断线, 2=低边断线, 3=公共端断线, 4=其他异常/超时 */
uint8_t ADC0_3WireRTD_ReadOhms(float *out_ohms)
{
    uint32_t raw, err;
    int32_t  code;

    (void)pADC->ERROR_STATUS; /* 先读清历史错误标志 */
    LHL_ADC_Start(ADC_0);
    if (LHL_ADC_PollForConversion(ADC_0, LHL_MAX_TIMEOUT) != LHL_OK) { return 4U; }

    raw  = LHL_ADC_GetData(ADC_0);
    err  = pADC->ERROR_STATUS & RTD_ERR_MASK;
    code = ((int32_t)(raw << 8)) >> 8; /* 24-bit 符号扩展 */

    if ((err & ADC0_ERROR_AINP_OV) && (err & ADC0_ERROR_AINM_OV))        { return 3U; } /* 公共端断 */
    if ((code >= RTD_FULL_SCALE_98) || (err & ADC0_ERROR_AINP_OV))       { return 1U; } /* 高边断 */
    if ((code <= -RTD_FULL_SCALE_98) || (err & ADC0_ERROR_AINM_OV))      { return 2U; } /* 低边断 */
    if (err != 0U)                                                        { return 4U; } /* PGA_OV/UV/CRC */

    /* 比例电阻公式：R_RTD = Code * R_REF / (2^23 * PGA) */
    *out_ohms = ((float)code * RTD_RREF_OHMS) / ((float)(1UL << 23) * (float)(1U << (g_rtdAdcInit.PGA & 7U)));
    return 0U;
}
```

### 5.4：ADC0 DMA 乒乓双缓冲连续采集

```c
#define ADC_PINGPONG_LEN  16U

typedef struct {
    uint32_t BufferA[ADC_PINGPONG_LEN];
    uint32_t BufferB[ADC_PINGPONG_LEN];
} ADC_PingPongBuf_t;

ADC_PingPongBuf_t g_adcPingPong;
DMA_HandleTypeDef hDmaAdc0;
__RW uint8_t      g_adcHalfOrFullFlag = 0U; /* 1=BufferA 就绪(HALF), 2=BufferB 就绪(MAJOR) */

void ADC0_DMA_PingPong_Config(DMA_CHANNEL_t dmaCh)
{
    DMAMUX_InitTypeDef dmamux;

    /* 需先完成 REF + LHL_ADC_Init(ADC_0, ...) 为 CONTINUOUS + SOFTWARE */
    LHL_ADC_DMACmd(ADC_0, ENABLE);

    dmamux.DMA_Channel      = dmaCh;
    dmamux.Request_Source   = REQUEST_SOURCE_ADC0;
    dmamux.Periodic_Trigger = DISABLE;
    dmamux.Cmd              = ENABLE;
    LHL_DMAMUX_Init(&dmamux);

    hDmaAdc0.Channel           = dmaCh;
    hDmaAdc0.Mode              = DMA_DIRECT_MODE;
    hDmaAdc0.Request           = DMA_HARDWARE_REQUEST;
    hDmaAdc0.Init.Direction    = DMA_PERIPH_TO_MEMORY;
    hDmaAdc0.Init.Src_Address  = (uint32_t)(&pADC->ADC_DATA_0);
    hDmaAdc0.Init.Dest_Address = (uint32_t)&g_adcPingPong;
    hDmaAdc0.Init.Data_Width   = DMA_DATA_WIDTH_4B;
    hDmaAdc0.Init.Data_Size    = 1;
    hDmaAdc0.Init.Repetition   = ADC_PINGPONG_LEN * 2U; /* 半满=A，全满=B */
    hDmaAdc0.Init.Trans_Mode   = DMA_CYCLIC_TRANSMISSION;
    if (LHL_DMA_Init(&hDmaAdc0) != LHL_OK) { while (1) {} }

    LHL_DMA_ITConfig(&hDmaAdc0, DMA_IT_MAJOR | DMA_IT_HALF, ENABLE);
    NVIC_EnableIRQ(DMA1_CH0_IRQn); /* 若 dmaCh 为 CH2/CH3 则改 DMA1_CH2_CH3_IRQn */

    LHL_DMA_Start(&hDmaAdc0);
    LHL_ADC_Start(ADC_0);
}

/* 放入 lh32m0xx_it.c（以 DMA_CHANNEL_0 为例） */
void DMA1_CH0_IRQHandler(void)
{
    g_adcHalfOrFullFlag = (LHL_DMA_GetPending(DMA_CHANNEL_0) == DMA_IT_HALF) ? 1U : 2U;
    LHL_DMA_ClearPending(DMA_CHANNEL_0);
}
```

### 5.5：单 ADC 多通道硬件定序器（4 通道零 CPU 自动切换扫描）

```c
#define SEQ_CH_NUM  4U

ADC_Config_t      g_seqCfg[SEQ_CH_NUM] __ALIGN(32); /* 必须 32 字节对齐且持久存活 */
ADC_Data_t        g_seqData[SEQ_CH_NUM];
DMA_HandleTypeDef hDmaSeqRx, hDmaSeqCfg;
__RW uint8_t      g_seqDoneFlag = 0U;

void ADC0_SingleSequencer_Config(void)
{
    REF_InitTypeDef         refInit;
    ADC_InitTypeDef         adcInit;
    ADC_SingleCSInitTypeDef csInit;
    DMAMUX_InitTypeDef      dmamux;

    refInit.VREF = REF_INTERNAL_2P5V; refInit.VREF_Boost = DISABLE;
    refInit.VDRIVE = REF_INTERNAL_OFF; refInit.VDRIVE_Boost = DISABLE;
    LHL_REF_Init(&refInit);

    adcInit.FS              = ADC_SPS_12P5;
    adcInit.PGA             = ADC_PGA_GAIN_1;
    adcInit.Code            = ADC_CODE_BIPOLAR;
    adcInit.ReferenceSelect = ADC_REF_REFP_to_REFN;
    adcInit.REF_BUFP        = ENABLE;
    adcInit.REF_BUFM        = ENABLE;
    adcInit.REF_Precharge   = DISABLE;
    adcInit.Reserved        = 0U;
    adcInit.Reference       = 2500.0f;

    csInit.ADC_ID            = ADC_0;
    csInit.ADC_CFG           = g_seqCfg;
    csInit.Active_Channels   = SEQ_CH_NUM;            /* 必须 2 ~ 8 */
    csInit.Cycle_Mode        = DISABLE;               /* DISABLE: 扫完一轮停止；ENABLE: 无限循环 */
    csInit.Sequencer_Trigger = ADC_TRIGGER_SOFTWARE;
    csInit.AINP_Channel[0]   = ADC0_AINP_AIN0; csInit.AINM_Channel[0] = ADC0_AINM_AVSS;
    csInit.AINP_Channel[1]   = ADC0_AINP_AIN1; csInit.AINM_Channel[1] = ADC0_AINM_AVSS;
    csInit.AINP_Channel[2]   = ADC0_AINP_AIN2; csInit.AINM_Channel[2] = ADC0_AINM_AVSS;
    csInit.AINP_Channel[3]   = ADC0_AINP_AIN3; csInit.AINM_Channel[3] = ADC0_AINM_AVSS;
    if (LHL_ADC_SingleChannelSequencerInit(&adcInit, &csInit) != LHL_OK) { while (1) {} }

    LHL_ADC_DMACmd(ADC_0, ENABLE);

    dmamux.DMA_Channel      = DMA_CHANNEL_0;
    dmamux.Request_Source   = REQUEST_SOURCE_ADC0;
    dmamux.Periodic_Trigger = DISABLE;
    dmamux.Cmd              = ENABLE;
    LHL_DMAMUX_Init(&dmamux);

    /* DMA0: 搬 STATUS_0 + DATA_0 (共2字) -> 链式触发 DMA1 */
    hDmaSeqRx.Channel           = DMA_CHANNEL_0;
    hDmaSeqRx.Mode              = DMA_CHAINING_MODE;
    hDmaSeqRx.Request           = DMA_HARDWARE_REQUEST;
    hDmaSeqRx.Init.Direction    = DMA_PERIPH_TO_MEMORY;
    hDmaSeqRx.Init.Src_Address  = (uint32_t)(&pADC->ADC_STATUS_0);
    hDmaSeqRx.Init.Dest_Address = (uint32_t)g_seqData;
    hDmaSeqRx.Init.Data_Width   = DMA_DATA_WIDTH_4B;
    hDmaSeqRx.Init.Data_Size    = 2;
    hDmaSeqRx.Init.Repetition   = SEQ_CH_NUM;
    hDmaSeqRx.Init.Trans_Mode   = DMA_CYCLIC_TRANSMISSION;
    hDmaSeqRx.Init.Chaining     = TO_DMA_CHANNEL_1;
    if (LHL_DMA_Init(&hDmaSeqRx) != LHL_OK) { while (1) {} }

    /* DMA1: 搬下一通道 ADC_CONTROL_0 + CHANNEL_CFG_0 (共2字) 自动切通道并启动 */
    hDmaSeqCfg.Channel           = DMA_CHANNEL_1;
    hDmaSeqCfg.Mode              = DMA_DIRECT_MODE;
    hDmaSeqCfg.Request           = DMA_HARDWARE_REQUEST;
    hDmaSeqCfg.Init.Direction    = DMA_MEMORY_TO_PERIPH;
    hDmaSeqCfg.Init.Src_Address  = (uint32_t)g_seqCfg;
    hDmaSeqCfg.Init.Dest_Address = (uint32_t)(&pADC->ADC_CONTROL_0);
    hDmaSeqCfg.Init.Data_Width   = DMA_DATA_WIDTH_4B;
    hDmaSeqCfg.Init.Data_Size    = 2;
    hDmaSeqCfg.Init.Repetition   = SEQ_CH_NUM;
    hDmaSeqCfg.Init.Trans_Mode   = DMA_CYCLIC_TRANSMISSION;
    if (LHL_DMA_Init(&hDmaSeqCfg) != LHL_OK) { while (1) {} }

    LHL_DMA_ITConfig(&hDmaSeqCfg, DMA_IT_MAJOR, ENABLE);
    NVIC_EnableIRQ(DMA1_CH1_IRQn);
    LHL_DMA_Start(&hDmaSeqRx); /* 仅启动 DMA0；每次启动一轮扫描调用 LHL_ADC_Start(ADC_0) */
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接 / 协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **LPTIM/GPIO → XLINK → ADC** | `XLINK` + `LPTIM` / `GPIO` | `ADC.Trigger = ADC_TRIGGER_HARDWARE`、`Mode = SINGLE_CONVERSION`；经 `LHL_XLINK_Init()` 将 `XLINK0_INPUT_LPTIM0_INT` 或 `XB_INx` 路由至 `XLINK0_OUTPUT_ADC0_TRIG` / `ADC1_TRIG` | 按键低有效触发时可调用 `LHL_XLINK_InvertSingal()` 翻转为上升沿触发 |
| **ADC → DMA → DAC** | `DMAMUX` + `DMA(SGA)` + `DAC` | 3-TCD Scatter-Gather：TCD0 读 `ADC_DATA_0`，TCD1 截取高 16 位写入 `DACBuffer` 低 16 位（高 16 位固定 `DAC_KEY`），TCD2 整字写 `pDAC->DATA` | ADC 须配 **`ADC_CODE_UNIPOLAR`** |
| **ADC → DMA → UART** | `DMAMUX` + `DMA` + `UART0` | 同步双 ADC 用 DMA0(2-TCD SGA) 搬进 8 字节结构体后，在 DMA0 主中断触发 DMA1 直发 `pUART0->RBR_THR_DLL`，主循环可直接 `LHL_PWR_EnterSleep()` (`PWR_MODE_SLEEP`) | 切勿在高采样率（如 `7813 SPS`）下于中断中阻塞 `printf` |
| **双 ADC + 激励斩波 (2CH3WRTD)** | `ADC_0` + `ADC_1` + `IEXC` | 每次测 RTD 时交换 `SRC0`/`SRC1` 激励引脚测两次并取平均，彻底消除两路 IDAC 失配误差 | 每次切换激励路由后必须等待 RC 建立稳定时间（如 1600 循环或数 ms），再发起单次转换 |
| **ADC + PWR (Snooze)** | `PWR` + `EXTI_LINE_12` | `LHL_PWR_SetPowerMode(PWR_MODE_SNOOZE)` 下 CPU 深度休眠、ADC 独立转换并在 RDY/ERR 时通过 `EXTI_LINE_12` 唤醒 | 需配合低功耗外设时钟规划，避免高功耗模拟块常开 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **`LHL_ADC_GetPending()` 存在严重源码逻辑 Bug（高危）**：查看 `lh32m0g3x_adc.c:211-221`：
   - 当传入 `ADC_FLAG_RDY` 或 `ADC_IT_RDY`（任何 `!= ADC_IT_ERR` 的值）时，函数直接无条件 **`return SET;`**，根本不检查 `ADC_STATUS_x` 寄存器！
   - 当传入 `ADC_IT_ERR (0x2)` 时，它拿 `0x2` 去按位与 `ADC_STATUS_x`，但 `ADC_STATUS_x` 中错误标志实际位于 **`ADC_FLAG_ERR (0x0800)`**，永远判断错误！
   - **规避方案**：在中断或轮询中直接判断寄存器位 `(pADC->ADC_STATUS_0 & ADC_FLAG_RDY)` / `(pADC->ADC_STATUS_1 & ADC_FLAG_RDY)`，读 `LHL_ADC_GetData()` 自动清 `RDYN`，读 `pADC->ERROR_STATUS` 自动清 `ERROR_FLAG`。
2. **`ADC_InitTypeDef.Reference` 单位陷阱**：`lh32m0g3x_adc.h:266` 注释写“单位：伏(V)”，但 **`LHL_ADC_GetTemperature()`（`.c:333`）公式 `3022000.0f / ADC_Init->Reference` 强制要求单位是毫伏 (mV)**（如 `2500.0f`）！若填 `2.5f`，算出的温度会变成 `-272°C`。同时 `LHL_ADC_GetVoltage()` 返回值单位完全与 `Reference` 保持一致（传 `2500.0f` 返回 mV，传 `2.5f` 返回 V）。
3. **`LHL_ADC_GetTemperature()` 未做 24-bit 符号扩展**：`.c:336` 直接 `(float)raw_data / ref - 272.7f`，常温正码值正常；但使用片温传感器必须严格满足 4 条件：**`ADC_1` + `ADC1_AINP_TEMPP`/`TEMPN` + `ADC_PGA_GAIN_1` + `ADC_CODE_BIPOLAR`**。
4. **辅助模拟控制 API 均未自动使能 `AFEEN` 时钟**：`LHL_ADC_SetTempSensor()`、`LHL_ADC_StartExcitationCurrent()`、`LHL_ADC_StartBiasVoltage()`、`LHL_ADC_StartBurnoutCurrent()` 内部都没有开启 `RCC_APB2ENR_AFEEN_Msk`，必须放在 **`LHL_REF_Init()` 或 `LHL_ADC_Init()` 之后**调用，否则写 `pAFE` 寄存器静默失效！
5. **`LHL_ADC_StartBiasVoltage()` 是整体覆盖写入**：`.c:524` 直接执行 `pADC->IO_CONTROL_VBIAS = channel;`。如需同时给多个引脚加偏置电压，必须按位或一次性传入（如 `(VBIAS_CHANNEL_t)(BIAS_VOLTAGE_AIN0 | BIAS_VOLTAGE_AIN1)`），分两次调用后者会关掉前者！
6. **`LHL_ADC_StopBurnoutCurrent(ADCx)` 会连带清零共用的电流强度位**：`.c:561` 清掉了 `BURNOUT_STRENTH_Msk`（注意设备头文件拼写为 `STRENTH` 少 `G`），若 ADC0 和 ADC1 同时开启断线检测，停止其中一路会把另一路的检测电流也归零！
7. **`LHL_ADC_DualChannelSequencerInit()` 注释掉了 `LHL_ADC_SetSync(ENABLE)`**：`.c:759` 被注释，使用双通道定序器时**必须在初始化后手动调用 `LHL_ADC_SetSync(ENABLE)`**，并同时开启 `LHL_ADC_DMACmd(ADC_0, ENABLE)` 与 `LHL_ADC_DMACmd(ADC_1, ENABLE)`；且 `ADC_DualConfig` 和 `adcBuffer` 必须加 **`__ALIGN(128)`**（单通道定序器的 `ADC_Config` 需 **`__ALIGN(32)`**），两者均须声明为全局/静态或确保生命周期覆盖 DMA 全程（不要用局部栈变量返回后悬空）。
8. **官方例程 `ADC_DMA_MaxSpeed/main.c:109` 笔误提醒**：该例程把 `hDMA1.Mode = DMA_DIRECT_MODE;` 误写成了 `hDMA0.Mode = DMA_DIRECT_MODE;`（靠全局变量默认清零碰巧通过），复用代码时务必修正为 `hDMA1.Mode`。
9. **双通道定序器会覆写 `INTERRUPT_CONTROL_0`**：`.c:764` 将 `ADC_CFGs[i].INTERRUPT_CONTROL_0` 填为复位值 `0`，DMA1 每次搬运配置时会把 `ADC0` 的中断使能清零；因此定序器模式下应依赖 **DMA1 主中断 (`DMA1_CH1_IRQn`)** 而不是 `ADC0_IRQn` 获知一轮扫描结束。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `ADC_Single_Polling` | 单路差分轮询（PGA x128 + 预充电） | 最简 REF + ADC0 初始化与轮询 |
| `ADC_Dual_Independent_Interrupt` | 双路不同速率独立中断采样 | ADC0/ADC1 各自独立中断配置 |
| `ADC_Dual_Synchronous_Interrupt` | 双路同步采样（仅 ADC0 中断读两路） | `LHL_ADC_SetSync(ENABLE)` 标准用法 |
| `ADC_Dual_Hardware_Trigger` | LPTIM0 触发 ADC0 + 按键反相触发 ADC1 | `XLINK` 路由硬件触发源 |
| `ADC_Bias_Voltage` | `AIN4` 输出 AVDD/2 偏置电压单端采样 | `LHL_ADC_StartBiasVoltage()` |
| `ADC_Current_Excitation` | `AIN4` 50uA~1000uA 步进激励测电阻 | `LHL_ADC_StartExcitationCurrent()` |
| `ADC_Open_Wire_Detection` | 4uA Burnout 电流 + `PGA_OV` 判断线 | `StartBurnoutCurrent()` + `GetError()` |
| `ADC_Temperature_Sensor` | ADC1 内置温度传感器测温 | `SetTempSensor()` + `GetTemperature()` |
| `ADC_DMA_Double_Buffering` | **ADC0 DMA 乒乓双缓冲** | `HALF`/`MAJOR` 双中断防覆盖写法 |
| `ADC_DMA_MaxSpeed` | 双 ADC 7813 SPS 同步满速 DMA 采集 | 双路独立 DMA0/DMA1 最高吞吐量 |
| `ADC_DMA_Scatter_Gather` | ADC0 → DMA(3-TCD SGA) → DAC 直通 | 零 CPU 模拟透传链 |
| `ADC_DMA_UART` | 同步双 ADC(SGA) → DMA1 → UART0 TX + Sleep | 低功耗采集直通串口上报 |
| `ADC_DMA_Single_Channel_Sequencer` | 单 ADC 4 通道硬件定序器 | `LHL_ADC_SingleChannelSequencerInit()` + DMA 链式切通道 |
| `ADC_DMA_Dual_Channel_Sequencer` | 双 ADC 4×2 通道定序器 + SGA 双缓冲 | `LHL_ADC_DualChannelSequencerInit()` + 间隔传输 + `__ALIGN(128)` |
| `High_REF3WRTD` | **高边参考 3 线 PT100 测温 + 三线断线诊断** | 工业级 RTD 比例测量与 OV/满偏联合诊断完整工程 |
| `2CH3WRTD` | **双通道 3 线 RTD 激励斩波测温 + 校准** | 双路 IDAC 换向斩波消除失配误差完整工程 |
