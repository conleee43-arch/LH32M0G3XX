/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private define ------------------------------------------------------------*/
#define GPIO_TEST_TOGGLE_PERIOD_MS    2000UL

/* 待测试引脚：P0.0~P0.5 */
#define GPIO_TEST_P0_PINS             (GPIO_PIN_0 | GPIO_PIN_1 | GPIO_PIN_2 | \
                                       GPIO_PIN_3 | GPIO_PIN_4 | GPIO_PIN_5)
/* 待测试引脚：P1.0、P1.1、P1.4~P1.7 */
#define GPIO_TEST_P1_PINS             (GPIO_PIN_0 | GPIO_PIN_1 | \
                                       GPIO_PIN_4 | GPIO_PIN_5 | GPIO_PIN_6 | GPIO_PIN_7)
/* 待测试引脚：P2.0、P2.1（保留P2.3 SWCLK、P2.4 SWDIO） */
#define GPIO_TEST_P2_PINS             (GPIO_PIN_0 | GPIO_PIN_1)

/* Private declaration -------------------------------------------------------*/
void SystemClock_Config(void);
void REF_Config(void);
void GPIO_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();

    /* 1. 配置系统时钟到4MHz，给GPIO提供稳定时钟 */
    SystemClock_Config();

    /* 2. 初始化Systick，为LHL_Delay提供1mS时基 */
    LHL_SysTick_Init(LHL_TICK_PRIO_LOWEST);

    /* 3. 配置片内两个独立参考源，分别输出2.5V */
    REF_Config();

    /* 4. 配置所有待测引脚为推挽输出 */
    GPIO_Config();

    while(1)
    {
        /* 每2秒翻转一次所有待测引脚输出电平 */
        LHL_GPIO_TogglePin(pGPIO0, GPIO_TEST_P0_PINS);
        LHL_GPIO_TogglePin(pGPIO1, GPIO_TEST_P1_PINS);
        LHL_GPIO_TogglePin(pGPIO2, GPIO_TEST_P2_PINS);

        LHL_Delay(GPIO_TEST_TOGGLE_PERIOD_MS);
    }
}


/* 使用内部HSI时钟，将HCLK/APB时钟统一配置到4MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;

    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; /* 32MHz HSI / 2 = 16MHz */
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV4;        /* HCLK = 16MHz / 4 = 4MHz */
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;         /* PCLK1 = HCLK = 4MHz */
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;         /* PCLK2 = HCLK = 4MHz */

    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1)
        {
        }
    }
}

/* 配置片内两个独立参考源：REF0(VREF)与REF1(VDRIVE)均输出2.5V */
void REF_Config(void)
{
    REF_InitTypeDef REF_InitStructure;

    REF_InitStructure.VREF         = REF_INTERNAL_2P5V;  /* REF0基准输出2.5V */
    REF_InitStructure.VREF_Boost   = DISABLE;            /* 常规驱动能力 */
    REF_InitStructure.VDRIVE       = REF_INTERNAL_2P5V;  /* REF1基准输出2.5V，驱动VDRIVE引脚 */
    REF_InitStructure.VDRIVE_Boost = DISABLE;            /* 常规驱动能力 */

    if (LHL_REF_Init(&REF_InitStructure) != LHL_OK)
    {
        while(1)
        {
        }
    }
}

/* 配置待测引脚为推挽输出：P0.0~P0.5、P1.0/P1.1/P1.4~P1.7、P2.0/P2.1 */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.Pin = GPIO_TEST_P0_PINS;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    GPIO_InitStructure.Pin = GPIO_TEST_P1_PINS;
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);

    GPIO_InitStructure.Pin = GPIO_TEST_P2_PINS;
    LHL_GPIO_Init(pGPIO2, &GPIO_InitStructure);
}

/*********************************End of File**********************************/
