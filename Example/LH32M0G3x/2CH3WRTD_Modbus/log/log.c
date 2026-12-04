/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "log.h"
#include "lh32m0g3x_uart.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

/* Private define ------------------------------------------------------------*/
/* UART0 日志通道的硬件映射集中定义在此，便于后续迁移到其它板级连接。 */
#define MODBUS_RTD_PRINTF_UART_PORT pGPIO0
#define MODBUS_RTD_PRINTF_UART_RX_PIN GPIO_PIN_1
#define MODBUS_RTD_PRINTF_UART_TX_PIN GPIO_PIN_2
#define MODBUS_RTD_PRINTF_UART_RX_AF GPIO0_1_AF_SIN0
#define MODBUS_RTD_PRINTF_UART_TX_AF GPIO0_2_AF_SOUT0
#define MODBUS_RTD_PRINTF_UART_INSTANCE pUART0

/* Private declaration -------------------------------------------------------*/
/* 配置 UART0 所需的 GPIO 复用和串口参数。 */
static void UART0_Config(void);

/* Functions -----------------------------------------------------------------*/
/* 初始化日志串口，为后续 printf 输出建立底层发送通道。 */
void Log_Init(void) { UART0_Config(); }

/* 通过 UART 发送单个字符的底层函数 */
static void UART_PutChar(uint8_t ch) {
    LHL_UART_SendData(MODBUS_RTD_PRINTF_UART_INSTANCE, ch);
}

/* 通过 UART 发送字符串 */
static void UART_PutString(const char *str) {
    while (*str) {
        UART_PutChar((uint8_t)*str);
        str++;
    }
}

/* 复用标准库 vsnprintf，提供统一的日志格式化输出入口。
 * 将格式化后的字符串通过 UART 发送，而非依赖标准库的 vprintf。 */
int Log_Printf(const char *format, ...) {
    char buffer[LOG_PRINTF_BUFFER_SIZE];
    int result;
    va_list args;

    va_start(args, format);
    result = vsnprintf(buffer, sizeof(buffer), format, args);
    va_end(args);

    /* 发送格式化后的字符串到 UART */
    if (result > 0) {
        UART_PutString(buffer);
    }

    return result;
}

/* 按约定的引脚和波特率配置 UART0。 */
static void UART0_Config(void) {
  GPIO_InitTypeDef GPIO_InitStructure;
  UART_InitTypeDef UART_InitStructure;

  GPIO_InitStructure.Pin = MODBUS_RTD_PRINTF_UART_RX_PIN;
  GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
  GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
  GPIO_InitStructure.Pull = GPIO_NOPULL;
  GPIO_InitStructure.SchmittTrigger = ENABLE;
  GPIO_InitStructure.Alternate = MODBUS_RTD_PRINTF_UART_RX_AF;
  LHL_GPIO_Init(MODBUS_RTD_PRINTF_UART_PORT, &GPIO_InitStructure);

  GPIO_InitStructure.Pin = MODBUS_RTD_PRINTF_UART_TX_PIN;
  GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
  GPIO_InitStructure.Pull = GPIO_NOPULL;
  GPIO_InitStructure.SchmittTrigger = DISABLE;
  GPIO_InitStructure.Alternate = MODBUS_RTD_PRINTF_UART_TX_AF;
  LHL_GPIO_Init(MODBUS_RTD_PRINTF_UART_PORT, &GPIO_InitStructure);

  UART_InitStructure.UART_BaudRate = LOG_UART_BAUD_RATE;
  UART_InitStructure.UART_WordLength = UART_WordLength_8b;
  UART_InitStructure.UART_StopBits = UART_StopBits_1;
  UART_InitStructure.UART_Parity = UART_Parity_None;
  if (LHL_UART_Init(MODBUS_RTD_PRINTF_UART_INSTANCE, &UART_InitStructure) !=
      LHL_OK) {
    while (1) {
    }
  }
}

/*********************************End of File**********************************/
