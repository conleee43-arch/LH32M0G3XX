/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "rtd_resistance_calibration.h"

/* Private variable ----------------------------------------------------------*/
static const APP_RtdCalibrationParams_t g_rtd_calibration_params[APP_RTD_CALIBRATION_CHANNEL_COUNT] = {
    {
        0U,
        1U,
        1.0f,
        0.0f
    },
    {
        0U,
        1U,
        1.0f,
        0.0f
    }
};

/* Private declaration -------------------------------------------------------*/
static const APP_RtdCalibrationParams_t* APP_GetCalibrationParams(uint32_t channel_index);

/* Functions -----------------------------------------------------------------*/
void APP_RtdCalibration_Init(void)
{
}

static const APP_RtdCalibrationParams_t* APP_GetCalibrationParams(uint32_t channel_index)
{
    if (channel_index >= APP_RTD_CALIBRATION_CHANNEL_COUNT)
    {
        return (const APP_RtdCalibrationParams_t*)0;
    }

    return &g_rtd_calibration_params[channel_index];
}

float APP_RtdCalibration_Apply(uint32_t channel_index, float raw_resistance_ohms)
{
    const APP_RtdCalibrationParams_t* params;

    params = APP_GetCalibrationParams(channel_index);
    if ((params == (const APP_RtdCalibrationParams_t*)0) || (params->is_valid == 0U))
    {
        return raw_resistance_ohms;
    }

    return (raw_resistance_ohms * params->gain) + params->offset_ohms;
}

/*********************************End of File**********************************/