/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __MODBUS_RTD_LOG_H
#define __MODBUS_RTD_LOG_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lh32m0xx_lhl.h"

/**
 * @brief UART0 调试日志模块接口。
 *
 * 负责初始化示例中的日志串口，并提供基于标准库 printf 的统一输出入口，
 * 供主循环、端口层和应用层输出运行状态与调试信息。
 */

/* Public define -------------------------------------------------------------*/
/* 日志串口固定使用 115200-8N1，便于与调试工具和脚本保持一致。 */
#define LOG_UART_BAUD_RATE 115200U
/* 单条 UART0 格式化日志缓冲。启动诊断行较长，需要保留完整换行。 */
#define LOG_PRINTF_BUFFER_SIZE 256U

/**
 * @brief 初始化日志输出所依赖的 UART0 和 GPIO 资源。
 */
void Log_Init(void);

/**
 * @brief 输出一条格式化日志。
 *
 * @param format printf 风格格式字符串。
 * @param ... 与格式字符串匹配的可变参数。
 * @return 标准库 vprintf 返回的字符数，失败时返回负值。
 */
int Log_Printf(const char *format, ...);

#ifdef __cplusplus
}
#endif

#endif

/*********************************End of File**********************************/
