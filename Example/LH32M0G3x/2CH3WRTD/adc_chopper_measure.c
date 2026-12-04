/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "adc_chopper_measure.h"
#include "rtd_resistance_calibration.h"
#include "PT100.h"

#include "lh32m0xx_lhl.h"
#include "log/log.h"

/* Private define ------------------------------------------------------------*/
#define APP_RTD_CHANNEL_COUNT        2U
#define APP_ADC_TIMEOUT              LHL_MAX_TIMEOUT
#define APP_IEXC_CURRENT_UA          250.0f
#define APP_CHOPPER_SETTLING_LOOPS   1600U
#define APP_REFERENCE_MV             ((APP_IEXC_CURRENT_UA * 2.0f * APP_REFERENCE_RESISTOR_OHMS) / 1000.0f)
#define APP_REFERENCE_RESISTOR_OHMS  2210.0f
#define APP_PT100_MIN_TEMP_C         (-200.0f)
#define APP_PT100_MAX_TEMP_C         850.0f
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

typedef enum {
    APP_MEASURE_OK = 0U,
    APP_MEASURE_STEP1_TIMEOUT,
    APP_MEASURE_STEP2_TIMEOUT
} App_MeasureStatus_t;

typedef enum {
    APP_STEP_DIAG_NONE = 0U,
    APP_STEP_DIAG_OPEN_POS,
    APP_STEP_DIAG_OPEN_NEG,
    APP_STEP_DIAG_OPEN_COMMON,
    APP_STEP_DIAG_ADC_ABNORMAL
} App_StepDiagnosis_t;

typedef enum {
    APP_RTD_FAULT_NONE = 0U,
    APP_RTD_FAULT_OPEN_POS,
    APP_RTD_FAULT_OPEN_NEG,
    APP_RTD_FAULT_OPEN_COMMON,
    APP_RTD_FAULT_ADC_ABNORMAL
} App_RtdFaultType_t;

typedef enum {
    APP_TEMPERATURE_IN_RANGE = 0U,
    APP_TEMPERATURE_BELOW_RANGE,
    APP_TEMPERATURE_ABOVE_RANGE
} App_TemperatureStatus_t;

typedef struct {
    uint32_t integer_part;
    uint32_t fractional_part;
    uint8_t is_negative;
} App_FixedMillivolts_t;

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
} App_RtdChannel_t;

typedef struct {
    uint32_t code1_raw;
    int32_t code1_signed;
    float voltage1_mv;
    uint32_t error_status1;
    App_StepDiagnosis_t step1_diag;
    uint32_t code2_raw;
    int32_t code2_signed;
    float voltage2_mv;
    uint32_t error_status2;
    App_StepDiagnosis_t step2_diag;
    App_RtdFaultType_t fault_type;
    uint8_t fault_confirmed;
    int32_t averaged_code_signed;
    float averaged_code;
    float averaged_voltage_mv;
    float raw_resistance_ohms;
    float resistance_ohms;
    float temperature_celsius;
    App_TemperatureStatus_t temperature_status;
} App_RtdMeasurement_t;

/* Private variable ----------------------------------------------------------*/
static App_RtdChannel_t g_rtd_channels[APP_RTD_CHANNEL_COUNT] = {
    {
        "RTD0",
        APP_RTD_CALIBRATION_CHANNEL_0,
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
        APP_RTD_CALIBRATION_CHANNEL_1,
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

/* Private declaration -------------------------------------------------------*/
static void APP_LogStartup(void);
static uint8_t APP_InitReference(void);
static uint8_t APP_InitRtdChannel(App_RtdChannel_t* channel);
static void APP_SetExcitationRoute(IEXC_CHANNEL_t src0_channel, IEXC_CHANNEL_t src1_channel);
static void APP_WaitForRouteSettling(void);
static uint8_t APP_ReadSingleSample(App_RtdChannel_t* channel, uint32_t* raw_code, uint32_t* error_status, float* voltage_mv);
static App_MeasureStatus_t APP_MeasureRtdChannel(App_RtdChannel_t* channel, App_RtdMeasurement_t* measurement);
static int32_t APP_SignExtend24(uint32_t raw_code);
static uint8_t APP_IsNearPositiveFullScale(int32_t code_signed);
static uint8_t APP_IsNearNegativeFullScale(int32_t code_signed);
static App_StepDiagnosis_t APP_DiagnoseStep(App_RtdChannel_t* channel,
                                            uint32_t error_status,
                                            int32_t code_signed);
static App_RtdFaultType_t APP_MergeStepDiagnosis(App_RtdMeasurement_t* measurement);
static float APP_CalculateRTDResistance(float averaged_code, App_RtdChannel_t* channel);
static App_FixedMillivolts_t APP_FormatMillivolts(float voltage_mv);
static const char* APP_GetFaultName(App_RtdFaultType_t fault_type);
static const char* APP_GetStepDiagnosisName(App_StepDiagnosis_t step_diag);
static const char* APP_GetFaultSideName(App_RtdChannel_t* channel,
                                        App_RtdFaultType_t fault_type);
static void APP_LogMeasurement(uint32_t sample_index,
                               App_RtdChannel_t* channel,
                               App_RtdMeasurement_t* measurement);
static void APP_LogFault(uint32_t sample_index,
                         App_RtdChannel_t* channel,
                         App_RtdMeasurement_t* measurement);
static void APP_LogFailure(uint32_t sample_index,
                           App_RtdChannel_t* channel,
                           App_RtdMeasurement_t* measurement,
                           App_MeasureStatus_t status);

/* Functions -----------------------------------------------------------------*/
uint8_t ADC_ChopperMeasure_Init(void)
{
    uint32_t channel_index;

    APP_LogStartup();

    LHL_ADC_DeInit(ADC_0);
    LHL_ADC_DeInit(ADC_1);

    if (APP_InitReference() == 0U)
    {
        Log_Printf("REF init failed\r\n");
        return 0U;
    }

    APP_RtdCalibration_Init();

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

void ADC_ChopperMeasure_PollAllCalibrated(uint32_t sample_index)
{
    uint32_t channel_index;
    App_MeasureStatus_t measure_status;
    App_RtdMeasurement_t measurement;

    for (channel_index = 0U; channel_index < APP_RTD_CHANNEL_COUNT; ++channel_index)
    {
        measure_status = APP_MeasureRtdChannel(&g_rtd_channels[channel_index], &measurement);
        if (measure_status != APP_MEASURE_OK)
        {
            APP_LogFailure(sample_index,
                           &g_rtd_channels[channel_index],
                           &measurement,
                           measure_status);
            continue;
        }

        if (measurement.fault_type != APP_RTD_FAULT_NONE)
        {
            APP_LogFault(sample_index, &g_rtd_channels[channel_index], &measurement);
            continue;
        }

        APP_LogMeasurement(sample_index, &g_rtd_channels[channel_index], &measurement);
    }
}

static void APP_LogStartup(void)
{
    Log_Printf("\r\n==== 2CH3WRTD Dual-IEXC Chopper Bring-up ====\r\n");
    Log_Printf("REF=external VREF+/VREF-, VDRIVE=off, RREF=2210ohm, VREF=1105mV\r\n");
    Log_Printf("RTD0 STEP1: IEXC0=AIN3, IEXC1=AIN2; STEP2: IEXC0=AIN2, IEXC1=AIN3; ADC0=AIN7-AIN8\r\n");
    Log_Printf("RTD1 STEP1: IEXC0=AIN4, IEXC1=AIN5; STEP2: IEXC0=AIN5, IEXC1=AIN4; ADC1=AIN9-AIN10\r\n");
}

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

static uint8_t APP_InitRtdChannel(App_RtdChannel_t* channel)
{
    if (LHL_ADC_Init(channel->adc_id, &channel->adc_init) != LHL_OK)
    {
        return 0U;
    }

    return 1U;
}

static void APP_SetExcitationRoute(IEXC_CHANNEL_t src0_channel, IEXC_CHANNEL_t src1_channel)
{
    LHL_ADC_StopExcitationCurrent(EXC_CURRENT_DUAL);
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC0, EXC_CURRENT_250uA, src0_channel);
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC1, EXC_CURRENT_250uA, src1_channel);
    APP_WaitForRouteSettling();
}

static void APP_WaitForRouteSettling(void)
{
    volatile uint32_t delay_index;

    for (delay_index = 0U; delay_index < APP_CHOPPER_SETTLING_LOOPS; ++delay_index)
    {
        __NOP();
    }
}

static uint8_t APP_ReadSingleSample(App_RtdChannel_t* channel, uint32_t* raw_code, uint32_t* error_status, float* voltage_mv)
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

static App_MeasureStatus_t APP_MeasureRtdChannel(App_RtdChannel_t* channel, App_RtdMeasurement_t* measurement)
{
    *measurement = (App_RtdMeasurement_t){0};

    APP_SetExcitationRoute(channel->step1_src0_channel, channel->step1_src1_channel);
    if (APP_ReadSingleSample(channel,
                             &measurement->code1_raw,
                             &measurement->error_status1,
                             &measurement->voltage1_mv) == 0U)
    {
        return APP_MEASURE_STEP1_TIMEOUT;
    }
    measurement->code1_signed = APP_SignExtend24(measurement->code1_raw);
    measurement->step1_diag = APP_DiagnoseStep(channel,
                                               measurement->error_status1,
                                               measurement->code1_signed);

    APP_SetExcitationRoute(channel->step2_src0_channel, channel->step2_src1_channel);
    if (APP_ReadSingleSample(channel,
                             &measurement->code2_raw,
                             &measurement->error_status2,
                             &measurement->voltage2_mv) == 0U)
    {
        return APP_MEASURE_STEP2_TIMEOUT;
    }
    measurement->code2_signed = APP_SignExtend24(measurement->code2_raw);
    measurement->step2_diag = APP_DiagnoseStep(channel,
                                               measurement->error_status2,
                                               measurement->code2_signed);

    measurement->fault_type = APP_MergeStepDiagnosis(measurement);
    if (measurement->fault_type != APP_RTD_FAULT_NONE)
    {
        return APP_MEASURE_OK;
    }

    measurement->averaged_code = ((float)measurement->code1_signed + (float)measurement->code2_signed) * 0.5f;
    measurement->averaged_code_signed = (int32_t)measurement->averaged_code;
    measurement->averaged_voltage_mv = (measurement->voltage1_mv + measurement->voltage2_mv) * 0.5f;
    measurement->raw_resistance_ohms = APP_CalculateRTDResistance(measurement->averaged_code, channel);
    measurement->resistance_ohms = APP_RtdCalibration_Apply(channel->calibration_index,
                                                            measurement->raw_resistance_ohms);
    measurement->temperature_celsius = CalTemByRes(measurement->resistance_ohms);
    if (measurement->temperature_celsius < APP_PT100_MIN_TEMP_C)
    {
        measurement->temperature_status = APP_TEMPERATURE_BELOW_RANGE;
    }
    else if (measurement->temperature_celsius > APP_PT100_MAX_TEMP_C)
    {
        measurement->temperature_status = APP_TEMPERATURE_ABOVE_RANGE;
    }
    else
    {
        measurement->temperature_status = APP_TEMPERATURE_IN_RANGE;
    }

    return APP_MEASURE_OK;
}

static int32_t APP_SignExtend24(uint32_t raw_code)
{
    return ((int32_t)raw_code << 8) >> 8;
}

static uint8_t APP_IsNearPositiveFullScale(int32_t code_signed)
{
    return (code_signed >= APP_ADC_POSITIVE_FAULT_THRESHOLD) ? 1U : 0U;
}

static uint8_t APP_IsNearNegativeFullScale(int32_t code_signed)
{
    return (code_signed <= APP_ADC_NEGATIVE_FAULT_THRESHOLD) ? 1U : 0U;
}

static App_StepDiagnosis_t APP_DiagnoseStep(App_RtdChannel_t* channel,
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
        return APP_STEP_DIAG_OPEN_COMMON;
    }

    if ((ainp_ov != 0U) && ((pga_ov != 0U) || (near_pos != 0U)))
    {
        return APP_STEP_DIAG_OPEN_POS;
    }

    if ((ainm_ov != 0U) && ((pga_ov != 0U) || (near_neg != 0U)))
    {
        return APP_STEP_DIAG_OPEN_NEG;
    }

    if (error_status != 0U)
    {
        return APP_STEP_DIAG_ADC_ABNORMAL;
    }

    if ((near_pos != 0U) || (near_neg != 0U))
    {
        return APP_STEP_DIAG_ADC_ABNORMAL;
    }

    return APP_STEP_DIAG_NONE;
}

static App_RtdFaultType_t APP_MergeStepDiagnosis(App_RtdMeasurement_t* measurement)
{
    if ((measurement->step1_diag == APP_STEP_DIAG_NONE) &&
        (measurement->step2_diag == APP_STEP_DIAG_NONE))
    {
        measurement->fault_confirmed = 0U;
        return APP_RTD_FAULT_NONE;
    }

    if ((measurement->step1_diag == APP_STEP_DIAG_OPEN_COMMON) ||
        (measurement->step2_diag == APP_STEP_DIAG_OPEN_COMMON))
    {
        measurement->fault_confirmed =
            ((measurement->step1_diag == APP_STEP_DIAG_OPEN_COMMON) &&
             (measurement->step2_diag == APP_STEP_DIAG_OPEN_COMMON)) ? 1U : 0U;
        return APP_RTD_FAULT_OPEN_COMMON;
    }

    if ((measurement->step1_diag == APP_STEP_DIAG_OPEN_POS) &&
        (measurement->step2_diag == APP_STEP_DIAG_OPEN_POS))
    {
        measurement->fault_confirmed = 1U;
        return APP_RTD_FAULT_OPEN_POS;
    }

    if ((measurement->step1_diag == APP_STEP_DIAG_OPEN_NEG) &&
        (measurement->step2_diag == APP_STEP_DIAG_OPEN_NEG))
    {
        measurement->fault_confirmed = 1U;
        return APP_RTD_FAULT_OPEN_NEG;
    }

    measurement->fault_confirmed = 0U;
    return APP_RTD_FAULT_ADC_ABNORMAL;
}

static float APP_CalculateRTDResistance(float averaged_code, App_RtdChannel_t* channel)
{
    uint32_t pga;

    pga = 1u << (channel->adc_init.PGA & 7u);
    return averaged_code * APP_REFERENCE_RESISTOR_OHMS / ((float)(1UL << 22) * (float)pga);
}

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

static const char* APP_GetFaultName(App_RtdFaultType_t fault_type)
{
    switch (fault_type)
    {
        case APP_RTD_FAULT_OPEN_POS:
            return "OPEN_POS";
        case APP_RTD_FAULT_OPEN_NEG:
            return "OPEN_NEG";
        case APP_RTD_FAULT_OPEN_COMMON:
            return "OPEN_COMMON";
        case APP_RTD_FAULT_ADC_ABNORMAL:
            return "ADC_ABNORMAL";
        default:
            return "NONE";
    }
}

static const char* APP_GetStepDiagnosisName(App_StepDiagnosis_t step_diag)
{
    switch (step_diag)
    {
        case APP_STEP_DIAG_OPEN_POS:
            return "OPEN_POS";
        case APP_STEP_DIAG_OPEN_NEG:
            return "OPEN_NEG";
        case APP_STEP_DIAG_OPEN_COMMON:
            return "OPEN_COMMON";
        case APP_STEP_DIAG_ADC_ABNORMAL:
            return "ADC_ABNORMAL";
        default:
            return "NONE";
    }
}

static const char* APP_GetFaultSideName(App_RtdChannel_t* channel,
                                        App_RtdFaultType_t fault_type)
{
    if (fault_type == APP_RTD_FAULT_OPEN_POS)
    {
        return channel->positive_side_name;
    }

    if (fault_type == APP_RTD_FAULT_OPEN_NEG)
    {
        return channel->negative_side_name;
    }

    return "";
}

static void APP_LogMeasurement(uint32_t sample_index,
                               App_RtdChannel_t* channel,
                               App_RtdMeasurement_t* measurement)
{
    App_FixedMillivolts_t formatted_raw_rtd;
    App_FixedMillivolts_t formatted_rtd;
    App_FixedMillivolts_t formatted_temp;

    formatted_raw_rtd = APP_FormatMillivolts(measurement->raw_resistance_ohms);
    formatted_rtd = APP_FormatMillivolts(measurement->resistance_ohms);

    if (measurement->temperature_status == APP_TEMPERATURE_IN_RANGE)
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
               (measurement->temperature_status == APP_TEMPERATURE_BELOW_RANGE) ? "UNDER" : "OVER");
}

static void APP_LogFault(uint32_t sample_index,
                         App_RtdChannel_t* channel,
                         App_RtdMeasurement_t* measurement)
{
    if ((measurement->fault_type == APP_RTD_FAULT_OPEN_POS) ||
        (measurement->fault_type == APP_RTD_FAULT_OPEN_NEG))
    {
        Log_Printf("S%lu CH=%s FAULT=%s SIDE=%s CONFIRM=%u ERR1=%08lx ERR2=%08lx\r\n",
                   (unsigned long)sample_index,
                   channel->name,
                   APP_GetFaultName(measurement->fault_type),
                   APP_GetFaultSideName(channel, measurement->fault_type),
                   (unsigned int)measurement->fault_confirmed,
                   (unsigned long)measurement->error_status1,
                   (unsigned long)measurement->error_status2);
        return;
    }

    if (measurement->fault_type == APP_RTD_FAULT_OPEN_COMMON)
    {
        Log_Printf("S%lu CH=%s FAULT=%s CONFIRM=%u ERR1=%08lx ERR2=%08lx\r\n",
                   (unsigned long)sample_index,
                   channel->name,
                   APP_GetFaultName(measurement->fault_type),
                   (unsigned int)measurement->fault_confirmed,
                   (unsigned long)measurement->error_status1,
                   (unsigned long)measurement->error_status2);
        return;
    }

    Log_Printf("S%lu CH=%s FAULT=%s STEP1=%s STEP2=%s ERR1=%08lx ERR2=%08lx\r\n",
               (unsigned long)sample_index,
               channel->name,
               APP_GetFaultName(measurement->fault_type),
               APP_GetStepDiagnosisName(measurement->step1_diag),
               APP_GetStepDiagnosisName(measurement->step2_diag),
               (unsigned long)measurement->error_status1,
               (unsigned long)measurement->error_status2);
}

static void APP_LogFailure(uint32_t sample_index,
                           App_RtdChannel_t* channel,
                           App_RtdMeasurement_t* measurement,
                           App_MeasureStatus_t status)
{
    const char* step_name;
    (void)measurement;

    step_name = (status == APP_MEASURE_STEP1_TIMEOUT) ? "Step1" : "Step2";
    Log_Printf("S%lu CH=%s FAULT=TIMEOUT STEP=%s\r\n",
               (unsigned long)sample_index,
               channel->name,
               step_name);
}

/*********************************End of File**********************************/
