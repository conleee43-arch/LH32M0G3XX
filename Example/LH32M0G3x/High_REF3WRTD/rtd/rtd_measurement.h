/******************************************************************************
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************/

#ifndef __HIGH_REF_RTD_MEASUREMENT_H
#define __HIGH_REF_RTD_MEASUREMENT_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lh32m0xx_lhl.h"

#include <stdint.h>

#define RTD_MEASUREMENT_CHANNEL_COUNT    1U
#define RTD_MEASUREMENT_ADC_TIMEOUT      6000000UL

#define RTD_MEASUREMENT_PT100_MIN_TEMP_C (-200.0f)
#define RTD_MEASUREMENT_PT100_MAX_TEMP_C 850.0f

typedef enum {
    RTD_MEASUREMENT_OK = 0U,
    RTD_MEASUREMENT_TIMEOUT
} RtdMeasurementStatus_t;

typedef enum {
    RTD_MEASUREMENT_FAULT_NONE = 0U,
    RTD_MEASUREMENT_FAULT_OPEN_POS,
    RTD_MEASUREMENT_FAULT_OPEN_NEG,
    RTD_MEASUREMENT_FAULT_OPEN_COMMON,
    RTD_MEASUREMENT_FAULT_ADC_ABNORMAL,
    RTD_MEASUREMENT_FAULT_TIMEOUT
} RtdFaultType_t;

typedef enum {
    RTD_MEASUREMENT_TEMPERATURE_IN_RANGE = 0U,
    RTD_MEASUREMENT_TEMPERATURE_BELOW_RANGE,
    RTD_MEASUREMENT_TEMPERATURE_ABOVE_RANGE
} RtdTemperatureStatus_t;

typedef struct {
    ADC_ID_t adc_id;
    uint8_t adc_ainp;
    uint8_t adc_ainm;
    IEXC_CHANNEL_t src0_channel;
    IEXC_CHANNEL_t src1_channel;
    IEXC_RANGE_t src0_current;
    IEXC_RANGE_t src1_current;
} RtdMeasurementHardwareConfig_t;

typedef struct {
    uint32_t raw_code;
    int32_t code_signed;
    float voltage_mv;
    uint32_t error_status;
    RtdFaultType_t fault_type;
    float raw_resistance_ohms;
    float resistance_ohms;
    float temperature_celsius;
    RtdTemperatureStatus_t temperature_status;
} RtdMeasurementResult_t;

uint8_t RtdMeasurement_Init(void);
RtdMeasurementStatus_t RtdMeasurement_Channel(uint8_t channel_index, RtdMeasurementResult_t* result);
void RtdMeasurement_Poll(void);
RtdMeasurementResult_t* RtdMeasurement_GetResults(void);

const char* RtdMeasurement_GetFaultName(RtdFaultType_t fault_type);
const char* RtdMeasurement_GetFaultSideName(uint8_t channel_index, RtdFaultType_t fault_type);

float RtdMeasurement_GetReferenceResistorOhms(void);
float RtdMeasurement_GetReferenceVoltageMv(void);
float RtdMeasurement_CodeToResistanceOhms(float code, ADC_PGA_t pga);
const RtdMeasurementHardwareConfig_t* RtdMeasurement_GetHardwareConfig(void);

#ifdef __cplusplus
}
#endif

#endif
