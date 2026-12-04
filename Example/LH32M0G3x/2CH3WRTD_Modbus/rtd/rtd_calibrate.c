/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "rtd_calibrate.h"
#include "nvr/nvr_params.h"

/* Private Type --------------------------------------------------------------*/
typedef struct {
    uint8_t is_valid;
    float gain;
    float offset_ohms;
} RtdCalibrationParams_t;

/* Private variable ----------------------------------------------------------*/
static RtdCalibrationParams_t g_rtd_calibration_params[RTD_CALIBRATE_CHANNEL_COUNT] = {
    {
        1U, /* Default valid */
        1.0f,
        0.0f
    },
    {
        1U, /* Default valid */
        1.0f,
        0.0f
    }
};

/* Functions -----------------------------------------------------------------*/
void RtdCalibrate_Init(void)
{
    /* 从 NVR 加载校准参数（如果存在有效记录） */
    for (uint8_t ch = 0U; ch < RTD_CALIBRATE_CHANNEL_COUNT; ch++)
    {
        uint8_t is_valid;
        float gain, offset;
        NVR_GetCalibParams(ch, &is_valid, &gain, &offset);

        g_rtd_calibration_params[ch].is_valid = is_valid;
        g_rtd_calibration_params[ch].gain = gain;
        g_rtd_calibration_params[ch].offset_ohms = offset;
    }
}

float RtdCalibrate_Apply(uint8_t channel_index, float raw_ohms)
{
    if (channel_index >= RTD_CALIBRATE_CHANNEL_COUNT)
    {
        return raw_ohms;
    }

    RtdCalibrationParams_t* params = &g_rtd_calibration_params[channel_index];
    if (params->is_valid == 0U)
    {
        return raw_ohms;
    }

    return (raw_ohms * params->gain) + params->offset_ohms;
}

void RtdCalibrate_GetParams(uint8_t channel_index, float* gain, float* offset)
{
    if (channel_index < RTD_CALIBRATE_CHANNEL_COUNT)
    {
        *gain = g_rtd_calibration_params[channel_index].gain;
        *offset = g_rtd_calibration_params[channel_index].offset_ohms;
    }
}

void RtdCalibrate_SetParams(uint8_t channel_index, float gain, float offset)
{
    if (channel_index < RTD_CALIBRATE_CHANNEL_COUNT)
    {
        g_rtd_calibration_params[channel_index].gain = gain;
        g_rtd_calibration_params[channel_index].offset_ohms = offset;
        g_rtd_calibration_params[channel_index].is_valid = 1U;
    }
}

uint8_t RtdCalibrate_Save(void)
{
    /* 同步当前 RAM 校准参数到 NVR RAM 镜像 */
    for (uint8_t ch = 0U; ch < RTD_CALIBRATE_CHANNEL_COUNT; ch++)
    {
        RtdCalibrationParams_t* params = &g_rtd_calibration_params[ch];
        NVR_SetCalibParams(ch, params->is_valid, params->gain, params->offset_ohms);
    }

    /* 写入 Flash */
    return NVR_Save();
}

/*********************************End of File**********************************/