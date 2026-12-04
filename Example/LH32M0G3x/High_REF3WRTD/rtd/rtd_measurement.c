/******************************************************************************
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************/

#include "rtd_measurement.h"
#include "pt100.h"

#include "log/log.h"

/* Private define ------------------------------------------------------------*/
#define APP_IEXC_CURRENT_UA             250.0f
#define APP_REFERENCE_RESISTOR_OHMS     2210.0f
#define APP_REFERENCE_MV                ((APP_IEXC_CURRENT_UA * APP_REFERENCE_RESISTOR_OHMS) / 1000.0f)
#define APP_ROUTE_SHORT_SETTLING_LOOPS  1600U
#define APP_ROUTE_EXTENDED_SETTLING_MS  20U
#define APP_ADC_FULL_SCALE_CODE         ((int32_t)(1UL << 23))
#define APP_ADC_NEAR_FULL_SCALE_PERCENT 98U
#define APP_ADC_POSITIVE_FAULT_THRESHOLD \
    ((APP_ADC_FULL_SCALE_CODE * (int32_t)APP_ADC_NEAR_FULL_SCALE_PERCENT) / 100)
#define APP_ADC_NEGATIVE_FAULT_THRESHOLD (-APP_ADC_POSITIVE_FAULT_THRESHOLD)
#define APP_ADC0_ERROR_MASK \
    (ADC_ERROR_MEM_CRC | ADC0_ERROR_PGA_OV | ADC0_ERROR_AINP_OV | ADC0_ERROR_AINP_UV | \
     ADC0_ERROR_AINM_OV | ADC0_ERROR_AINM_UV)

typedef struct {
    uint32_t integer_part;
    uint32_t fractional_part;
    uint8_t is_negative;
} App_Fixed3_t;

/* Private variable ----------------------------------------------------------*/
static ADC_InitTypeDef g_rtd_adc_init = {
    ADC_MODE_SINGLE_CONVERSION,
    ADC_TRIGGER_SOFTWARE,
    ADC0_AINP_AIN0,
    ADC0_AINM_AIN1,
    ADC_PGA_GAIN_1,
    ADC_SPS_12P5,
    ADC_CODE_BIPOLAR,
    ADC_REF_REFP_to_REFN,
    ENABLE,
    ENABLE,
    DISABLE,
    0U,
    APP_REFERENCE_MV
};

static const RtdMeasurementHardwareConfig_t g_hardware_config = {
    ADC_0,
    ADC0_AINP_AIN0,
    ADC0_AINM_AIN1,
    EXC_CURRENT_AIN4,
    EXC_CURRENT_AIN5,
    EXC_CURRENT_250uA,
    EXC_CURRENT_250uA
};

static RtdMeasurementResult_t g_rtd_result;
static uint32_t g_sample_counter;
static uint8_t g_startup_warmup_pending;

/* Private declaration -------------------------------------------------------*/
static void APP_LogStartup(void);
static uint8_t APP_InitReference(void);
static void APP_WaitForStartupSettling(void);
static uint8_t APP_ReadSingleSample(uint32_t* raw_code, uint32_t* error_status, float* voltage_mv);
static uint8_t APP_ReadSettledSample(uint8_t extended_settling,
                                     uint32_t* raw_code,
                                     uint32_t* error_status,
                                     float* voltage_mv);
static int32_t APP_SignExtend24(uint32_t raw_code);
static uint8_t APP_IsNearPositiveFullScale(int32_t code_signed);
static uint8_t APP_IsNearNegativeFullScale(int32_t code_signed);
static RtdFaultType_t APP_DiagnoseSample(uint32_t error_status, int32_t code_signed);
static void APP_UpdateTemperatureStatus(RtdMeasurementResult_t* result);
static App_Fixed3_t APP_FormatFixed3(float value);
static void APP_LogMeasurement(uint32_t sample_index, RtdMeasurementResult_t* result);
static void APP_LogFault(uint32_t sample_index, RtdMeasurementResult_t* result);

/* Public functions ----------------------------------------------------------*/
uint8_t RtdMeasurement_Init(void)
{
    APP_LogStartup();

    g_sample_counter = 0U;
    g_startup_warmup_pending = 1U;
    g_rtd_result = (RtdMeasurementResult_t){0};

    if (LHL_SysTick_Init(LHL_TICK_PRIO_LOWEST) != LHL_OK)
    {
        Log_Printf("RTD SysTick init failed\r\n");
        return 0U;
    }

    LHL_ADC_DeInit(ADC_0);

    if (APP_InitReference() == 0U)
    {
        Log_Printf("RTD REF init failed\r\n");
        return 0U;
    }

    if (LHL_ADC_Init(ADC_0, &g_rtd_adc_init) != LHL_OK)
    {
        Log_Printf("RTD ADC0 init failed\r\n");
        return 0U;
    }

    LHL_ADC_ErrorConfig(APP_ADC0_ERROR_MASK, ENABLE);

    /* 对于单通道应用，在初始化时固定开启激励电流即可，避免每次轮询时启停导致的电压突变和欠压(UV)误报警 */
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC0,
                                   g_hardware_config.src0_current,
                                   g_hardware_config.src0_channel);
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC1,
                                   g_hardware_config.src1_current,
                                   g_hardware_config.src1_channel);

    return 1U;
}

RtdMeasurementStatus_t RtdMeasurement_Channel(uint8_t channel_index, RtdMeasurementResult_t* result)
{
    uint8_t extended_settling;

    if ((channel_index >= RTD_MEASUREMENT_CHANNEL_COUNT) || (result == 0))
    {
        return RTD_MEASUREMENT_TIMEOUT;
    }

    *result = (RtdMeasurementResult_t){0};
    extended_settling = g_startup_warmup_pending;

    if (extended_settling != 0U)
    {
        APP_WaitForStartupSettling();
    }

    if (APP_ReadSettledSample(extended_settling,
                              &result->raw_code,
                              &result->error_status,
                              &result->voltage_mv) == 0U)
    {
        result->fault_type = RTD_MEASUREMENT_FAULT_TIMEOUT;
        return RTD_MEASUREMENT_TIMEOUT;
    }

    g_startup_warmup_pending = 0U;
    result->code_signed = APP_SignExtend24(result->raw_code);
    result->fault_type = APP_DiagnoseSample(result->error_status, result->code_signed);

    if (result->fault_type != RTD_MEASUREMENT_FAULT_NONE)
    {
        return RTD_MEASUREMENT_OK;
    }

    result->raw_resistance_ohms =
        RtdMeasurement_CodeToResistanceOhms((float)result->code_signed, g_rtd_adc_init.PGA);
    result->resistance_ohms = result->raw_resistance_ohms;
    result->temperature_celsius = CalTemByRes(result->resistance_ohms);
    APP_UpdateTemperatureStatus(result);

    return RTD_MEASUREMENT_OK;
}

void RtdMeasurement_Poll(void)
{
    RtdMeasurementStatus_t status;

    status = RtdMeasurement_Channel(0U, &g_rtd_result);
    if (status != RTD_MEASUREMENT_OK)
    {
        Log_Printf("S%lu CH=RTD0 FAULT=TIMEOUT\r\n", (unsigned long)g_sample_counter);
    }
    else if (g_rtd_result.fault_type != RTD_MEASUREMENT_FAULT_NONE)
    {
        APP_LogFault(g_sample_counter, &g_rtd_result);
    }
    else
    {
        APP_LogMeasurement(g_sample_counter, &g_rtd_result);
    }

    g_sample_counter++;
}

RtdMeasurementResult_t* RtdMeasurement_GetResults(void)
{
    return &g_rtd_result;
}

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

const char* RtdMeasurement_GetFaultSideName(uint8_t channel_index, RtdFaultType_t fault_type)
{
    if (channel_index >= RTD_MEASUREMENT_CHANNEL_COUNT)
    {
        return "";
    }

    if (fault_type == RTD_MEASUREMENT_FAULT_OPEN_POS)
    {
        return "AIN0(+)/AIN4(IEXC0)";
    }

    if (fault_type == RTD_MEASUREMENT_FAULT_OPEN_NEG)
    {
        return "AIN1(-)/AIN5(IEXC1)";
    }

    return "";
}

float RtdMeasurement_GetReferenceResistorOhms(void)
{
    return APP_REFERENCE_RESISTOR_OHMS;
}

float RtdMeasurement_GetReferenceVoltageMv(void)
{
    return APP_REFERENCE_MV;
}

float RtdMeasurement_CodeToResistanceOhms(float code, ADC_PGA_t pga)
{
    uint32_t gain;

    gain = 1UL << ((uint32_t)pga & 7U);
    return code * APP_REFERENCE_RESISTOR_OHMS / ((float)(1UL << 23) * (float)gain);
}

const RtdMeasurementHardwareConfig_t* RtdMeasurement_GetHardwareConfig(void)
{
    return &g_hardware_config;
}

/* Private functions ---------------------------------------------------------*/
static void APP_LogStartup(void)
{
    Log_Printf("\r\n==== High_REF3WRTD Bring-up ====\r\n");
    Log_Printf("REF=external VREF+/VREF-, RREF=2210ohm, VREF=552.5mV\r\n");
    Log_Printf("RTD0: IEXC0=AIN4 250uA, IEXC1=AIN5 250uA, ADC0=AIN0-AIN1\r\n");
}

static uint8_t APP_InitReference(void)
{
    REF_InitTypeDef ref_init;

    ref_init.VREF = REF_INTERNAL_OFF;
    ref_init.VREF_Boost = DISABLE;
    ref_init.VDRIVE = REF_INTERNAL_OFF;
    ref_init.VDRIVE_Boost = DISABLE;

    return (LHL_REF_Init(&ref_init) == LHL_OK) ? 1U : 0U;
}

static void APP_WaitForStartupSettling(void)
{
    LHL_Delay(APP_ROUTE_EXTENDED_SETTLING_MS);
}

static uint8_t APP_ReadSingleSample(uint32_t* raw_code, uint32_t* error_status, float* voltage_mv)
{
    LHL_ADC_Start(ADC_0);
    if (LHL_ADC_PollForConversion(ADC_0, RTD_MEASUREMENT_ADC_TIMEOUT) != LHL_OK)
    {
        return 0U;
    }

    *raw_code = LHL_ADC_GetData(ADC_0);
    *error_status = (pADC->ERROR_STATUS & APP_ADC0_ERROR_MASK);
    *voltage_mv = LHL_ADC_GetVoltage(*raw_code, &g_rtd_adc_init);

    return 1U;
}

static uint8_t APP_ReadSettledSample(uint8_t extended_settling,
                                     uint32_t* raw_code,
                                     uint32_t* error_status,
                                     float* voltage_mv)
{
    uint32_t dummy_code;
    uint32_t dummy_error;
    float dummy_voltage;

    if (extended_settling != 0U)
    {
        if (APP_ReadSingleSample(&dummy_code, &dummy_error, &dummy_voltage) == 0U)
        {
            return 0U;
        }
    }

    return APP_ReadSingleSample(raw_code, error_status, voltage_mv);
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

static RtdFaultType_t APP_DiagnoseSample(uint32_t error_status, int32_t code_signed)
{
    uint8_t ainp_ov;
    uint8_t ainp_uv;
    uint8_t ainm_ov;
    uint8_t ainm_uv;
    uint8_t near_pos;
    uint8_t near_neg;

    ainp_ov = ((error_status & ADC0_ERROR_AINP_OV) != 0U) ? 1U : 0U;
    ainp_uv = ((error_status & ADC0_ERROR_AINP_UV) != 0U) ? 1U : 0U;
    ainm_ov = ((error_status & ADC0_ERROR_AINM_OV) != 0U) ? 1U : 0U;
    ainm_uv = ((error_status & ADC0_ERROR_AINM_UV) != 0U) ? 1U : 0U;

    near_pos = APP_IsNearPositiveFullScale(code_signed);
    near_neg = APP_IsNearNegativeFullScale(code_signed);

    /* 高边断线 (High-side open / Wire1): AINP 为过压(OV)，AINM可能为欠压(UV)，ADC数据满正偏 */
    if ((near_pos != 0U) && (ainp_ov != 0U))
    {
        return RTD_MEASUREMENT_FAULT_OPEN_POS;
    }

    /* 低边断线 (Low-side open / Wire2): AINM 为过压(OV)，AINP 为欠压(UV)，ADC数据满负偏 */
    if ((near_neg != 0U) && (ainm_ov != 0U))
    {
        return RTD_MEASUREMENT_FAULT_OPEN_NEG;
    }

    /* 公共端断线 (Common open / Wire3): AINP 和 AINM 均过压(OV)，由于无回流路径导致均被拉高 */
    if ((ainp_ov != 0U) && (ainm_ov != 0U))
    {
        return RTD_MEASUREMENT_FAULT_OPEN_COMMON;
    }

    /* 后备诊断逻辑（防漏网之鱼） */
    if ((ainp_ov != 0U) || (near_pos != 0U))
    {
        return RTD_MEASUREMENT_FAULT_OPEN_POS;
    }

    if ((ainm_ov != 0U) || (near_neg != 0U))
    {
        return RTD_MEASUREMENT_FAULT_OPEN_NEG;
    }

    if (error_status != 0U)
    {
        return RTD_MEASUREMENT_FAULT_ADC_ABNORMAL;
    }

    return RTD_MEASUREMENT_FAULT_NONE;
}

static void APP_UpdateTemperatureStatus(RtdMeasurementResult_t* result)
{
    if (result->temperature_celsius < RTD_MEASUREMENT_PT100_MIN_TEMP_C)
    {
        result->temperature_status = RTD_MEASUREMENT_TEMPERATURE_BELOW_RANGE;
    }
    else if (result->temperature_celsius > RTD_MEASUREMENT_PT100_MAX_TEMP_C)
    {
        result->temperature_status = RTD_MEASUREMENT_TEMPERATURE_ABOVE_RANGE;
    }
    else
    {
        result->temperature_status = RTD_MEASUREMENT_TEMPERATURE_IN_RANGE;
    }
}

static App_Fixed3_t APP_FormatFixed3(float value)
{
    App_Fixed3_t formatted;
    float absolute_value;
    float fractional_value;

    formatted.is_negative = 0U;
    if (value < 0.0f)
    {
        formatted.is_negative = 1U;
        absolute_value = -value;
    }
    else
    {
        absolute_value = value;
    }

    formatted.integer_part = (uint32_t)absolute_value;
    fractional_value = (absolute_value - (float)formatted.integer_part) * 1000.0f + 0.5f;
    formatted.fractional_part = (uint32_t)fractional_value;
    if (formatted.fractional_part >= 1000U)
    {
        formatted.integer_part += 1U;
        formatted.fractional_part -= 1000U;
    }

    return formatted;
}

static void APP_LogMeasurement(uint32_t sample_index, RtdMeasurementResult_t* result)
{
    App_Fixed3_t raw_rtd;
    App_Fixed3_t temp;

    raw_rtd = APP_FormatFixed3(result->resistance_ohms);
    if (result->temperature_status == RTD_MEASUREMENT_TEMPERATURE_IN_RANGE)
    {
        temp = APP_FormatFixed3(result->temperature_celsius);
        Log_Printf("S%lu CH=RTD0 RTD=%s%lu.%03luohm TEMP=%s%lu.%03luC CODE=%ld ERR=%08lx\r\n",
                   (unsigned long)sample_index,
                   (raw_rtd.is_negative != 0U) ? "-" : "",
                   (unsigned long)raw_rtd.integer_part,
                   (unsigned long)raw_rtd.fractional_part,
                   (temp.is_negative != 0U) ? "-" : "",
                   (unsigned long)temp.integer_part,
                   (unsigned long)temp.fractional_part,
                   (long)result->code_signed,
                   (unsigned long)result->error_status);
        return;
    }

    Log_Printf("S%lu CH=RTD0 RTD=%s%lu.%03luohm TEMP=%s CODE=%ld ERR=%08lx\r\n",
               (unsigned long)sample_index,
               (raw_rtd.is_negative != 0U) ? "-" : "",
               (unsigned long)raw_rtd.integer_part,
               (unsigned long)raw_rtd.fractional_part,
               (result->temperature_status == RTD_MEASUREMENT_TEMPERATURE_BELOW_RANGE) ? "UNDER" : "OVER",
               (long)result->code_signed,
               (unsigned long)result->error_status);
}

static void APP_LogFault(uint32_t sample_index, RtdMeasurementResult_t* result)
{
    Log_Printf("S%lu CH=RTD0 FAULT=%s SIDE=%s CODE=%ld ERR=%08lx\r\n",
               (unsigned long)sample_index,
               RtdMeasurement_GetFaultName(result->fault_type),
               RtdMeasurement_GetFaultSideName(0U, result->fault_type),
               (long)result->code_signed,
               (unsigned long)result->error_status);
}

/*********************************End of File**********************************/
