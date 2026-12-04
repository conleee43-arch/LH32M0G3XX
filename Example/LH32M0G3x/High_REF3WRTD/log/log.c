/******************************************************************************
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************/

#include "log.h"

#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>

#define HIGH_REF_RTD_LOG_UART_PORT pGPIO1
#define HIGH_REF_RTD_LOG_UART_RX_PIN GPIO_PIN_0
#define HIGH_REF_RTD_LOG_UART_TX_PIN GPIO_PIN_1
#define HIGH_REF_RTD_LOG_UART_RX_AF GPIO1_0_AF_SIN1
#define HIGH_REF_RTD_LOG_UART_TX_AF GPIO1_1_AF_SOUT1
#define HIGH_REF_RTD_LOG_UART_INSTANCE pUART1

static void UART1_Config(void);
static void UART_PutChar(uint8_t ch);
static void UART_PutString(const char *str);

void Log_Init(void) { UART1_Config(); }

int Log_Printf(const char *format, ...) {
  char buffer[LOG_PRINTF_BUFFER_SIZE];
  int result;
  va_list args;

  va_start(args, format);
  result = vsnprintf(buffer, sizeof(buffer), format, args);
  va_end(args);

  if (result > 0) {
    UART_PutString(buffer);
  }

  return result;
}

static void UART1_Config(void) {
  GPIO_InitTypeDef gpio_init;
  UART_InitTypeDef uart_init;

  gpio_init.Pin = HIGH_REF_RTD_LOG_UART_RX_PIN;
  gpio_init.Mode = GPIO_MODE_INPUT;
  gpio_init.Current = GPIO_CURRENT_4mA;
  gpio_init.Pull = GPIO_NOPULL;
  gpio_init.SchmittTrigger = ENABLE;
  gpio_init.Alternate = HIGH_REF_RTD_LOG_UART_RX_AF;
  LHL_GPIO_Init(HIGH_REF_RTD_LOG_UART_PORT, &gpio_init);

  gpio_init.Pin = HIGH_REF_RTD_LOG_UART_TX_PIN;
  gpio_init.Mode = GPIO_MODE_OUTPUT_PP;
  gpio_init.Current = GPIO_CURRENT_4mA;
  gpio_init.Pull = GPIO_NOPULL;
  gpio_init.SchmittTrigger = DISABLE;
  gpio_init.Alternate = HIGH_REF_RTD_LOG_UART_TX_AF;
  LHL_GPIO_Init(HIGH_REF_RTD_LOG_UART_PORT, &gpio_init);

  uart_init.UART_BaudRate = LOG_UART_BAUD_RATE;
  uart_init.UART_WordLength = UART_WordLength_8b;
  uart_init.UART_StopBits = UART_StopBits_1;
  uart_init.UART_Parity = UART_Parity_None;
  if (LHL_UART_Init(HIGH_REF_RTD_LOG_UART_INSTANCE, &uart_init) != LHL_OK) {
    while (1) {
    }
  }
}

static void UART_PutChar(uint8_t ch) {
  LHL_UART_SendData(HIGH_REF_RTD_LOG_UART_INSTANCE, ch);
}

static void UART_PutString(const char *str) {
  while (*str != '\0') {
    UART_PutChar((uint8_t)*str);
    str++;
  }
}

/*********************************End of File**********************************/
