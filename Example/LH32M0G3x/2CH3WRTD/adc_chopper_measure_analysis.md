# adc_chopper_measure.c 文件函数分析

## 核心功能概述

该文件实现了 **2通道3线RTD（热电阻）测量系统**，采用**斩波测量技术**（Chopper Measurement）来提高测量精度，主要用于测量PT100温度传感器。

## 主要函数分析

### 1. 初始化与配置函数

#### `ADC_ChopperMeasure_Init()`
- **功能**：初始化ADC测量系统
- **流程**：
  1. 输出启动日志
  2. 复位ADC0和ADC1
  3. 初始化参考电压
  4. 初始化RTD校准
  5. 初始化每个RTD通道
  6. 配置ADC错误检测
  7. 停止激励电流
- **返回值**：成功返回1，失败返回0

#### `APP_LogStartup()`
- **功能**：输出系统启动信息，包括参考电压、通道配置等

#### `APP_InitReference()`
- **功能**：初始化参考电压
- **配置**：关闭内部参考电压和VDRIVE
- **返回值**：成功返回1，失败返回0

#### `APP_InitRtdChannel(App_RtdChannel_t* channel)`
- **功能**：初始化单个RTD通道
- **参数**：通道配置结构体指针
- **返回值**：成功返回1，失败返回0

### 2. 测量控制函数

#### `ADC_ChopperMeasure_PollAllCalibrated(uint32_t sample_index)`
- **功能**：轮询测量所有校准后的RTD通道
- **参数**：采样索引
- **流程**：
  1. 遍历所有RTD通道
  2. 调用`APP_MeasureRtdChannel`进行测量
  3. 根据测量结果输出相应日志

#### `APP_MeasureRtdChannel(App_RtdChannel_t* channel, App_RtdMeasurement_t* measurement)`
- **功能**：测量单个RTD通道
- **参数**：
  - channel：通道配置
  - measurement：测量结果存储
- **流程**：
  1. 第一步测量：设置激励电流路径1 → 读取ADC值 → 诊断
  2. 第二步测量：设置激励电流路径2 → 读取ADC值 → 诊断
  3. 合并两步诊断结果，判断故障类型
  4. 计算平均代码值和电压
  5. 计算原始电阻值
  6. 应用校准参数
  7. 计算温度值
  8. 判断温度是否在范围内
- **返回值**：测量状态（OK/超时）

#### `APP_SetExcitationRoute(IEXC_CHANNEL_t src0_channel, IEXC_CHANNEL_t src1_channel)`
- **功能**：设置激励电流路径
- **参数**：两个激励电流通道
- **流程**：
  1. 停止双通道激励电流
  2. 分别启动两个单通道激励电流
  3. 等待路径稳定

#### `APP_WaitForRouteSettling()`
- **功能**：等待激励电流路径稳定
- **实现**：通过空循环延迟

#### `APP_ReadSingleSample(App_RtdChannel_t* channel, uint32_t* raw_code, uint32_t* error_status, float* voltage_mv)`
- **功能**：读取单个ADC采样值
- **参数**：
  - channel：通道配置
  - raw_code：原始ADC代码
  - error_status：错误状态
  - voltage_mv：转换后的电压值
- **返回值**：成功返回1，失败返回0

### 3. 数据处理函数

#### `APP_SignExtend24(uint32_t raw_code)`
- **功能**：将24位ADC代码符号扩展为32位
- **参数**：原始ADC代码
- **返回值**：符号扩展后的32位值

#### `APP_CalculateRTDResistance(float averaged_code, App_RtdChannel_t* channel)`
- **功能**：计算RTD电阻值
- **参数**：
  - averaged_code：平均ADC代码
  - channel：通道配置
- **返回值**：RTD电阻值（欧姆）

#### `APP_FormatMillivolts(float voltage_mv)`
- **功能**：格式化电压值为整数和小数部分
- **参数**：电压值（毫伏）
- **返回值**：格式化后的电压结构体

### 4. 故障诊断函数

#### `APP_IsNearPositiveFullScale(int32_t code_signed)`
- **功能**：判断ADC代码是否接近正满量程
- **参数**：带符号的ADC代码
- **返回值**：接近返回1，否则返回0

#### `APP_IsNearNegativeFullScale(int32_t code_signed)`
- **功能**：判断ADC代码是否接近负满量程
- **参数**：带符号的ADC代码
- **返回值**：接近返回1，否则返回0

#### `APP_DiagnoseStep(App_RtdChannel_t* channel, uint32_t error_status, int32_t code_signed)`
- **功能**：诊断单步测量的故障
- **参数**：
  - channel：通道配置
  - error_status：错误状态
  - code_signed：带符号的ADC代码
- **返回值**：故障诊断结果

#### `APP_MergeStepDiagnosis(App_RtdMeasurement_t* measurement)`
- **功能**：合并两步测量的诊断结果
- **参数**：测量结果结构体
- **返回值**：最终故障类型

### 5. 日志输出函数

#### `APP_LogMeasurement(uint32_t sample_index, App_RtdChannel_t* channel, App_RtdMeasurement_t* measurement)`
- **功能**：输出测量结果日志
- **参数**：
  - sample_index：采样索引
  - channel：通道配置
  - measurement：测量结果

#### `APP_LogFault(uint32_t sample_index, App_RtdChannel_t* channel, App_RtdMeasurement_t* measurement)`
- **功能**：输出故障信息日志
- **参数**：
  - sample_index：采样索引
  - channel：通道配置
  - measurement：测量结果

#### `APP_LogFailure(uint32_t sample_index, App_RtdChannel_t* channel, App_RtdMeasurement_t* measurement, App_MeasureStatus_t status)`
- **功能**：输出测量失败信息日志
- **参数**：
  - sample_index：采样索引
  - channel：通道配置
  - measurement：测量结果
  - status：测量状态

#### `APP_GetFaultName(App_RtdFaultType_t fault_type)`
- **功能**：获取故障类型的名称
- **参数**：故障类型
- **返回值**：故障名称字符串

#### `APP_GetStepDiagnosisName(App_StepDiagnosis_t step_diag)`
- **功能**：获取步骤诊断结果的名称
- **参数**：诊断结果
- **返回值**：诊断名称字符串

#### `APP_GetFaultSideName(App_RtdChannel_t* channel, App_RtdFaultType_t fault_type)`
- **功能**：获取故障侧的名称
- **参数**：
  - channel：通道配置
  - fault_type：故障类型
- **返回值**：故障侧名称字符串

## 技术实现要点

1. **斩波测量技术**：通过两次不同的激励电流路径测量，消除偏移误差
2. **故障检测**：能够检测开路（正极、负极、公共端）和ADC异常
3. **校准系统**：应用校准参数提高测量精度
4. **温度转换**：使用PT100分度表进行电阻到温度的转换
5. **实时日志**：输出详细的测量数据和故障信息

## 应用场景

该代码适用于需要高精度温度测量的工业控制系统，特别是使用PT100热电阻传感器的场合，如：
- 工业过程控制
- 温度监测系统
- 实验室设备
- 医疗设备

## 关键技术参数

- **激励电流**：250μA
- **参考电阻**：2210Ω
- **温度范围**：-200℃ ~ 850℃
- **ADC分辨率**：22位
- **采样率**：12.5SPS
- **通道数**：2通道

## 数据结构

### 枚举类型

| 枚举名 | 描述 |
|--------|------|
| `App_MeasureStatus_t` | 测量状态（OK/步骤1超时/步骤2超时） |
| `App_StepDiagnosis_t` | 单步诊断结果（无/正极开路/负极开路/公共端开路/ADC异常） |
| `App_RtdFaultType_t` | RTD故障类型（无/正极开路/负极开路/公共端开路/ADC异常） |
| `App_TemperatureStatus_t` | 温度状态（正常范围内/低于范围/高于范围） |

### 结构体类型

| 结构体名 | 描述 |
|----------|------|
| `App_FixedMillivolts_t` | 固定格式的毫伏值（整数部分/小数部分/是否为负） |
| `App_RtdChannel_t` | RTD通道配置（名称/校准索引/ADC配置/激励电流通道等） |
| `App_RtdMeasurement_t` | RTD测量结果（原始代码/电压/电阻/温度/故障信息等） |

## 代码优化建议

1. **错误处理增强**：
   - 增加更详细的错误代码和处理机制
   - 考虑添加自动恢复机制

2. **性能优化**：
   - 优化`APP_WaitForRouteSettling()`的延迟实现，使用定时器而非空循环
   - 考虑使用DMA方式进行ADC数据采集

3. **可配置性**：
   - 将关键参数（如激励电流、参考电阻等）移至配置文件
   - 增加通道配置的灵活性

4. **鲁棒性**：
   - 添加更多的输入验证
   - 增加测量数据的滤波处理

5. **代码可读性**：
   - 增加更多的注释说明
   - 拆分长函数为更小的函数

## 总结

`adc_chopper_measure.c`文件实现了一个功能完整、精度较高的2通道RTD测量系统。通过斩波测量技术和故障诊断机制，它能够提供可靠的温度测量数据，并在出现故障时及时报警。该实现充分利用了LH32M0G3x芯片的ADC和IEXC（激励电流）功能，为工业温度测量应用提供了一个理想的解决方案。