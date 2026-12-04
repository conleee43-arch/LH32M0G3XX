#include "rtd/rtd_measurement.h"

#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

static int g_failures;

static void assert_float_close(const char* name, float actual, float expected, float tolerance)
{
    if (fabsf(actual - expected) > tolerance)
    {
        printf("FAIL %s: expected %.6f, got %.6f\n", name, (double)expected, (double)actual);
        g_failures++;
    }
}

static void assert_uint_equal(const char* name, unsigned actual, unsigned expected)
{
    if (actual != expected)
    {
        printf("FAIL %s: expected %u, got %u\n", name, expected, actual);
        g_failures++;
    }
}

static void test_high_ref_constants(void)
{
    assert_uint_equal("channel count", RTD_MEASUREMENT_CHANNEL_COUNT, 1U);
    assert_float_close("reference resistor", RtdMeasurement_GetReferenceResistorOhms(), 2210.0f, 0.001f);
    assert_float_close("reference voltage", RtdMeasurement_GetReferenceVoltageMv(), 552.5f, 0.001f);
}

static void test_code_to_resistance_uses_ratiometric_reference(void)
{
    assert_float_close("full-scale code", RtdMeasurement_CodeToResistanceOhms(8388608.0f, ADC_PGA_GAIN_1), 2210.0f, 0.001f);
    assert_float_close("half-scale code", RtdMeasurement_CodeToResistanceOhms(4194304.0f, ADC_PGA_GAIN_1), 1105.0f, 0.001f);
    assert_float_close("PGA gain 2 full-scale code", RtdMeasurement_CodeToResistanceOhms(8388608.0f, ADC_PGA_GAIN_2), 1105.0f, 0.001f);
}

static void test_fixed_high_side_route(void)
{
    const RtdMeasurementHardwareConfig_t* config = RtdMeasurement_GetHardwareConfig();

    assert_uint_equal("adc id", (unsigned)config->adc_id, (unsigned)ADC_0);
    assert_uint_equal("ainp", config->adc_ainp, (unsigned)ADC0_AINP_AIN0);
    assert_uint_equal("ainm", config->adc_ainm, (unsigned)ADC0_AINM_AIN1);
    assert_uint_equal("src0 channel", (unsigned)config->src0_channel, (unsigned)EXC_CURRENT_AIN4);
    assert_uint_equal("src1 channel", (unsigned)config->src1_channel, (unsigned)EXC_CURRENT_AIN5);
    assert_uint_equal("src0 current", (unsigned)config->src0_current, (unsigned)EXC_CURRENT_250uA);
    assert_uint_equal("src1 current", (unsigned)config->src1_current, (unsigned)EXC_CURRENT_250uA);
}

int main(void)
{
    test_high_ref_constants();
    test_code_to_resistance_uses_ratiometric_reference();
    test_fixed_high_side_route();

    if (g_failures != 0)
    {
        return 1;
    }

    printf("high_ref_rtd_measurement_test passed\n");
    return 0;
}

int Log_Printf(const char* format, ...)
{
    (void)format;
    return 0;
}

static ADC_TypeDef g_adc;
static GPIO_TypeDef g_gpio1;
static UART_TypeDef g_uart1;

ADC_TypeDef* const pADC = &g_adc;
GPIO_TypeDef* const pGPIO1 = &g_gpio1;
UART_TypeDef* const pUART1 = &g_uart1;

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

void LHL_ADC_ErrorConfig(uint32_t errors, FunctionalState state)
{
    (void)errors;
    (void)state;
}

void LHL_ADC_StartExcitationCurrent(IEXC_SOURCE_t source, IEXC_RANGE_t range, IEXC_CHANNEL_t channel)
{
    (void)source;
    (void)range;
    (void)channel;
}

void LHL_ADC_StopExcitationCurrent(IEXC_SOURCE_t source)
{
    (void)source;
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
    (void)adc;
    return 0U;
}

float LHL_ADC_GetVoltage(const uint32_t raw_data, ADC_InitTypeDef* init)
{
    (void)raw_data;
    (void)init;
    return 0.0f;
}

LHL_StatusTypeDef LHL_SysTick_Init(uint32_t priority)
{
    (void)priority;
    return LHL_OK;
}

void LHL_Delay(uint32_t ms)
{
    (void)ms;
}

void LHL_Delay_uS(uint32_t us)
{
    (void)us;
}

void LHL_IWDG_Stop(void)
{
}

void LHL_GPIO_Init(GPIO_TypeDef* gpio, GPIO_InitTypeDef* init)
{
    (void)gpio;
    (void)init;
}

void LHL_GPIO_SetPins(GPIO_TypeDef* gpio, uint32_t pins)
{
    (void)gpio;
    (void)pins;
}

void LHL_GPIO_TogglePin(GPIO_TypeDef* gpio, uint32_t pins)
{
    (void)gpio;
    (void)pins;
}

void LHL_UART_SendData(UART_TypeDef* uart, uint8_t data)
{
    (void)uart;
    (void)data;
}

LHL_StatusTypeDef LHL_UART_Init(UART_TypeDef* uart, UART_InitTypeDef* init)
{
    (void)uart;
    (void)init;
    return LHL_OK;
}
