/******************************************************************************
 * rtd_measurement_test.c - Host test for RTD startup warmup and NVR log
 ******************************************************************************/

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lh32m0xx_lhl.h"
#include "log/log.h"
#include "nvr/nvr_params.h"
#include "rtd/rtd_measurement.h"

#ifndef LOG_PRINTF_BUFFER_SIZE
#define LOG_PRINTF_BUFFER_SIZE 128U
#endif

typedef struct {
    uint32_t raw_code;
    uint32_t error_status;
} SimAdcSample_t;

static ADC_SUBSYS_TypeDef g_adc_regs;
ADC_SUBSYS_TypeDef* const pADC = &g_adc_regs;

static SimAdcSample_t s_adc0_samples[16];
static SimAdcSample_t s_adc1_samples[16];
static size_t s_adc0_sample_count;
static size_t s_adc1_sample_count;
static size_t s_adc0_sample_index;
static size_t s_adc1_sample_index;

static char s_log_buffer[16384];
static size_t s_log_length;

static void TestAssert(bool condition, const char* message)
{
    if (!condition)
    {
        fprintf(stderr, "[FAIL] %s\n", message);
        exit(1);
    }
    printf("[PASS] %s\n", message);
}

static size_t CountSubstring(const char* haystack, const char* needle)
{
    size_t count = 0U;
    const char* cursor = haystack;
    size_t needle_len = strlen(needle);

    while ((cursor = strstr(cursor, needle)) != NULL)
    {
        count++;
        cursor += needle_len;
    }

    return count;
}

static void ResetSimulation(void)
{
    memset(&g_adc_regs, 0, sizeof(g_adc_regs));
    memset(s_adc0_samples, 0, sizeof(s_adc0_samples));
    memset(s_adc1_samples, 0, sizeof(s_adc1_samples));
    s_adc0_sample_count = 0U;
    s_adc1_sample_count = 0U;
    s_adc0_sample_index = 0U;
    s_adc1_sample_index = 0U;
    memset(s_log_buffer, 0, sizeof(s_log_buffer));
    s_log_length = 0U;
}

static void AddAdc0Sample(uint32_t raw_code, uint32_t error_status)
{
    s_adc0_samples[s_adc0_sample_count].raw_code = raw_code;
    s_adc0_samples[s_adc0_sample_count].error_status = error_status;
    s_adc0_sample_count++;
}

static void AddAdc1Sample(uint32_t raw_code, uint32_t error_status)
{
    s_adc1_samples[s_adc1_sample_count].raw_code = raw_code;
    s_adc1_samples[s_adc1_sample_count].error_status = error_status;
    s_adc1_sample_count++;
}

int Log_Printf(const char* format, ...)
{
    char line_buffer[LOG_PRINTF_BUFFER_SIZE];
    int written;
    va_list args;

    va_start(args, format);
    written = vsnprintf(line_buffer, sizeof(line_buffer), format, args);
    va_end(args);

    if (written > 0)
    {
        size_t append_len = strlen(line_buffer);
        if (append_len >= (sizeof(s_log_buffer) - s_log_length))
        {
            append_len = sizeof(s_log_buffer) - s_log_length - 1U;
        }
        memcpy(&s_log_buffer[s_log_length], line_buffer, append_len);
        s_log_length += append_len;
        if (s_log_length >= sizeof(s_log_buffer))
        {
            s_log_length = sizeof(s_log_buffer) - 1U;
        }
    }

    return written;
}

LHL_StatusTypeDef LHL_SysTick_Init(uint32_t priority)
{
    (void)priority;
    return LHL_OK;
}

void LHL_Delay(uint32_t delay_ms)
{
    (void)delay_ms;
}

LHL_StatusTypeDef LHL_REF_Init(REF_InitTypeDef* init)
{
    (void)init;
    return LHL_OK;
}

LHL_StatusTypeDef LHL_ADC_Init(ADC_ID_t adc, ADC_InitTypeDef* init)
{
    (void)adc;
    (void)init;
    return LHL_OK;
}

void LHL_ADC_DeInit(ADC_ID_t adc)
{
    (void)adc;
}

void LHL_ADC_ErrorConfig(uint32_t adc_errs, FunctionalState new_state)
{
    (void)adc_errs;
    (void)new_state;
}

void LHL_ADC_StopExcitationCurrent(IEXC_SOURCE_t source)
{
    (void)source;
}

void LHL_ADC_StartExcitationCurrent(IEXC_SOURCE_t source, IEXC_RANGE_t range, IEXC_CHANNEL_t channel)
{
    (void)source;
    (void)range;
    (void)channel;
}

void LHL_ADC_Start(ADC_ID_t adc)
{
    (void)adc;
}

LHL_StatusTypeDef LHL_ADC_PollForConversion(ADC_ID_t adc, uint32_t timeout)
{
    (void)adc;
    (void)timeout;
    return LHL_OK;
}

uint32_t LHL_ADC_GetData(ADC_ID_t adc)
{
    if (adc == ADC_0)
    {
        TestAssert(s_adc0_sample_index < s_adc0_sample_count, "ADC0 sample available");
        pADC->ERROR_STATUS = s_adc0_samples[s_adc0_sample_index].error_status;
        return s_adc0_samples[s_adc0_sample_index++].raw_code;
    }

    TestAssert(s_adc1_sample_index < s_adc1_sample_count, "ADC1 sample available");
    pADC->ERROR_STATUS = s_adc1_samples[s_adc1_sample_index].error_status;
    return s_adc1_samples[s_adc1_sample_index++].raw_code;
}

float LHL_ADC_GetVoltage(uint32_t raw_data, ADC_InitTypeDef* init)
{
    (void)init;
    return (float)raw_data / 1000.0f;
}

static void PrepareNvrState(void)
{
    NVR_Params_t params;

    NVR_Init();
    NVR_GetAllParams(&params);
    params.ch1_is_valid = 1U;
    params.ch1_gain = 1.250f;
    params.ch1_offset = 0.500f;
    params.ch2_is_valid = 1U;
    params.ch2_gain = 0.750f;
    params.ch2_offset = -0.250f;
    params.slave_addr = 0x52U;
    params.baud_code = 4U;
    params.parity_code = 2U;
    NVR_SetRuntimeParams(&params);
}

static void PrepareSamples(void)
{
    /* RTD0 first step: first raw sample is a transient underflow, next two are clean. */
    AddAdc0Sample(190000U, ADC0_ERROR_AINM_UV | ADC0_ERROR_AINP_UV);
    AddAdc0Sample(190000U, 0U);
    AddAdc0Sample(190000U, 0U);

    /* RTD1 first frame: clean samples. */
    AddAdc1Sample(190500U, 0U);
    AddAdc1Sample(190500U, 0U);

    /* Second frame: all clean. */
    AddAdc0Sample(190000U, 0U);
    AddAdc0Sample(190000U, 0U);
    AddAdc1Sample(190500U, 0U);
    AddAdc1Sample(190500U, 0U);
}

static void Test_StartupWarmupAndNvrLog(void)
{
    RtdMeasurementResult_t results[RTD_MEASUREMENT_CHANNEL_COUNT];

    printf("=== Test: Startup Warmup And NVR Log ===\n");
    ResetSimulation();
    PrepareNvrState();
    PrepareSamples();

    TestAssert(RtdMeasurement_Init() == 1U, "RtdMeasurement_Init succeeds");

    RtdMeasurement_PollAll(results);

    TestAssert(strstr(s_log_buffer, "RTD startup warmup:") != NULL,
               "first-frame warmup log printed");
    TestAssert(strstr(s_log_buffer,
                      "addr=0x52 baud_code=4 baud=14400 parity=2") != NULL,
               "NVR comm params include baud code and actual baud in warmup log");
    TestAssert(strstr(s_log_buffer, "CH1(v=1 g=1.250 off=0.500)") != NULL,
               "CH1 NVR calib params included in warmup log");
    TestAssert(strstr(s_log_buffer, "CH2(v=1 g=0.750 off=-0.250)") != NULL,
               "CH2 NVR calib params included in warmup log");
    TestAssert(strstr(s_log_buffer, "S0 CH=RTD0 FAULT=ADC_ABNORMAL") == NULL,
               "RTD0 first frame no longer reports ADC_ABNORMAL");
    TestAssert(results[0].fault_type == RTD_MEASUREMENT_FAULT_NONE,
               "RTD0 first frame result is clean");
    TestAssert(results[1].fault_type == RTD_MEASUREMENT_FAULT_NONE,
               "RTD1 first frame result is clean");

    RtdMeasurement_PollAll(results);
    TestAssert(CountSubstring(s_log_buffer, "RTD startup warmup:") == 1U,
               "warmup log prints only once");
}

static void Test_PollChannelOnlySamplesSelectedChannel(void)
{
    RtdMeasurementResult_t* results;

    printf("=== Test: Poll Channel Only Samples Selected Channel ===\n");
    ResetSimulation();
    PrepareNvrState();

    AddAdc1Sample(190500U, 0U);
    AddAdc1Sample(190500U, 0U);
    AddAdc1Sample(190500U, 0U);

    TestAssert(RtdMeasurement_Init() == 1U, "RtdMeasurement_Init succeeds");

    RtdMeasurement_PollChannel(1U);
    results = RtdMeasurement_GetResults();

    TestAssert(s_adc0_sample_index == 0U, "single-channel poll does not sample ADC0");
    TestAssert(s_adc1_sample_index == 3U, "single-channel poll samples only ADC1");
    TestAssert(results[1].fault_type == RTD_MEASUREMENT_FAULT_NONE,
               "selected channel result is updated");
}

int main(void)
{
    printf("========================================\n");
    printf("RTD Measurement Test Suite\n");
    printf("========================================\n\n");

    Test_StartupWarmupAndNvrLog();
    Test_PollChannelOnlySamplesSelectedChannel();

    printf("\nAll rtd_measurement tests passed.\n");
    return 0;
}
