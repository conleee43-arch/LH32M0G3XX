/******************************************************************************
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************/

#ifndef __HIGH_REF_RTD_LOG_H
#define __HIGH_REF_RTD_LOG_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lh32m0xx_lhl.h"

#define LOG_UART_BAUD_RATE 115200U
#define LOG_PRINTF_BUFFER_SIZE 256U

void Log_Init(void);
int Log_Printf(const char* format, ...);

#ifdef __cplusplus
}
#endif

#endif
