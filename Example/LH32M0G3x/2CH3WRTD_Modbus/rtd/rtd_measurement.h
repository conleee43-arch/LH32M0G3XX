/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __RTD_MEASUREMENT_H
#define __RTD_MEASUREMENT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

/* Public define -------------------------------------------------------------*/
#define RTD_MEASUREMENT_CHANNEL_COUNT        2U
#define RTD_MEASUREMENT_ADC_TIMEOUT          6000000UL /* LHL_MAX_TIMEOUT */

#define RTD_MEASUREMENT_PT100_MIN_TEMP_C     (-200.0f)
#define RTD_MEASUREMENT_PT100_MAX_TEMP_C     850.0f

typedef enum {
    RTD_MEASUREMENT_OK = 0U,
    RTD_MEASUREMENT_STEP1_TIMEOUT,
    RTD_MEASUREMENT_STEP2_TIMEOUT
} RtdMeasurementStatus_t;

typedef enum {
    RTD_MEASUREMENT_STEP_DIAG_NONE = 0U,
    RTD_MEASUREMENT_STEP_DIAG_OPEN_POS,
    RTD_MEASUREMENT_STEP_DIAG_OPEN_NEG,
    RTD_MEASUREMENT_STEP_DIAG_OPEN_COMMON,
    RTD_MEASUREMENT_STEP_DIAG_ADC_ABNORMAL
} RtdStepDiagnosis_t;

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
    uint32_t code1_raw;
    int32_t code1_signed;
    float voltage1_mv;
    uint32_t error_status1;
    RtdStepDiagnosis_t step1_diag;
    uint32_t code2_raw;
    int32_t code2_signed;
    float voltage2_mv;
    uint32_t error_status2;
    RtdStepDiagnosis_t step2_diag;
    RtdFaultType_t fault_type;
    int32_t averaged_code_signed;
    float averaged_code;
    float averaged_voltage_mv;
    float raw_resistance_ohms;
    float resistance_ohms;
    float temperature_celsius;
    RtdTemperatureStatus_t temperature_status;
} RtdMeasurementResult_t;

/* Public function prototypes --------------------------------------------------*/
/**
 * @brief 初始化RTD测量模块
 * @retval 1 成功, 0 失败
 */
uint8_t RtdMeasurement_Init(void);

/**
 * @brief 执行指定通道的RTD测量
 * @param channel_index 通道索引 (0或1)
 * @param[out] result 测量结果输出
 * @retval RtdMeasurementStatus_t 测量状态
 */
RtdMeasurementStatus_t RtdMeasurement_Channel(uint8_t channel_index, RtdMeasurementResult_t* result);

/**
 * @brief 对所有通道执行RTD测量并自动显示结果
 * @param results 测量结果数组，至少要有RTD_MEASUREMENT_CHANNEL_COUNT个元素
 */
void RtdMeasurement_PollAll(RtdMeasurementResult_t* results);

/**
 * @brief 获取通道的故障名称字符串
 * @param fault_type 故障类型
 * @return 故障名称字符串
 */
const char* RtdMeasurement_GetFaultName(RtdFaultType_t fault_type);

/**
 * @brief 获取通道的故障位置名称
 * @param channel_index 通道索引
 * @param fault_type 故障类型
 * @return 故障位置描述字符串
 */
const char* RtdMeasurement_GetFaultSideName(uint8_t channel_index, RtdFaultType_t fault_type);

/**
 * @brief 多通道测量API (基于最新的adc_chopper_measure逻辑)
 */
void RtdMeasurement_Poll(void);

/**
 * @brief 仅轮询指定 RTD 通道，供校准模式单通道采样使用。
 * @param channel_index 通道索引 (0 或 1)
 */
void RtdMeasurement_PollChannel(uint8_t channel_index);

/**
 * @brief 获取测量结果指针
 */
RtdMeasurementResult_t* RtdMeasurement_GetResults(void);

#ifdef __cplusplus
}
#endif

#endif /* __RTD_MEASUREMENT_H */
