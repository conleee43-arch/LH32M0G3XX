/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __RTD_RESISTANCE_CALIBRATION_H
#define __RTD_RESISTANCE_CALIBRATION_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

#define APP_RTD_CALIBRATION_CHANNEL_COUNT  2U

typedef enum {
    APP_RTD_CALIBRATION_CHANNEL_0 = 0U,
    APP_RTD_CALIBRATION_CHANNEL_1 = 1U
} APP_RtdCalibrationChannel_t;

typedef struct {
    uint8_t is_valid;
    uint16_t version;
    float gain;
    float offset_ohms;
} APP_RtdCalibrationParams_t;

void APP_RtdCalibration_Init(void);
float APP_RtdCalibration_Apply(uint32_t channel_index, float raw_resistance_ohms);

#ifdef __cplusplus
}
#endif

#endif

/*********************************End of File**********************************/