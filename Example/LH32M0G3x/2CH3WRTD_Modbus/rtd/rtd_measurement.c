/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 * 说明：本文件实现双通道三线制 RTD 的双 IEXC 切流测量、故障诊断与日志输出。
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "rtd_measurement.h"
#include "rtd_calibrate.h"
#include "pt100.h"
#include "nvr/nvr_params.h"

#include "lh32m0xx_lhl.h"
#include "log/log.h"

/* Private define ------------------------------------------------------------*/
/* 与头文件保持一致的本地别名，便于统一调整测量参数。 */
#define APP_RTD_CHANNEL_COUNT        RTD_MEASUREMENT_CHANNEL_COUNT
#define APP_ADC_TIMEOUT              RTD_MEASUREMENT_ADC_TIMEOUT
/* 三线制 RTD 采用双激励电流源，每路 250uA。 */
#define APP_IEXC_CURRENT_UA          250.0f
/* 正常切路只做很短的 NOP 建立时间；异常后下一次切路延长等待时间。 */
#define APP_ROUTE_SHORT_SETTLING_LOOPS   1600U
#define APP_ROUTE_EXTENDED_SETTLING_MS   20U
/* 外部基准电阻与对应参考电压，用于把 ADC 码值换算成 RTD 电阻。 */
#define APP_REFERENCE_RESISTOR_OHMS  2210.0f
#define APP_REFERENCE_MV             ((APP_IEXC_CURRENT_UA * 2.0f * APP_REFERENCE_RESISTOR_OHMS) / 1000.0f)
#define APP_PT100_MIN_TEMP_C         RTD_MEASUREMENT_PT100_MIN_TEMP_C
#define APP_PT100_MAX_TEMP_C         RTD_MEASUREMENT_PT100_MAX_TEMP_C
/* ADC 输出为 24bit 双极性码，这里使用 22bit 满量程阈值辅助判故障。 */
#define APP_ADC_FULL_SCALE_CODE      ((int32_t)((1UL << 22) - 1U))
#define APP_ADC_NEAR_FULL_SCALE_PERCENT  98U
#define APP_ADC_POSITIVE_FAULT_THRESHOLD \
                                     ((APP_ADC_FULL_SCALE_CODE * (int32_t)APP_ADC_NEAR_FULL_SCALE_PERCENT) / 100)
#define APP_ADC_NEGATIVE_FAULT_THRESHOLD \
                                     (-APP_ADC_POSITIVE_FAULT_THRESHOLD)
#define APP_ADC0_ERROR_MASK          (ADC_ERROR_MEM_CRC | ADC0_ERROR_PGA_OV | \
                                     ADC0_ERROR_AINP_OV | ADC0_ERROR_AINP_UV | \
                                     ADC0_ERROR_AINM_OV | ADC0_ERROR_AINM_UV)
#define APP_ADC1_ERROR_MASK          (ADC_ERROR_MEM_CRC | ADC1_ERROR_PGA_OV | \
                                     ADC1_ERROR_AINP_OV | ADC1_ERROR_AINP_UV | \
                                     ADC1_ERROR_AINM_OV | ADC1_ERROR_AINM_UV)
#define APP_ADC_ALL_ERROR_MASK       (APP_ADC0_ERROR_MASK | APP_ADC1_ERROR_MASK)

static const uint32_t APP_BAUD_CODE_TO_BAUD[] = {
    1200U,
    2400U,
    4800U,
    9600U,
    14400U,
    19200U,
    38400U,
    56000U,
    57600U,
    115200U
};
#define APP_BAUD_CODE_MAX ((sizeof(APP_BAUD_CODE_TO_BAUD) / \
                            sizeof(APP_BAUD_CODE_TO_BAUD[0])) - 1U)

/* 统一把浮点值格式化成“整数 + 3 位小数”的打印格式。 */
typedef struct {
    uint32_t integer_part;
    uint32_t fractional_part;
    uint8_t is_negative;
} App_FixedMillivolts_t;

/* 描述每个 RTD 通道的 ADC、激励电流切换和故障位映射。 */
typedef struct {
    const char* name;
    uint32_t calibration_index;
    ADC_ID_t adc_id;
    ADC_InitTypeDef adc_init;
    IEXC_CHANNEL_t step1_src0_channel;
    IEXC_CHANNEL_t step1_src1_channel;
    IEXC_CHANNEL_t step2_src0_channel;
    IEXC_CHANNEL_t step2_src1_channel;
    uint32_t error_mask;
    uint32_t ainp_ov_mask;
    uint32_t ainm_ov_mask;
    uint32_t pga_ov_mask;
    const char* positive_side_name;
    const char* negative_side_name;
} App_RtdChannelConfig_t;

/* Private variable ----------------------------------------------------------*/
/* 静态通道表定义了两个 RTD 通道的物理接线和两步切流方向。 */
static App_RtdChannelConfig_t g_rtd_channels[APP_RTD_CHANNEL_COUNT] = {
    {
        "RTD0",
        RTD_CALIBRATE_CHANNEL_0,
        ADC_0,
        {
            ADC_MODE_SINGLE_CONVERSION,
            ADC_TRIGGER_SOFTWARE,
            ADC0_AINP_AIN7,
            ADC0_AINM_AIN8,
            ADC_PGA_GAIN_1,
            ADC_SPS_12P5,
            ADC_CODE_BIPOLAR,
            ADC_REF_REFP_to_REFN,
            ENABLE,
            ENABLE,
            DISABLE,
            0U,
            APP_REFERENCE_MV
        },
        EXC_CURRENT_AIN3,
        EXC_CURRENT_AIN2,
        EXC_CURRENT_AIN2,
        EXC_CURRENT_AIN3,
        APP_ADC0_ERROR_MASK,
        ADC0_ERROR_AINP_OV,
        ADC0_ERROR_AINM_OV,
        ADC0_ERROR_PGA_OV,
        "AIN7/AIN3",
        "AIN8/AIN2"
    },
    {
        "RTD1",
        RTD_CALIBRATE_CHANNEL_1,
        ADC_1,
        {
            ADC_MODE_SINGLE_CONVERSION,
            ADC_TRIGGER_SOFTWARE,
            ADC1_AINP_AIN9,
            ADC1_AINM_AIN10,
            ADC_PGA_GAIN_1,
            ADC_SPS_12P5,
            ADC_CODE_BIPOLAR,
            ADC_REF_REFP_to_REFN,
            ENABLE,
            ENABLE,
            DISABLE,
            0U,
            APP_REFERENCE_MV
        },
        EXC_CURRENT_AIN4,
        EXC_CURRENT_AIN5,
        EXC_CURRENT_AIN5,
        EXC_CURRENT_AIN4,
        APP_ADC1_ERROR_MASK,
        ADC1_ERROR_AINP_OV,
        ADC1_ERROR_AINM_OV,
        ADC1_ERROR_PGA_OV,
        "AIN9/AIN4",
        "AIN10/AIN5"
    }
};

/* 保存最近一次轮询的测量结果，供上层直接读取。 */
static RtdMeasurementResult_t g_rtd_results[APP_RTD_CHANNEL_COUNT];
/* 日志采样序号，每轮全通道轮询递增一次。 */
static uint32_t g_sample_counter = 0U;
/* 上一次切路如果已经出现故障，则下一次切路延长建立时间并执行 dummy read。 */
static uint8_t g_route_settling_required = 0U;
/* 上电后的第一次测量先做一次延长建立时间 + dummy read，滤掉首样本瞬态。 */
static uint8_t g_startup_warmup_pending = 0U;
/* 仅在首帧输出一次 warmup/NVR 诊断信息。 */
static uint8_t g_startup_diag_pending = 0U;

/* Private declaration -------------------------------------------------------*/
static void APP_LogStartup(void);
static void APP_LogStartupWarmupNvrState(void);
static uint8_t APP_InitReference(void);
static uint8_t APP_InitRtdChannel(App_RtdChannelConfig_t* channel);
static void APP_SetExcitationRoute(IEXC_CHANNEL_t src0_channel,
                                   IEXC_CHANNEL_t src1_channel,
                                   uint8_t extended_settling);
static void APP_WaitForRouteSettling(uint8_t extended_settling);
static uint8_t APP_ReadSingleSample(App_RtdChannelConfig_t* channel, uint32_t* raw_code, uint32_t* error_status, float* voltage_mv);
static uint8_t APP_ReadSettledSample(App_RtdChannelConfig_t* channel,
                                     uint8_t extended_settling,
                                     uint32_t* raw_code,
                                     uint32_t* error_status,
                                     float* voltage_mv);
static int32_t APP_SignExtend24(uint32_t raw_code);
static uint8_t APP_IsNearPositiveFullScale(int32_t code_signed);
static uint8_t APP_IsNearNegativeFullScale(int32_t code_signed);
static uint32_t APP_GetBaudFromCode(uint16_t baud_code);
static RtdStepDiagnosis_t APP_DiagnoseStep(App_RtdChannelConfig_t* channel,
                                           uint32_t error_status,
                                           int32_t code_signed);
static RtdFaultType_t APP_MergeStepDiagnosis(RtdMeasurementResult_t* measurement);
static float APP_CalculateRTDResistance(float averaged_code, App_RtdChannelConfig_t* channel);
static App_FixedMillivolts_t APP_FormatMillivolts(float voltage_mv);
static const char* APP_GetStepDiagnosisName(RtdStepDiagnosis_t step_diag);
static void APP_LogMeasurement(uint32_t sample_index,
                               App_RtdChannelConfig_t* channel,
                               RtdMeasurementResult_t* measurement);
static void APP_LogFault(uint32_t sample_index,
                         App_RtdChannelConfig_t* channel,
                         RtdMeasurementResult_t* measurement);
static void APP_LogFailure(uint32_t sample_index,
                           App_RtdChannelConfig_t* channel,
                           RtdMeasurementResult_t* measurement,
                           RtdMeasurementStatus_t status);

/* Functions -----------------------------------------------------------------*/
/* 初始化参考源、ADC 和 RTD 校准参数，为后续轮询测量做准备。 */
uint8_t RtdMeasurement_Init(void)
{
    uint32_t channel_index;

    APP_LogStartup();
    g_sample_counter = 0U;
    g_route_settling_required = 0U;
    g_startup_warmup_pending = 1U;
    g_startup_diag_pending = 1U;

    if (LHL_SysTick_Init(LHL_TICK_PRIO_LOWEST) != LHL_OK)
    {
        Log_Printf("RTD SysTick init failed\r\n");
        return 0U;
    }

    LHL_ADC_DeInit(ADC_0);
    LHL_ADC_DeInit(ADC_1);

    if (APP_InitReference() == 0U)
    {
        Log_Printf("REF init failed\r\n");
        return 0U;
    }

    RtdCalibrate_Init();

    for (channel_index = 0U; channel_index < APP_RTD_CHANNEL_COUNT; ++channel_index)
    {
        if (APP_InitRtdChannel(&g_rtd_channels[channel_index]) == 0U)
        {
            Log_Printf("%s ADC init failed\r\n", g_rtd_channels[channel_index].name);
            return 0U;
        }
    }

    LHL_ADC_ErrorConfig(APP_ADC_ALL_ERROR_MASK, ENABLE);
    LHL_ADC_StopExcitationCurrent(EXC_CURRENT_DUAL);
    return 1U;
}

/* 对单个 RTD 通道执行“两次切流 + 两次采样”的完整测量流程。 */
RtdMeasurementStatus_t RtdMeasurement_Channel(uint8_t channel_index, RtdMeasurementResult_t* result)
{
    App_RtdChannelConfig_t* channel;
    uint8_t apply_startup_warmup;
    uint8_t extended_settling;

    if (channel_index >= APP_RTD_CHANNEL_COUNT)
    {
        return RTD_MEASUREMENT_STEP1_TIMEOUT;
    }

    channel = &g_rtd_channels[channel_index];
    *result = (RtdMeasurementResult_t){0};
    apply_startup_warmup = g_startup_warmup_pending;

    if (g_startup_diag_pending != 0U)
    {
        APP_LogStartupWarmupNvrState();
        g_startup_diag_pending = 0U;
    }

    /* 第一步电流方向：用于观察正侧开路、公共端异常等故障特征。 */
    extended_settling =
        ((g_route_settling_required != 0U) || (apply_startup_warmup != 0U)) ? 1U : 0U;
    APP_SetExcitationRoute(channel->step1_src0_channel,
                           channel->step1_src1_channel,
                           extended_settling);
    if (APP_ReadSettledSample(channel,
                              extended_settling,
                              &result->code1_raw,
                              &result->error_status1,
                              &result->voltage1_mv) == 0U)
    {
        g_route_settling_required = 1U;
        result->fault_type = RTD_MEASUREMENT_FAULT_TIMEOUT;
        return RTD_MEASUREMENT_STEP1_TIMEOUT;
    }
    if (apply_startup_warmup != 0U)
    {
        g_startup_warmup_pending = 0U;
    }
    result->code1_signed = APP_SignExtend24(result->code1_raw);
    result->step1_diag = APP_DiagnoseStep(channel,
                                               result->error_status1,
                                               result->code1_signed);

    /* 第二步对调双激励电流方向，用于抵消引线误差并交叉验证故障。 */
    extended_settling =
        (result->step1_diag != RTD_MEASUREMENT_STEP_DIAG_NONE) ? 1U : 0U;
    APP_SetExcitationRoute(channel->step2_src0_channel,
                           channel->step2_src1_channel,
                           extended_settling);
    if (APP_ReadSettledSample(channel,
                              extended_settling,
                              &result->code2_raw,
                              &result->error_status2,
                              &result->voltage2_mv) == 0U)
    {
        g_route_settling_required = 1U;
        result->fault_type = RTD_MEASUREMENT_FAULT_TIMEOUT;
        return RTD_MEASUREMENT_STEP2_TIMEOUT;
    }
    result->code2_signed = APP_SignExtend24(result->code2_raw);
    result->step2_diag = APP_DiagnoseStep(channel,
                                               result->error_status2,
                                               result->code2_signed);

    /* 两步诊断结果先合并判故障，无故障时才继续算平均值、阻值和温度。 */
    result->fault_type = APP_MergeStepDiagnosis(result);
    g_route_settling_required = (result->fault_type != RTD_MEASUREMENT_FAULT_NONE) ? 1U : 0U;
    if (result->fault_type != RTD_MEASUREMENT_FAULT_NONE)
    {
        return RTD_MEASUREMENT_OK;
    }

    /* 两次码值取平均，降低切流带来的偏置并恢复 RTD 实际阻值。 */
    result->averaged_code = ((float)result->code1_signed + (float)result->code2_signed) * 0.5f;
    result->averaged_code_signed = (int32_t)result->averaged_code;
    result->averaged_voltage_mv = (result->voltage1_mv + result->voltage2_mv) * 0.5f;
    result->raw_resistance_ohms = APP_CalculateRTDResistance(result->averaged_code, channel);
    result->resistance_ohms = RtdCalibrate_Apply(channel->calibration_index,
                                                            result->raw_resistance_ohms);
    result->temperature_celsius = CalTemByRes(result->resistance_ohms);
    if (result->temperature_celsius < APP_PT100_MIN_TEMP_C)
    {
        result->temperature_status = RTD_MEASUREMENT_TEMPERATURE_BELOW_RANGE;
    }
    else if (result->temperature_celsius > APP_PT100_MAX_TEMP_C)
    {
        result->temperature_status = RTD_MEASUREMENT_TEMPERATURE_ABOVE_RANGE;
    }
    else
    {
        result->temperature_status = RTD_MEASUREMENT_TEMPERATURE_IN_RANGE;
    }

    return RTD_MEASUREMENT_OK;
}

/* 轮询所有 RTD 通道，并根据结果打印正常值、故障或超时信息。 */
void RtdMeasurement_PollAll(RtdMeasurementResult_t* results)
{
    uint32_t channel_index;
    RtdMeasurementStatus_t measure_status;

    for (channel_index = 0U; channel_index < APP_RTD_CHANNEL_COUNT; ++channel_index)
    {
        measure_status = RtdMeasurement_Channel(channel_index, &results[channel_index]);
        if (measure_status != RTD_MEASUREMENT_OK)
        {
            APP_LogFailure(g_sample_counter,
                           &g_rtd_channels[channel_index],
                           &results[channel_index],
                           measure_status);
            continue;
        }

        if (results[channel_index].fault_type != RTD_MEASUREMENT_FAULT_NONE)
        {
            APP_LogFault(g_sample_counter, &g_rtd_channels[channel_index], &results[channel_index]);
            continue;
        }

        APP_LogMeasurement(g_sample_counter, &g_rtd_channels[channel_index], &results[channel_index]);
    }
    g_sample_counter++;
}

void RtdMeasurement_Poll(void)
{
    RtdMeasurement_PollAll(g_rtd_results);
}

void RtdMeasurement_PollChannel(uint8_t channel_index)
{
    RtdMeasurementStatus_t measure_status;

    if (channel_index >= APP_RTD_CHANNEL_COUNT)
    {
        return;
    }

    measure_status = RtdMeasurement_Channel(channel_index, &g_rtd_results[channel_index]);
    if (measure_status != RTD_MEASUREMENT_OK)
    {
        APP_LogFailure(g_sample_counter,
                       &g_rtd_channels[channel_index],
                       &g_rtd_results[channel_index],
                       measure_status);
    }
    else if (g_rtd_results[channel_index].fault_type != RTD_MEASUREMENT_FAULT_NONE)
    {
        APP_LogFault(g_sample_counter,
                     &g_rtd_channels[channel_index],
                     &g_rtd_results[channel_index]);
    }
    else
    {
        APP_LogMeasurement(g_sample_counter,
                           &g_rtd_channels[channel_index],
                           &g_rtd_results[channel_index]);
    }

    g_sample_counter++;
}

/* 返回内部结果缓冲区，便于主循环或 Modbus 直接读取最新测量值。 */
RtdMeasurementResult_t* RtdMeasurement_GetResults(void)
{
    return g_rtd_results;
}

/* 将故障枚举转换成日志/通信层可直接使用的字符串。 */
const char* RtdMeasurement_GetFaultName(RtdFaultType_t fault_type)
{
    switch (fault_type)
    {
        case RTD_MEASUREMENT_FAULT_OPEN_POS:
            return "OPEN_POS";
        case RTD_MEASUREMENT_FAULT_OPEN_NEG:
            return "OPEN_NEG";
        case RTD_MEASUREMENT_FAULT_OPEN_COMMON:
            return "OPEN_COMMON";
        case RTD_MEASUREMENT_FAULT_ADC_ABNORMAL:
            return "ADC_ABNORMAL";
        case RTD_MEASUREMENT_FAULT_TIMEOUT:
            return "TIMEOUT";
        default:
            return "NONE";
    }
}

/* 对于正侧/负侧开路，返回更具体的引脚侧名称。 */
const char* RtdMeasurement_GetFaultSideName(uint8_t channel_index, RtdFaultType_t fault_type)
{
    if (channel_index >= APP_RTD_CHANNEL_COUNT) return "";
    
    if (fault_type == RTD_MEASUREMENT_FAULT_OPEN_POS)
    {
        return g_rtd_channels[channel_index].positive_side_name;
    }

    if (fault_type == RTD_MEASUREMENT_FAULT_OPEN_NEG)
    {
        return g_rtd_channels[channel_index].negative_side_name;
    }

    return "";
}

/* Private functions ---------------------------------------------------------*/
/* 打印当前测量拓扑和切流策略，便于上电后确认配置。 */
static void APP_LogStartup(void)
{
    Log_Printf("\r\n==== 2CH3WRTD Dual-IEXC Chopper Bring-up ====\r\n");
    Log_Printf("REF=external VREF+/VREF-, VDRIVE=off, RREF=2210ohm, VREF=1105mV\r\n");
    Log_Printf("Route settling: clean switch uses short NOP settle; fault switch uses %ums + dummy read\r\n",
               (unsigned int)APP_ROUTE_EXTENDED_SETTLING_MS);
    Log_Printf("RTD0 STEP1: IEXC0=AIN3, IEXC1=AIN2; STEP2: IEXC0=AIN2, IEXC1=AIN3; ADC0=AIN7-AIN8\r\n");
    Log_Printf("RTD1 STEP1: IEXC0=AIN4, IEXC1=AIN5; STEP2: IEXC0=AIN5, IEXC1=AIN4; ADC1=AIN9-AIN10\r\n");
}

/* 关闭内部参考，使用外部 VREF+/VREF- 作为 ADC 参考。 */
static uint8_t APP_InitReference(void)
{
    REF_InitTypeDef REF_InitStructure;

    REF_InitStructure.VREF = REF_INTERNAL_OFF;
    REF_InitStructure.VREF_Boost = DISABLE;
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;
    REF_InitStructure.VDRIVE_Boost = DISABLE;
    if (LHL_REF_Init(&REF_InitStructure) != LHL_OK)
    {
        return 0U;
    }

    return 1U;
}

/* 按静态通道表初始化指定 ADC 通道。 */
static uint8_t APP_InitRtdChannel(App_RtdChannelConfig_t* channel)
{
    if (LHL_ADC_Init(channel->adc_id, &channel->adc_init) != LHL_OK)
    {
        return 0U;
    }

    return 1U;
}

/* 切换双激励电流的输出引脚，并等待模拟前端重新稳定。 */
static void APP_SetExcitationRoute(IEXC_CHANNEL_t src0_channel,
                                   IEXC_CHANNEL_t src1_channel,
                                   uint8_t extended_settling)
{
    LHL_ADC_StopExcitationCurrent(EXC_CURRENT_DUAL);
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC0, EXC_CURRENT_250uA, src0_channel);
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC1, EXC_CURRENT_250uA, src1_channel);
    APP_WaitForRouteSettling(extended_settling);
}

/* 正常情况下只做短延时，异常后使用更长建立时间确保切路稳定。 */
static void APP_WaitForRouteSettling(uint8_t extended_settling)
{
    volatile uint32_t delay_index;

    if (extended_settling != 0U)
    {
        LHL_Delay(APP_ROUTE_EXTENDED_SETTLING_MS);
        return;
    }

    for (delay_index = 0U; delay_index < APP_ROUTE_SHORT_SETTLING_LOOPS; ++delay_index)
    {
        __NOP();
    }
}

/* 完成一次 ADC 单次转换，并返回原始码值、错误状态与电压值。 */
static uint8_t APP_ReadSingleSample(App_RtdChannelConfig_t* channel, uint32_t* raw_code, uint32_t* error_status, float* voltage_mv)
{
    LHL_ADC_Start(channel->adc_id);
    if (LHL_ADC_PollForConversion(channel->adc_id, APP_ADC_TIMEOUT) != LHL_OK)
    {
        return 0U;
    }

    *raw_code = LHL_ADC_GetData(channel->adc_id);
    *error_status = (pADC->ERROR_STATUS & channel->error_mask);
    *voltage_mv = LHL_ADC_GetVoltage(*raw_code, &channel->adc_init);
    return 1U;
}

/* 对“异常后延长建立时间”的情况，先丢弃一次 dummy read，再取正式样本。 */
static uint8_t APP_ReadSettledSample(App_RtdChannelConfig_t* channel,
                                     uint8_t extended_settling,
                                     uint32_t* raw_code,
                                     uint32_t* error_status,
                                     float* voltage_mv)
{
    uint32_t dummy_raw_code;
    uint32_t dummy_error_status;
    float dummy_voltage_mv;

    if (extended_settling != 0U)
    {
        if (APP_ReadSingleSample(channel,
                                 &dummy_raw_code,
                                 &dummy_error_status,
                                 &dummy_voltage_mv) == 0U)
        {
            return 0U;
        }

        (void)dummy_raw_code;
        (void)dummy_error_status;
        (void)dummy_voltage_mv;
    }

    return APP_ReadSingleSample(channel, raw_code, error_status, voltage_mv);
}

/* 将 ADC 24bit 双极性原始码扩展为 int32_t，便于后续比较与计算。 */
static int32_t APP_SignExtend24(uint32_t raw_code)
{
    return ((int32_t)raw_code << 8) >> 8;
}

/* 满量程附近的码值通常意味着输入过压、断线或前端尚未稳定。 */
static uint8_t APP_IsNearPositiveFullScale(int32_t code_signed)
{
    return (code_signed >= APP_ADC_POSITIVE_FAULT_THRESHOLD) ? 1U : 0U;
}

static uint8_t APP_IsNearNegativeFullScale(int32_t code_signed)
{
    return (code_signed <= APP_ADC_NEGATIVE_FAULT_THRESHOLD) ? 1U : 0U;
}

static uint32_t APP_GetBaudFromCode(uint16_t baud_code)
{
    if (baud_code > APP_BAUD_CODE_MAX) {
        return 9600U;
    }

    return APP_BAUD_CODE_TO_BAUD[baud_code];
}

/* 根据硬件错误位与码值饱和方向，对单步采样结果做故障诊断。 */
static RtdStepDiagnosis_t APP_DiagnoseStep(App_RtdChannelConfig_t* channel,
                                           uint32_t error_status,
                                           int32_t code_signed)
{
    uint8_t ainp_ov;
    uint8_t ainm_ov;
    uint8_t pga_ov;
    uint8_t near_pos;
    uint8_t near_neg;

    ainp_ov = ((error_status & channel->ainp_ov_mask) != 0U) ? 1U : 0U;
    ainm_ov = ((error_status & channel->ainm_ov_mask) != 0U) ? 1U : 0U;
    pga_ov = ((error_status & channel->pga_ov_mask) != 0U) ? 1U : 0U;
    near_pos = APP_IsNearPositiveFullScale(code_signed);
    near_neg = APP_IsNearNegativeFullScale(code_signed);

    if ((ainp_ov != 0U) && (ainm_ov != 0U))
    {
        /* 正负输入同时异常，更像公共端断开或切路瞬态失真。 */
        return RTD_MEASUREMENT_STEP_DIAG_OPEN_COMMON;
    }

    if ((ainp_ov != 0U) && ((pga_ov != 0U) || (near_pos != 0U)))
    {
        /* 正端过压并向正满量程逼近，判定为正侧开路。 */
        return RTD_MEASUREMENT_STEP_DIAG_OPEN_POS;
    }

    if ((ainm_ov != 0U) && ((pga_ov != 0U) || (near_neg != 0U)))
    {
        /* 负端过压并向负满量程逼近，判定为负侧开路。 */
        return RTD_MEASUREMENT_STEP_DIAG_OPEN_NEG;
    }

    if (error_status != 0U)
    {
        return RTD_MEASUREMENT_STEP_DIAG_ADC_ABNORMAL;
    }

    if ((near_pos != 0U) || (near_neg != 0U))
    {
        return RTD_MEASUREMENT_STEP_DIAG_ADC_ABNORMAL;
    }

    return RTD_MEASUREMENT_STEP_DIAG_NONE;
}

/* 仅当两步诊断具备一致性时，才升级成最终故障类型。 */
static RtdFaultType_t APP_MergeStepDiagnosis(RtdMeasurementResult_t* measurement)
{
    if ((measurement->step1_diag == RTD_MEASUREMENT_STEP_DIAG_NONE) &&
        (measurement->step2_diag == RTD_MEASUREMENT_STEP_DIAG_NONE))
    {
        return RTD_MEASUREMENT_FAULT_NONE;
    }

    /* OPEN_COMMON 对切路瞬态更敏感，必须两步一致才确认。 */
    if ((measurement->step1_diag == RTD_MEASUREMENT_STEP_DIAG_OPEN_COMMON) &&
        (measurement->step2_diag == RTD_MEASUREMENT_STEP_DIAG_OPEN_COMMON))
    {
        return RTD_MEASUREMENT_FAULT_OPEN_COMMON;
    }

    if ((measurement->step1_diag == RTD_MEASUREMENT_STEP_DIAG_OPEN_COMMON) ||
        (measurement->step2_diag == RTD_MEASUREMENT_STEP_DIAG_OPEN_COMMON))
    {
        return RTD_MEASUREMENT_FAULT_ADC_ABNORMAL;
    }

    if ((measurement->step1_diag == RTD_MEASUREMENT_STEP_DIAG_OPEN_POS) &&
        (measurement->step2_diag == RTD_MEASUREMENT_STEP_DIAG_OPEN_POS))
    {
        return RTD_MEASUREMENT_FAULT_OPEN_POS;
    }

    if ((measurement->step1_diag == RTD_MEASUREMENT_STEP_DIAG_OPEN_NEG) &&
        (measurement->step2_diag == RTD_MEASUREMENT_STEP_DIAG_OPEN_NEG))
    {
        return RTD_MEASUREMENT_FAULT_OPEN_NEG;
    }

    return RTD_MEASUREMENT_FAULT_ADC_ABNORMAL;
}

/* 利用外部参考电阻把平均码值换算成 RTD 原始阻值。 */
static float APP_CalculateRTDResistance(float averaged_code, App_RtdChannelConfig_t* channel)
{
    uint32_t pga;

    pga = 1u << (channel->adc_init.PGA & 7u);
    return averaged_code * APP_REFERENCE_RESISTOR_OHMS / ((float)(1UL << 22) * (float)pga);
}

/* 把浮点值转成固定三位小数，便于在不使用浮点格式化的情况下打印。 */
static App_FixedMillivolts_t APP_FormatMillivolts(float voltage_mv)
{
    App_FixedMillivolts_t formatted;
    float absolute_mv;
    float fractional_mv;

    formatted.is_negative = 0U;
    if (voltage_mv < 0.0f)
    {
        formatted.is_negative = 1U;
        absolute_mv = -voltage_mv;
    }
    else
    {
        absolute_mv = voltage_mv;
    }

    formatted.integer_part = (uint32_t)absolute_mv;
    fractional_mv = (absolute_mv - (float)formatted.integer_part) * 1000.0f + 0.5f;
    formatted.fractional_part = (uint32_t)fractional_mv;

    if (formatted.fractional_part >= 1000U)
    {
        formatted.integer_part += 1U;
        formatted.fractional_part -= 1000U;
    }

    return formatted;
}

/* 首帧专用诊断：说明 warmup 策略，并打印当前 NVR RAM 镜像中的通信/校准参数。 */
static void APP_LogStartupWarmupNvrState(void)
{
    uint16_t baud_code;
    uint8_t ch1_valid;
    uint8_t ch2_valid;
    float ch1_gain;
    float ch1_offset;
    float ch2_gain;
    float ch2_offset;
    App_FixedMillivolts_t ch1_gain_fmt;
    App_FixedMillivolts_t ch1_offset_fmt;
    App_FixedMillivolts_t ch2_gain_fmt;
    App_FixedMillivolts_t ch2_offset_fmt;

    NVR_GetCalibParams(0U, &ch1_valid, &ch1_gain, &ch1_offset);
    NVR_GetCalibParams(1U, &ch2_valid, &ch2_gain, &ch2_offset);

    ch1_gain_fmt = APP_FormatMillivolts(ch1_gain);
    ch1_offset_fmt = APP_FormatMillivolts(ch1_offset);
    ch2_gain_fmt = APP_FormatMillivolts(ch2_gain);
    ch2_offset_fmt = APP_FormatMillivolts(ch2_offset);
    baud_code = NVR_GetBaudCode();

    Log_Printf("RTD startup warmup: first-frame settle=%ums+dummy; NVR addr=0x%02X "
               "baud_code=%u baud=%lu parity=%u "
               "CH1(v=%u g=%s%lu.%03lu off=%s%lu.%03lu) "
               "CH2(v=%u g=%s%lu.%03lu off=%s%lu.%03lu)\r\n",
               (unsigned int)APP_ROUTE_EXTENDED_SETTLING_MS,
               (unsigned int)(NVR_GetSlaveAddr() & 0x00FFU),
               (unsigned int)baud_code,
               (unsigned long)APP_GetBaudFromCode(baud_code),
               (unsigned int)NVR_GetParityCode(),
               (unsigned int)ch1_valid,
               (ch1_gain_fmt.is_negative != 0U) ? "-" : "",
               (unsigned long)ch1_gain_fmt.integer_part,
               (unsigned long)ch1_gain_fmt.fractional_part,
               (ch1_offset_fmt.is_negative != 0U) ? "-" : "",
               (unsigned long)ch1_offset_fmt.integer_part,
               (unsigned long)ch1_offset_fmt.fractional_part,
               (unsigned int)ch2_valid,
               (ch2_gain_fmt.is_negative != 0U) ? "-" : "",
               (unsigned long)ch2_gain_fmt.integer_part,
               (unsigned long)ch2_gain_fmt.fractional_part,
               (ch2_offset_fmt.is_negative != 0U) ? "-" : "",
               (unsigned long)ch2_offset_fmt.integer_part,
               (unsigned long)ch2_offset_fmt.fractional_part);
}

/* 将单步诊断枚举转换为日志输出字符串。 */
static const char* APP_GetStepDiagnosisName(RtdStepDiagnosis_t step_diag)
{
    switch (step_diag)
    {
        case RTD_MEASUREMENT_STEP_DIAG_OPEN_POS:
            return "OPEN_POS";
        case RTD_MEASUREMENT_STEP_DIAG_OPEN_NEG:
            return "OPEN_NEG";
        case RTD_MEASUREMENT_STEP_DIAG_OPEN_COMMON:
            return "OPEN_COMMON";
        case RTD_MEASUREMENT_STEP_DIAG_ADC_ABNORMAL:
            return "ADC_ABNORMAL";
        default:
            return "NONE";
    }
}

/* 正常测量日志：输出原始阻值、校准后阻值以及温度状态。 */
static void APP_LogMeasurement(uint32_t sample_index,
                               App_RtdChannelConfig_t* channel,
                               RtdMeasurementResult_t* measurement)
{
    App_FixedMillivolts_t formatted_raw_rtd;
    App_FixedMillivolts_t formatted_rtd;
    App_FixedMillivolts_t formatted_temp;

    formatted_raw_rtd = APP_FormatMillivolts(measurement->raw_resistance_ohms);
    formatted_rtd = APP_FormatMillivolts(measurement->resistance_ohms);

    if (measurement->temperature_status == RTD_MEASUREMENT_TEMPERATURE_IN_RANGE)
    {
        formatted_temp = APP_FormatMillivolts(measurement->temperature_celsius);
        Log_Printf("S%lu CH=%s  RTD=%s%lu.%03luohm CAL_RTD=%s%lu.%03luohm TEMP=%s%lu.%03luC\r\n",
                   (unsigned long)sample_index,
                   channel->name,
                   (formatted_raw_rtd.is_negative != 0U) ? "-" : "",
                   (unsigned long)formatted_raw_rtd.integer_part,
                   (unsigned long)formatted_raw_rtd.fractional_part,
                   (formatted_rtd.is_negative != 0U) ? "-" : "",
                   (unsigned long)formatted_rtd.integer_part,
                   (unsigned long)formatted_rtd.fractional_part,
                   (formatted_temp.is_negative != 0U) ? "-" : "",
                   (unsigned long)formatted_temp.integer_part,
                   (unsigned long)formatted_temp.fractional_part);
        return;
    }

    Log_Printf("S%lu CH=%s  RTD=%s%lu.%03luohm CAL_RTD=%s%lu.%03luohm TEMP=%s\r\n",
               (unsigned long)sample_index,
               channel->name,
               (formatted_raw_rtd.is_negative != 0U) ? "-" : "",
               (unsigned long)formatted_raw_rtd.integer_part,
               (unsigned long)formatted_raw_rtd.fractional_part,
               (formatted_rtd.is_negative != 0U) ? "-" : "",
               (unsigned long)formatted_rtd.integer_part,
               (unsigned long)formatted_rtd.fractional_part,
               (measurement->temperature_status == RTD_MEASUREMENT_TEMPERATURE_BELOW_RANGE) ? "UNDER" : "OVER");
}

/* 故障日志：根据故障类型输出侧别、步骤诊断和 ADC 错误位。 */
static void APP_LogFault(uint32_t sample_index,
                         App_RtdChannelConfig_t* channel,
                         RtdMeasurementResult_t* measurement)
{
    if ((measurement->fault_type == RTD_MEASUREMENT_FAULT_OPEN_POS) ||
        (measurement->fault_type == RTD_MEASUREMENT_FAULT_OPEN_NEG))
    {
        Log_Printf("S%lu CH=%s FAULT=%s SIDE=%s ERR1=%08lx ERR2=%08lx\r\n",
                   (unsigned long)sample_index,
                   channel->name,
                   RtdMeasurement_GetFaultName(measurement->fault_type),
                   RtdMeasurement_GetFaultSideName((channel == &g_rtd_channels[0]) ? 0 : 1, measurement->fault_type),
                   (unsigned long)measurement->error_status1,
                   (unsigned long)measurement->error_status2);
        return;
    }

    if (measurement->fault_type == RTD_MEASUREMENT_FAULT_OPEN_COMMON)
    {
        Log_Printf("S%lu CH=%s FAULT=%s ERR1=%08lx ERR2=%08lx\r\n",
                   (unsigned long)sample_index,
                   channel->name,
                   RtdMeasurement_GetFaultName(measurement->fault_type),
                   (unsigned long)measurement->error_status1,
                   (unsigned long)measurement->error_status2);
        return;
    }

    Log_Printf("S%lu CH=%s FAULT=%s STEP1=%s STEP2=%s ERR1=%08lx ERR2=%08lx\r\n",
               (unsigned long)sample_index,
               channel->name,
               RtdMeasurement_GetFaultName(measurement->fault_type),
               APP_GetStepDiagnosisName(measurement->step1_diag),
               APP_GetStepDiagnosisName(measurement->step2_diag),
               (unsigned long)measurement->error_status1,
               (unsigned long)measurement->error_status2);
}

/* 超时日志：区分发生在 Step1 还是 Step2。 */
static void APP_LogFailure(uint32_t sample_index,
                           App_RtdChannelConfig_t* channel,
                           RtdMeasurementResult_t* measurement,
                           RtdMeasurementStatus_t status)
{
    const char* step_name;
    (void)measurement;

    step_name = (status == RTD_MEASUREMENT_STEP1_TIMEOUT) ? "Step1" : "Step2";
    Log_Printf("S%lu CH=%s FAULT=TIMEOUT STEP=%s\r\n",
               (unsigned long)sample_index,
               channel->name,
               step_name);
}

/*********************************End of File**********************************/
