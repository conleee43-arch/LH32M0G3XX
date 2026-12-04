# 3线高边参考RTD温度检测与断线检测原理分析

依据当前项目代码（主要是 `rtd_measurement.c`、`rtd_measurement.h` 和 `main.c`），关于3线高边参考RTD温度检测的实现细节以及断线（Wire Break）检测原理的详细梳理如下：

## 1. 3线高边参考检测温度原理

### 1.1 硬件配置与初始化
- **ADC与参考电压**：采用 `ADC_0` 进行差分采样。ADC配置为单次转换模式、12.5 SPS采样率、PGA增益为1、双极性（Bipolar）输出模式。系统关闭了内部基准电压，采用外部参考（`ADC_REF_REFP_to_REFN`），外部参考电阻 `APP_REFERENCE_RESISTOR_OHMS` 设定为 2210 Ω。
- **激励电流（IEXC）**：为了避免每次轮询时启停导致的电压突变和欠压（UV）误报警，代码在初始化（`RtdMeasurement_Init`）时固定开启双路激励电流（SRC0 和 SRC1）。两路电流均配置为 250uA，分别从引脚 `AIN4` 和 `AIN5` 输出。
- **测量通道**：ADC正相输入（AINP）配置为 `AIN0`，负相输入（AINM）配置为 `AIN1`。

### 1.2 温度测量过程
在 `main.c` 中，主循环每隔 1000ms 调用一次 `RtdMeasurement_Poll()`。其内部调用了单通道测量接口 `RtdMeasurement_Channel()`，流程如下：
1. **稳定建立与假读**：如果是上电后的首次测量（`g_startup_warmup_pending`为真），会进行 20ms（`APP_ROUTE_EXTENDED_SETTLING_MS`）的建立时间等待，并进行一次 Dummy Read（假读）以丢弃不稳定数据，确保后续ADC转换结果准确。
2. **数据读取**：调用 `APP_ReadSingleSample` 发起单次ADC转换。轮询等待转换完成后，读取24位的ADC原始码值（`raw_code`）以及硬件错误状态寄存器（提取过压/欠压等标志位 `pADC->ERROR_STATUS`），同时通过符号扩展函数 `APP_SignExtend24` 将24位数据转换为32位有符号整数（`code_signed`）。
3. **故障诊断**：将获取的错误状态寄存器和有符号码值传入 `APP_DiagnoseSample`，进行硬件断线或异常状态诊断（具体逻辑见下文）。
4. **阻值计算**：若诊断无故障（`RTD_MEASUREMENT_FAULT_NONE`），则根据比例测量（Ratiometric）原理，由ADC码值直接计算RTD阻值。代码中的计算公式为：
   $$ R_{RTD} = \frac{Code \times R_{REF}}{2^{23} \times PGA} $$
   对应代码片段：`code * APP_REFERENCE_RESISTOR_OHMS / ((float)(1UL << 23) * (float)gain)`。
5. **温度转换与状态判定**：得到电阻后，调用 `CalTemByRes`（基于PT100的查找表或公式）将阻值转换为摄氏温度。随后判断测得温度是否在PT100的合法范围（-200°C ~ 850°C）内，更新温度状态（正常、超限下溢、超限上溢），最终通过日志打印结果。

---

## 2. 断线检测（Hardware Diagnostics）原理

断线检测逻辑完全集中在 `APP_DiagnoseSample` 函数中。
其核心原理是利用**芯片内部引脚的过压（OV）/ 欠压（UV）异常检测**，结合 **ADC数据是否达到满量程（Full Scale）边界** 来判断三根接线中究竟是哪一根发生了断路。

代码中定义了判断ADC是否接近满偏的阈值条件：
- **正满偏（near_pos）**：`code_signed >= 98% * 正满量程`
- **负满偏（near_neg）**：`code_signed <= -98% * 正满量程`

通过识别这几个特征状态，代码对断线情况进行了如下区分：

### 2.1 高边断线 (High-side open / Wire 1 断线)
- **物理原理**：Wire 1 连接 AIN0(+) 和 激励电流源 IEXC0(AIN4)。当这根线断开时，注入的 250uA 激励电流失去了流向 RTD 和地（GND）的回流路径，导致该节点的电荷堆积，电压被迅速拉高至接近电源电压（AVDD）。此时 ADC的差分输入（$V_{AINP} - V_{AINM}$）变为极大的正偏电压。
- **代码判断条件**：
  ```c
  if ((near_pos != 0U) && (ainp_ov != 0U))
  ```
  即：**ADC数据达到满正偏** 且 **AINP引脚检测到过压（OV）**。
- **诊断结果**：返回 `RTD_MEASUREMENT_FAULT_OPEN_POS`（打印为 `OPEN_POS`）。

### 2.2 低边断线 (Low-side open / Wire 2 断线)
- **物理原理**：Wire 2 连接 AIN1(-) 和 激励电流源 IEXC1(AIN5)。当 Wire 2 断开时，注入的 250uA 激励电流失去回路，导致 AIN1 节点电压被拉高至 AVDD。此时 ADC的差分输入（$V_{AINP} - V_{AINM}$）变为极大的负偏电压。
- **代码判断条件**：
  ```c
  if ((near_neg != 0U) && (ainm_ov != 0U))
  ```
  即：**ADC数据达到满负偏** 且 **AINM引脚检测到过压（OV）**。
- **诊断结果**：返回 `RTD_MEASUREMENT_FAULT_OPEN_NEG`（打印为 `OPEN_NEG`）。

### 2.3 公共端断线 (Common open / Wire 3 断线)
- **物理原理**：Wire 3 是整个 RTD 电桥的公共回流端（接GND）。当 Wire 3 断开时，两路 250uA 的激励电流均被阻断，失去了流向 GND 的回流路径。由于两路电流都在持续注入，这导致 AIN0 和 AIN1 的电压同时被拉高到 AVDD。
- **代码判断条件**：
  ```c
  if ((ainp_ov != 0U) && (ainm_ov != 0U))
  ```
  即：**AINP 引脚检测到过压（OV）** 且 **AINM 引脚也检测到过压（OV）**。
- **诊断结果**：返回 `RTD_MEASUREMENT_FAULT_OPEN_COMMON`（打印为 `OPEN_COMMON`）。

### 2.4 后备诊断逻辑（防漏网之鱼）
为了保证在极限情况下也能拦截并上报断线异常，代码在上述严苛判断之后，引入了宽松的后备（兜底）逻辑：
- 如果没有触发上面的联合条件，但发现 **AINP 过压 或者 ADC达到满正偏**，依然判定为高边断线（`OPEN_POS`）。
- 如果发现 **AINM 过压 或者 ADC达到满负偏**，依然判定为低边断线（`OPEN_NEG`）。
- 如果发生了其他错误（如 CRC错误、PGA过压、PGA欠压等，只要 `error_status != 0`），则报出 `RTD_MEASUREMENT_FAULT_ADC_ABNORMAL`。
