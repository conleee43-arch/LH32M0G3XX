# LH32M0G3XX 多通道 AFE 同步采样 DMA 方案

## 1. 文档目的

本文档用于固化 `Example/LanShi` 目录后续实现所采用的模拟前端采样架构、外设资源分配、DMA 自动化链路、关键寄存器配置以及 CPU 介入边界。

本文档对应的目标需求如下：

1. 组 1：测量 `AIN0(+) - AIN1(-)` 差分，同时 `AIN2` 输出 `200uA` 恒流。
2. 组 2：测量 `AIN7(+) - AIN8(-)` 差分，同时 `AIN5` 输出 `200uA` 恒流。
3. 组 3：测量 `AIN4(+) - AGND` 单端，同时 `AIN3` 输出 `200uA` 恒流。
4. 步骤一：组 1 与组 3 必须物理同步采样。
5. 步骤二：组 2 与组 3 必须物理同步采样。
6. 步骤一与步骤二循环交替执行。

本文档定义的实现目录范围仅限：

- `C:\LH32M0G\lh32m0g3x-peripherals\Example\LanShi`


## 2. 设计目标

本方案以以下目标为优先级排序：

1. 极低 CPU 占用。
2. 步骤一与步骤二内部的双通道采样时刻严格对齐。
3. 尽量减少 ADC 主链和恒流源的切换量。
4. 让 DMA 负责取数与切换，CPU 只在完整数据帧结束时收尾。
5. 后续代码实现尽量复用仓库现有 `ADC / DMA / DMAMUX / XLINK` 驱动模式。


## 3. 规范结论总览

本规范确定采用如下主方案：

1. `ADC0` 固定负责组 3，即 `AIN4 - AGND(AVSS)`。
2. `ADC1` 在组 1 与组 2 之间切换。
3. `IEXC0` 固定输出到 `AIN3`。
4. `IEXC1` 在 `AIN2` 与 `AIN5` 之间切换。
5. `TIM2_TRGO` 作为统一节拍源，经 `XLINK` 路由到 `ADC0_TRIG`。
6. `ADC0` 置位 `SIMU`，使 `ADC1` 跟随 `ADC0` 同步启动。
7. `DMA0` 只负责从 AFE 取回双 ADC 结果。
8. `DMA1` 只负责在两步之间切换 `IEXC1` 与 `ADC1` 的配置。
9. CPU 只在完整完成“步骤一 + 步骤二”后进入一次 DMA 中断。

说明：

1. 本规范主方案固定使用 `TIM2_TRGO`，不采用 `LPTIM1` 作为第一版实现入口。
2. `AGND` 在当前 LHL 枚举中按 `AVSS` 落地实现。
3. 若后续需要低功耗版本，可在不改变 DMA 架构的前提下把节拍源替换为 `LPTIM1_INT`。


## 4. 硬件资源精准分配

### 4.1 ADC 分配

`ADC0` 固定负责组 3：

- `AINP = AIN4`
- `AINM = AVSS`

`ADC1` 负责切换组：

- 步骤一：`AINP = AIN0`，`AINM = AIN1`
- 步骤二：`AINP = AIN7`，`AINM = AIN8`

这样分配的理由如下：

1. `ADC_CONTROL_0` 具备 `SIMU` 同步控制位，`ADC0` 适合作为同步主 ADC。
2. 组 3 在两个步骤中都存在，固定在 `ADC0` 上后，`ADC0` 的 `CHANNEL_CFG_0` 不需要切换。
3. 后续两步切换时，只需修改 `ADC1` 的 `CHANNEL_CFG_1`，切换量最小。
4. 主采样链不动，模拟配置的扰动更小，更利于高精度场景。

### 4.2 IEXC 分配

`IEXC0` 固定服务组 3：

- 输出通道：`AIN3`
- 输出电流：`200uA`

`IEXC1` 负责两步之间切换：

- 步骤一：输出到 `AIN2`，电流 `200uA`
- 步骤二：输出到 `AIN5`，电流 `200uA`

这样分配的理由如下：

1. 固定 `IEXC0 -> AIN3` 后，组 3 的偏置链始终稳定。
2. 只让一条恒流源切换，可以减少切换时的模拟建立风险。
3. 两路恒流源都固定在同一档位 `200uA`，运行时只改通道，不改档位，DMA 脚本更简单。

### 4.3 步骤状态矩阵

| 步骤 | ADC0 | ADC1 | IEXC0 | IEXC1 |
|---|---|---|---|---|
| 步骤一 | `AIN4-AVSS` | `AIN0-AIN1` | `AIN3, 200uA` | `AIN2, 200uA` |
| 步骤二 | `AIN4-AVSS` | `AIN7-AIN8` | `AIN3, 200uA` | `AIN5, 200uA` |


## 5. 硬件同步机制

### 5.1 同步原则

本规范要求“绝对同步”通过以下硬件链保证：

1. `TIM2` 周期输出 `TRGO`。
2. `XLINK0` 将 `TIM2_TRGO` 路由到 `ADC0_TRIG`。
3. `ADC0` 配置为硬件触发单次转换。
4. `ADC_CONTROL_0.SIMU = 1`。
5. `ADC1` 同样配置为单次转换，触发属性与 `ADC0` 保持一致。

在该模式下，每次 `TIM2_TRGO` 到来时：

1. `ADC0` 被硬件边沿启动。
2. `ADC1` 由 `SIMU` 跟随同一启动源同步起转。
3. 步骤一内部的组 1 与组 3 同步采样。
4. 步骤二内部的组 2 与组 3 同步采样。

### 5.2 同步成立的前提条件

以下条件必须同时满足：

1. `ADC0` 与 `ADC1` 采用相同的转换模式，均为 `ADC_MODE_SINGLE_CONVERSION`。
2. `FILTER_0` 与 `FILTER_1` 的输出速率必须一致。
3. `TIM2_TRGO` 周期必须大于“DMA 切换时间 + 模拟建立预留时间 + 数字滤波建立时间”。
4. 在 `SIMU` 模式下，不允许运行时去切换 `ADC0` 的触发链。
5. 若第一版采用 `FS = 10SPS`，则定时周期不得按 `1 / FS = 100ms` 理解，而应按数字滤波建立时间约束重新计算。


## 6. 采样节拍与时序规范

### 6.1 时序约束常量

第一版实现应显式采用以下时序常量：

1. `AFE_ANALOG_SETTLE_RESERVE_US = 10`
2. `AFE_DIGITAL_FILTER_SETTLE_MIN_US = 300000`，适用前提为：
   - `ADC_MODE_SINGLE_CONVERSION`
   - `FS = 10SPS`
3. `T_DMA_SWITCH_US` 为 `DMA0` 链式触发 `DMA1` 并完成下一步寄存器改写所需时间。

说明：

1. `AFE_ANALOG_SETTLE_RESERVE_US` 用于覆盖 `IEXC1` 切换和 `ADC1` 通道切换后的模拟建立时间。
2. 当前 `LH32M0G3XX` 器件手册未给出 `IEXC / 通道切换建立时间` 的明确参数，因此第一版先固定预留 `10us` 常量。
3. `AFE_DIGITAL_FILTER_SETTLE_MIN_US = 300000` 来自当前方案确认口径：在单次转换且 `FS = 10SPS` 时，数字滤波建立时间大于 `300ms`。
4. 若后续修改 `FS`，则必须重新评估并更新 `AFE_DIGITAL_FILTER_SETTLE_MIN_US`，不得沿用本节数值。

### 6.2 可直接落地的宏定义建议

第一版实现建议直接采用如下宏定义风格：

```c
#define AFE_ADC_FS                          ADC_SPS_10

#define AFE_ANALOG_SETTLE_RESERVE_US        (10u)
#define AFE_DIGITAL_FILTER_SETTLE_MIN_US    (300000u)

/* 待实测后回填；第一版可先保留为 0u 或替换成项目内部约定值 */
#define AFE_DMA_SWITCH_RESERVE_US           (0u)

/* 不建议把定时周期卡在理论下限，第一版先预留一档工程裕量 */
#define AFE_TIM2_PERIOD_MARGIN_US           (10000u)

#define AFE_TIM2_PERIOD_MIN_US              (AFE_DMA_SWITCH_RESERVE_US + \
                                             AFE_ANALOG_SETTLE_RESERVE_US + \
                                             AFE_DIGITAL_FILTER_SETTLE_MIN_US)

#define AFE_TIM2_PERIOD_TARGET_US           (AFE_TIM2_PERIOD_MIN_US + \
                                             AFE_TIM2_PERIOD_MARGIN_US)
```

说明：

1. `AFE_ADC_FS` 用于把代码中的 `FS` 选择和本节时序约束绑定，避免文档与实现口径脱节。
2. `AFE_DMA_SWITCH_RESERVE_US` 若暂未量化，建议先保留显式宏名，而不是把该项隐含到别的常量里。
3. `AFE_TIM2_PERIOD_MIN_US` 表示理论下限，不建议直接作为 `TIM2` 最终配置值。
4. `AFE_TIM2_PERIOD_TARGET_US` 表示第一版推荐配置目标，可作为后续换算 `TIM2` 预分频和自动重装值的直接输入。
5. 若后续实测表明 `DMA` 改写链路需要更多时间，应优先更新 `AFE_DMA_SWITCH_RESERVE_US`，而不是直接改动数字滤波建立时间常量。

### 6.3 TIM2 周期判定规则

`TIM2_TRGO` 周期必须满足：

```c
T_TIM2_PERIOD_US > T_DMA_SWITCH_US
                 + AFE_ANALOG_SETTLE_RESERVE_US
                 + AFE_DIGITAL_FILTER_SETTLE_MIN_US
```

在第一版 `FS = 10SPS` 的前提下，可直接得到：

```c
T_TIM2_PERIOD_US > T_DMA_SWITCH_US + 10 + 300000
```

即：

1. 理论下限大于 `300010us + T_DMA_SWITCH_US`
2. `TIM2` 周期不能简单按 `100ms` 设置
3. `TIM2` 实际配置值不应卡在理论边界，应保留额外工程裕量

实现口径要求如下：

1. 若 `T_DMA_SWITCH_US` 尚未通过实测量化，第一版实现也必须确保 `TIM2` 周期明显大于 `300ms`。
2. 若后续改变 `FS`、触发模式或滤波链配置，必须先更新本节公式和常量，再修改 `TIM2`。
3. 调试日志和后续实现文档中，必须明确记录当前采用的 `FS`、`T_TIM2_PERIOD_US` 和对应的约束依据。

### 6.4 TIM2 `PSC / ARR` 推荐值

若第一版沿用仓库当前常见时钟树口径：

1. `SYSCLK = 16MHz`
2. `HCLK = 4MHz`
3. `PCLK1 = 4MHz`
4. `TIM2` 输入时钟按 `4MHz` 计算

则建议采用如下定时器参数：

```c
#define AFE_TIM2_INPUT_CLK_HZ             (4000000u)
#define AFE_TIM2_COUNTER_CLK_HZ           (1000u)

#define AFE_TIM2_PSC                      (3999u)
#define AFE_TIM2_ARR                      (319u)
#define AFE_TIM2_TRGO_SOURCE              TIM_TRGOSource_Update

#define AFE_TIM2_PERIOD_REAL_US           (320000u)
```

推导如下：

1. `CK_CNT = 4000000 / (3999 + 1) = 1000Hz`
2. `TIM2` 计数步进为 `1ms`
3. 若按更新事件作为 `TRGO`，则推荐口径下周期约为 `(319 + 1) / 1000 = 320ms`
4. `320ms` 大于当前 `AFE_TIM2_PERIOD_TARGET_US = 310010us`

说明：

1. 本组参数优先考虑“实现简单、便于调试、明显满足当前时序约束”。
2. 第一版不建议为了贴近 `310010us` 而把 `PSC / ARR` 设得过于贴边。
3. 若后续实测 `AFE_DMA_SWITCH_RESERVE_US` 增大，或 `FS` 发生变化，则必须重新计算本节参数。
4. 若后续项目时钟树不再是 `TIM2 = 4MHz`，则本节数值必须整体重算，不得直接复用。

对应初始化建议如下：

```c
TIM_InitTypeDef TIM_InitStructure;

TIM_InitStructure.Period = AFE_TIM2_ARR;
TIM_InitStructure.Prescaler = AFE_TIM2_PSC;
TIM_InitStructure.ClockDivision = TIM_CKD_DIV1;
TIM_InitStructure.CounterMode = TIM_COUNTERMODE_UP;
TIM_InitStructure.AutoReloadPreload = ENABLE;

LHL_TIM_Init(pTIM2, &TIM_InitStructure);
LHL_TIM_SetOutputTrigger(pTIM2, AFE_TIM2_TRGO_SOURCE);
```

### 6.5 一个完整循环的定义

一个完整循环定义为：

1. 先执行步骤一，获得“组 1 + 组 3”的同步结果。
2. 再执行步骤二，获得“组 2 + 组 3”的同步结果。

该完整循环记为一帧 `Frame`。

### 6.6 推荐时序

推荐顺序如下：

1. 系统初始化完成后，`DMA0` 和 `DMA1` 均已装入首个 TCD。
2. `TIM2` 周期到来，触发步骤一采样。
3. `ADC0_RDY` 触发 `DMA0` 取走双 ADC 数据。
4. `DMA0` 完成后链式触发 `DMA1`，把配置切到步骤二。
5. 等待下一个 `TIM2_TRGO`，触发步骤二采样。
6. `DMA0` 再次取走双 ADC 数据。
7. `DMA0` 链式触发 `DMA1`，把配置切回步骤一。
8. `DMA0` 在步骤二完成时产生一次主中断，通知 CPU 一帧完成。

### 6.7 为什么不采用 DMA 最后一拍直接写 START

第一版实现不采用“DMA 在切换完寄存器后直接写 `ADC_CONTROL_0.START` 自激发”的原因如下：

1. 高精度场景下，IEXC 切换后通常需要保留固定模拟建立时间，第一版按 `10us` 预留。
2. 用 `TIM2_TRGO` 统一定义采样时刻，可以把“切换”和“采样”明确分离。
3. 当 `FS = 10SPS` 且单次转换时，数字滤波建立时间已确认大于 `300ms`，更不适合在 DMA 切换完成后立刻自激发采样。
4. 这样更容易分析误差来源，也更利于后续调参。


## 7. DMAMUX 与 DMA 自动化工作流

### 7.1 DMAMUX 绑定规范

只绑定一条 ADC 请求链：

1. `DMAMUX.CH0 -> REQUEST_SOURCE_ADC0`

不绑定 `ADC1` 的原因如下：

1. `ADC0` 是同步主 ADC。
2. 在 `SIMU` 模式下，一次 `ADC0` 完成即可代表当拍双 ADC 结果已经就绪。
3. 只用一条 DMAMUX 请求线即可驱动整套 DMA 数据链，结构最简单。

### 7.2 DMA 通道职责

`DMA_CH0`：

1. 由 `ADC0` 数据就绪请求触发。
2. 从 AFE 寄存器区搬运双 ADC 的状态与数据。
3. 在每拍采样完成后链式触发 `DMA_CH1`。
4. 在完整一帧结束时对 CPU 产生中断。

`DMA_CH1`：

1. 不通过 DMAMUX 接外设请求。
2. 由 `DMA_CH0` 的 `Major Link` 激活。
3. 负责把配置从步骤一切到步骤二，或者从步骤二切回步骤一。


## 8. DMA0 结果搬运链设计

### 8.1 缓冲区规范

推荐定义如下帧缓存：

```c
typedef struct {
    ADC_DualData_t step1;
    ADC_DualData_t step2;
} AFE_SyncFrame_t;

typedef struct {
    AFE_SyncFrame_t frameA;
    AFE_SyncFrame_t frameB;
} AFE_SyncFrameBuffer_t;
```

说明：

1. `step1` 保存“组 1 + 组 3”的同步结果。
2. `step2` 保存“组 2 + 组 3”的同步结果。
3. `frameA / frameB` 用于乒乓缓存。

### 8.2 DMA0 源地址规范

DMA0 统一从以下地址开始读取：

```c
&pADC->IO_CONTROL_IOUT
```

采用与仓库双 ADC DMA 例程一致的双 ADC 打包方式，读取：

1. `ADC_STATUS_0`
2. `ADC_DATA_0`
3. `ADC_STATUS_1`
4. `ADC_DATA_1`

以及对应的占位字段，落入 `ADC_DualData_t`。

地址推导说明：

1. 以 `IO_CONTROL_IOUT` 为起点时，首个 `16 Byte` 数据块覆盖：
   - `IO_CONTROL_IOUT`
   - `IO_CONTROL_VBIAS`
   - `ADC_STATUS_0`
   - `ADC_DATA_0`
2. 按参考手册和设备头文件定义，下一组需要落入 `ADC_DualData_t` 后半段的寄存器窗口起点为 `ADC_0_LO_COMPARATOR`，其后依次是：
   - `ADC_0_LO_COMPARATOR`
   - `ADC_STATUS_1`
   - `ADC_DATA_1`
   - `INTERRUPT_CONTROL_1`
3. 从 `IO_CONTROL_IOUT` 到 `ADC_0_LO_COMPARATOR` 的地址差为：
   - `0x40 - 0x10 = 0x30 = 48 Byte`
4. 由于 `Data_Width = DMA_DATA_WIDTH_16B`，单次源块宽度为 `16 Byte`，因此：
   - `48 / 16 = 3`
5. 所以 `Src_Interval_Factor = 3` 的含义是：DMA 读完第一个 `16 Byte` 源块后，源地址再跨过 `3 × 16 Byte` 的距离，正好跳到第二个目标寄存器窗口。
6. 该配置不是按“寄存器个数”计算，而是按“源块字节宽度”与“两个目标窗口的地址差”计算。

### 8.3 DMA0 TCD 链规范

`DMA0` 使用 `Scatter-Gather` 模式，定义 4 个 TCD：

| TCD | 目标缓冲区 | 采样语义 | 中断 |
|---|---|---|---|
| `DMA0_TCD0` | `frameA.step1` | 步骤一结果 | 关 |
| `DMA0_TCD1` | `frameA.step2` | 步骤二结果 | 开 |
| `DMA0_TCD2` | `frameB.step1` | 步骤一结果 | 关 |
| `DMA0_TCD3` | `frameB.step2` | 步骤二结果 | 开 |

### 8.4 DMA0 TCD 行为规范

每个 `DMA0_TCDx` 均满足：

1. `Mode = DMA_SCATTER_GATHER_MODE`
2. `Request = DMA_HARDWARE_REQUEST`
3. `Direction = DMA_PERIPH_TO_MEMORY`
4. `Data_Width = DMA_DATA_WIDTH_16B`
5. `Data_Size = 2`
6. `Repetition = 1`
7. `Trans_Mode = DMA_INTERVAL_TRANSMISSION`
8. `Src_Interval_Factor = 3`
9. `Dest_Interval_Factor = 1`
10. `Chaining = TO_DMA_CHANNEL_1`

说明：

1. `Data_Width = 16B` 且 `Data_Size = 2` 时，一拍完成 32 字节搬运，正好对应一个 `ADC_DualData_t`。
2. `Trans_Mode = DMA_INTERVAL_TRANSMISSION` 时，DMA 驱动会按 `SOFF = Data_Width字节数 × Src_Interval_Factor` 计算源地址步进。
3. `Src_Interval_Factor = 3` 对应的实际源地址步进量为 `16 Byte × 3 = 48 Byte`，正好把源地址从 `IO_CONTROL_IOUT` 跳到 `ADC_0_LO_COMPARATOR` 所在窗口。
4. `Dest_Interval_Factor = 1` 表示结果缓冲区按自然顺序连续写入。
5. `Repetition = 1` 表示一个 TCD 只对应一步采样结果。
6. `Chaining = TO_DMA_CHANNEL_1` 表示每拍采样完成后，都要触发一次 `DMA1` 去装载下一步脚本。


## 9. DMA1 配置切换链设计

### 9.1 运行时允许切换的内容

本规范只允许 `DMA1` 改写以下寄存器：

1. `AFE.IEXC_RANGE`
2. `AFE.IEXC_CTRL`
3. `ADC.ADC_CONTROL_1`
4. `ADC.CHANNEL_CFG_1`

其中：

1. `IEXC_RANGE` 两路都固定为 `200uA`，主要用于保证脚本完整性。
2. 真正变化的是 `IEXC1_CHAN` 和 `CHANNEL_CFG_1`。
3. `ADC_CONTROL_0` 与 `CHANNEL_CFG_0` 在稳态运行中不允许切换。

### 9.2 配置脚本结构建议

推荐定义如下脚本结构：

```c
typedef struct {
    uint32_t iexc_range;
    uint32_t iexc_ctrl;
    uint32_t adc1_control;
    uint32_t adc1_channel_cfg;
} AFE_StepScript_t;
```

推荐准备两份脚本：

1. `script_step1`
2. `script_step2`

其中：

`script_step1` 表示“下一拍应执行步骤一”：

1. `IEXC0 = AIN3, 200uA`
2. `IEXC1 = AIN2, 200uA`
3. `ADC1 = AIN0-AIN1`

`script_step2` 表示“下一拍应执行步骤二”：

1. `IEXC0 = AIN3, 200uA`
2. `IEXC1 = AIN5, 200uA`
3. `ADC1 = AIN7-AIN8`

### 9.3 DMA1 TCD 链规范

`DMA1` 使用 `Scatter-Gather` 模式，定义 4 个 TCD：

| TCD | 任务 | 下一跳 |
|---|---|---|
| `DMA1_TCD0` | 写 `script_step2.iexc_*` | `DMA1_TCD1` |
| `DMA1_TCD1` | 写 `script_step2.adc1_*` | 预装 `DMA1_TCD2`，等待下次外部激活 |
| `DMA1_TCD2` | 写 `script_step1.iexc_*` | `DMA1_TCD3` |
| `DMA1_TCD3` | 写 `script_step1.adc1_*` | 预装 `DMA1_TCD0`，等待下次外部激活 |

### 9.4 DMA1 两两成组的运行逻辑

`DMA1` 每次只在 `DMA0` 链式触发后执行一组内部切换：

1. 步骤一采完后：
   - `DMA1_TCD0` 写入步骤二的 `IEXC` 配置。
   - `DMA1_TCD1` 写入步骤二的 `ADC1` 配置。
   - 完成后停住，并预装 `DMA1_TCD2`。

2. 步骤二采完后：
   - `DMA1_TCD2` 写入步骤一的 `IEXC` 配置。
   - `DMA1_TCD3` 写入步骤一的 `ADC1` 配置。
   - 完成后停住，并预装 `DMA1_TCD0`。

这样可以保证：

1. 采样结果总是在“上一拍配置”下获得。
2. DMA1 只为“下一拍”准备脚本。
3. 切换与采样之间天然隔着一个 `TIM2` 周期，便于留出建立时间。


## 10. CPU 介入策略

### 10.1 CPU 允许介入的时机

CPU 只允许在以下时机介入：

1. 初始化阶段。
2. `DMA0` 在步骤二完成时产生主中断。
3. 故障或超时处理。

### 10.2 CPU 中断职责

`DMA0` 的帧完成中断中，CPU 只做以下事情：

1. 清除 DMA pending。
2. 判断当前完成的是 `frameA` 还是 `frameB`。
3. 置位“新帧可用”标志。
4. 可选读取 `DMA_ES / DMA_ERR / ADC ERROR_STATUS` 做错误诊断。
5. 若启用运行期日志，只允许置位日志请求标志或缓存待打印摘要，不允许在 ISR 内直接执行格式化串口输出。

CPU 明确不做以下事情：

1. 不在 ISR 中切换 `ADC1` 通道。
2. 不在 ISR 中切换 `IEXC`。
3. 不在 ISR 中手工启动下一拍采样。
4. 不在 ISR 中逐点打印串口。

### 10.3 运行期日志输出通道规范

第一版允许增加运行期日志能力，但必须固定采用 `pUART0` 作为默认日志输出口。

推荐实现口径如下：

```c
#define AFE_RUNTIME_LOG_ENABLE            (1u)
#define AFE_RUNTIME_LOG_UART              pUART0
#define AFE_RUNTIME_LOG_BAUDRATE          (115200u)

#define AFE_RUNTIME_LOG_INIT_ENABLE       (1u)
#define AFE_RUNTIME_LOG_FRAME_ENABLE      (1u)
#define AFE_RUNTIME_LOG_ERROR_ENABLE      (1u)

#define AFE_RUNTIME_LOG_ISR_PRINTF        (0u)
#define AFE_RUNTIME_LOG_FLOAT_PRINTF      (0u)
```

串口初始化建议如下：

1. GPIO 复用采用 `P0.1 -> SIN0`、`P0.2 -> SOUT0`
2. 通过官方 API `LHL_UART_Init(pUART0, &UART_InitStructure)` 完成初始化
3. `printf` 路径依赖 `lh32m0xx_lhl.h` 中定义 `LHL_UART_PRINTF pUART0`

### 10.4 运行期日志行为约束

为避免破坏 DMA 驱动的同步采样主链，运行期日志必须遵守以下约束：

1. 初始化日志允许打印一次外设配置摘要。
2. 正常运行日志只允许在“整帧完成”后由主循环输出，不允许每拍都打印。
3. 错误日志允许在故障处理路径输出，但应先停 `TIM2` 和 DMA，再打印诊断信息。
4. ISR 中只允许置位标志、缓存缓冲区索引、步骤号、错误码等轻量状态。
5. ISR 中禁止直接调用 `printf` 或任何逐字符阻塞发送逻辑。
6. 第一版默认不建议打印浮点格式；优先输出原始码值、步骤号、缓冲区编号、错误寄存器和整数工程量。
7. 若后续确需打印电压值，建议先在主循环中换算成整数 `uV / mV`，再输出定点格式文本。

### 10.5 堆栈与库配置约束

启用 `pUART0` 运行期日志后，必须同时约束启动文件中的栈大小。

推荐常量如下：

```c
#define AFE_STACK_SIZE_MIN_BYTES          (0x800u)
#define AFE_STACK_SIZE_RECOMMEND_BYTES    (0x1000u)
#define AFE_HEAP_SIZE_BYTES               (0x0000u)
```

说明：

1. 仓库当前 `Device/LH32M0G3x/KEIL/startup_lh32m0g3x.s` 默认 `Stack_Size = 0x800`，即 `2048 Byte`。
2. 第一版若启用基础日志且避免浮点 `printf`，则栈大小不得小于 `0x800`。
3. 若启用较长格式化日志、错误上下文打印或浮点 `printf`，建议把栈提升到 `0x1000`。
4. 若后续启用更复杂的日志格式化路径，应在联调时检查是否出现栈溢出或异常 HardFault。
5. 当前第一版不依赖堆内存，仍建议保持 `Heap_Size = 0`，除非后续日志实现显式引入动态内存。


## 11. 关键寄存器配置要点

### 11.1 ADC 通道寄存器

`CHANNEL_CFG_0`：

1. 固定 `AINP = AIN4`
2. 固定 `AINM = AVSS`

`CHANNEL_CFG_1`：

1. 步骤一：`AINP = AIN0`，`AINM = AIN1`
2. 步骤二：`AINP = AIN7`，`AINM = AIN8`

对应位域：

1. `ADC_SUBSYS_USER_CHANNEL_CFG_0_AINP_Pos`
2. `ADC_SUBSYS_USER_CHANNEL_CFG_0_AINM_Pos`
3. `ADC_SUBSYS_USER_CHANNEL_CFG_1_AINP_Pos`
4. `ADC_SUBSYS_USER_CHANNEL_CFG_1_AINM_Pos`

### 11.2 IEXC 寄存器

`IEXC_RANGE`：

1. `IEXC0_RANGE = EXC_CURRENT_200uA`
2. `IEXC1_RANGE = EXC_CURRENT_200uA`

`IEXC_CTRL`：

1. `IEXC0_EN = 1`
2. `IEXC1_EN = 1`
3. `IEXC0_CHAN = AIN3`
4. `IEXC1_CHAN = AIN2` 或 `AIN5`
5. `IEXC_RES` 按系统精度预算选择内部或外部电阻

对应位域：

1. `AFE_IEXC_RANGE_IEXC0_RANGE_Msk`
2. `AFE_IEXC_RANGE_IEXC1_RANGE_Msk`
3. `AFE_IEXC_CTRL_IEXC0_CHAN_Msk`
4. `AFE_IEXC_CTRL_IEXC1_CHAN_Msk`
5. `AFE_IEXC_CTRL_IEXC0_EN_Msk`
6. `AFE_IEXC_CTRL_IEXC1_EN_Msk`

### 11.3 ADC 控制寄存器

`ADC_CONTROL_0`：

1. `MODE = SINGLE`
2. `TRIG_SRC_SEL = HARDWARE`
3. `SIMU = 1`

`ADC_CONTROL_1`：

1. `MODE = SINGLE`
2. `TRIG_SRC_SEL = HARDWARE`

对应位域：

1. `ADC_SUBSYS_USER_ADC_CONTROL_0_MODE_Pos`
2. `ADC_SUBSYS_USER_ADC_CONTROL_0_TRIG_SRC_SEL_Pos`
3. `ADC_SUBSYS_USER_ADC_CONTROL_0_SIMU_Msk`
4. `ADC_SUBSYS_USER_ADC_CONTROL_1_MODE_Pos`
5. `ADC_SUBSYS_USER_ADC_CONTROL_1_TRIG_SRC_SEL_Pos`

### 11.4 DMA 相关寄存器

1. `DMA_MODE` 中使能 `ADC0` 与 `ADC1` 的 DMA 请求位。
2. `DMAMUX.CHCFG0` 绑定 `REQUEST_SOURCE_ADC0`。
3. `DMA_DESN_DLASTSGA` 指向下一个 TCD，必须满足 32 字节对齐。
4. `DMA_DESN_CSR.ESG` 用于散聚模式。
5. `DMA_DESN_CSR.MAJORELINK` 用于 `DMA0 -> DMA1` 链式触发。


## 12. 双极性与单极性配置建议

### 12.1 ADC1 建议

组 1 和组 2 都是差分采样，第一版统一建议：

1. `ADC1 = 双极性`

原因如下：

1. 差分传感器常常围绕零点上下摆动。
2. 双极性更适合高精度差分输入的通用场景。
3. 可减少后续量程判断分支。

### 12.2 ADC0 建议

组 3 是 `AIN4 - AGND` 单端采样，默认建议：

1. 信号确定不会小于地，`ADC0 = 单极性`

第一版实现建议如下：

1. 有明确负向输入需求，采用 `ADC0 = 单极性`



## 13. 内存与对齐要求

以下对象必须显式对齐：

1. `DMA_DES_N_TypeDef TCD_List[]` 必须 `__ALIGN(32)`
2. 帧缓存建议 `__ALIGN(128)`
3. 配置脚本数组建议 `__ALIGN(32)` 或更高

说明：

1. DMA `Scatter-Gather` 的 `DLASTSGA` 指针要求 32 字节边界。
2. 结果缓冲区按较大边界对齐，可降低后续地址计算与调试复杂度。


## 14. 错误处理规范

运行时至少检查以下故障源：

1. `DMA_ES`
2. `DMA_ERR`
3. `ADC ERROR_STATUS`
4. `ADC_STATUS_0.ERROR_FLAG`
5. `ADC_STATUS_1.ERROR_FLAG`

如果检测到异常：

1. 停止 `TIM2`
2. 停止 DMA 通道
3. 记录当前步骤号、当前 TCD 编号、当前缓冲区索引
4. 保留最近一帧原始数据供调试


## 15. 第一版实现边界

第一版代码实现必须满足以下边界：

1. 只在 `Example/LanShi` 目录下新增和修改文件。
2. 先落地本文档定义的主方案，不同时兼容多种触发源。
3. 第一版先实现固定节拍连续循环，不加入运行时动态重配置接口。
4. 第一版先实现 DMA 帧完成通知，不引入 RTOS 任务调度。
5. 后续代码应尽量优先调用 `C:\LH32M0G\lh32m0g3x-peripherals\Drivers\LHL\LH32M0G3x` 提供的官方 `LHL_*` API 完成外设配置与控制，仅在官方 API 无法覆盖目标功能时，才允许直接写寄存器。


## 16. 后续代码实现建议顺序

后续代码建议按以下顺序推进：

1. 建立 `TIM2 + XLINK + ADC0/ADC1 SIMU` 的最小同步单拍链。
2. 加入 `IEXC0/IEXC1` 的静态配置。
3. 加入 `DMA0` 双 ADC 结果搬运。
4. 加入 `DMA1` 两步切换脚本。
5. 加入帧中断与双缓冲。
6. 最后补齐串口日志、错误处理与验证用例。


## 17. 本文档的实现口径

后续 `Example/LanShi` 下的代码、说明文档和调试日志，均应以本文档为唯一实现口径。若后续发现需要偏离本文档，应先更新本文档，再修改代码。

后续实现时，建议优先采用如下官方 API 入口：

1. `TIM2`：`LHL_TIM_Init`、`LHL_TIM_SetOutputTrigger`、`LHL_TIM_Start`、`LHL_TIM_Stop`
2. `XLINK`：`LHL_XLINK_Init`
3. `ADC`：`LHL_ADC_Init`、`LHL_ADC_SetSync`、`LHL_ADC_DMACmd`
4. `DMAMUX`：`LHL_DMAMUX_Init`
5. `DMA`：`LHL_DMA_Init`、`LHL_DMA_Start`、`LHL_DMA_ITConfig`
6. `UART0`：`LHL_UART_Init`

若后续实现中发现某个寄存器字段无法通过上述 API 完成，应先在代码注释中注明“为何 API 不足以覆盖当前需求”，再进行最小范围的直接寄存器访问。
