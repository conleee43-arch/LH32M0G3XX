/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __RTD_CALIBRATE_H
#define __RTD_CALIBRATE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

/* Public define -------------------------------------------------------------*/
#define RTD_CALIBRATE_CHANNEL_0    0U
#define RTD_CALIBRATE_CHANNEL_1    1U
#define RTD_CALIBRATE_CHANNEL_COUNT 2U

/* Public function prototypes --------------------------------------------------*/
/**
 * @brief Initialize RTD calibration parameters
 */
void RtdCalibrate_Init(void);

/**
 * @brief Apply calibration to a raw resistance value
 * @param channel_index Channel index (0 or 1)
 * @param raw_ohms Raw resistance value in ohms
 * @return Calibrated resistance value in ohms
 */
float RtdCalibrate_Apply(uint8_t channel_index, float raw_ohms);

/**
 * @brief Get calibration parameters for a channel
 * @param channel_index Channel index
 * @param[out] gain Calibration gain
 * @param[out] offset Calibration offset in ohms
 */
void RtdCalibrate_GetParams(uint8_t channel_index, float* gain, float* offset);
void RtdCalibrate_SetParams(uint8_t channel_index, float gain, float offset);
uint8_t RtdCalibrate_Save(void);

#ifdef __cplusplus
}
#endif

#endif /* __RTD_CALIBRATE_H */