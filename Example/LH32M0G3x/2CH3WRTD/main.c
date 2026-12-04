/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "adc_chopper_measure.h"
#include "lh32m0xx_lhl.h"
#include "log/log.h"

/* Private define ------------------------------------------------------------*/
#define APP_LED_PORT                 pGPIO0
#define APP_LED_PIN                  GPIO_PIN_0

/* Private declaration -------------------------------------------------------*/
static void SystemClock_Config(void);
static void GPIO_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint32_t sample_index = 0U;

    /* 上电后 IWDG 默认开启，先停掉，避免验证阶段被意外复位。 */
    LHL_IWDG_Stop();

    /* 使用 HSI 分频后的 8MHz HCLK，给 GPIO / UART / ADC 提供稳定时钟。 */
    SystemClock_Config();
    GPIO_Config();
    Log_Init();

    if (ADC_ChopperMeasure_Init() == 0U)
    {
        while (1)
        {
        }
    }

    while (1)
    {
        ADC_ChopperMeasure_PollAllCalibrated(sample_index);
        ++sample_index;
        LHL_GPIO_TogglePin(APP_LED_PORT, APP_LED_PIN);
    }
}


/* 使用内部 HSI 时钟，将 HCLK / APB 时钟统一配置到 8MHz。 */
static void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;

    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; /* 32MHz HSI / 2 = 16MHz */
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV2;        /* HCLK = 16MHz / 2 = 8MHz */
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;         /* PCLK1 = HCLK = 8MHz */
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;         /* PCLK2 = HCLK = 8MHz */

    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while (1)
        {
        }
    }
}

/* 仅保留示波和联调用的 LED。ADC/IEXC 使用的模拟引脚不做 GPIO 数字配置。 */
static void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.Pin = APP_LED_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;

    LHL_GPIO_Init(APP_LED_PORT, &GPIO_InitStructure);
    LHL_GPIO_SetPins(APP_LED_PORT, APP_LED_PIN);
}

/*********************************End of File**********************************/
