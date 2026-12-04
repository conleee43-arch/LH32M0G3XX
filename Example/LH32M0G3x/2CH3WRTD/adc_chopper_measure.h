/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __ADC_CHOPPER_MEASURE_H
#define __ADC_CHOPPER_MEASURE_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>

uint8_t ADC_ChopperMeasure_Init(void);
void ADC_ChopperMeasure_PollAllCalibrated(uint32_t sample_index);

#ifdef __cplusplus
}
#endif

#endif

/*********************************End of File**********************************/