/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************
 * G314_HART_RX 第 1 步：ADC0 采集 AIN8 单端对地，50SPS 连续转换 + 轮询读取
 *   - 本步只做 ADC：不初始化 UART0 / DAC / HART modem，不使能 IEXC / VBIAS
 *   - 打印口：UART1 (P1.0=SIN1, P1.1=SOUT1, AF5)，38400 8N1，经 JP1 接 USB-TTL
 *   - 每行输出：RAW 0xXXXXXX, xxxx.xxmV
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private define ------------------------------------------------------------*/
/* 2MHz 下 38400bps：divider = 3、DLF = 4，实际 125000/(3+4/16) = 38461.5bps，误差 +0.16% */
#define DEBUG_UART_BAUDRATE         (38400U)

/* 基准按 mV 口径：LHL_ADC_GetVoltage() 的返回单位与 Reference 同单位 */
#define ADC_REFERENCE_MV            (2048.0f)

/* Private declaration -------------------------------------------------------*/
void SystemClock_Config(void);
void UART1_Print_Config(void);
void ADC0_AIN8_Config(ADC_InitTypeDef *adc_init);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    ADC_InitTypeDef adc_init = {0};
    uint32_t raw;
    uint32_t centi_mv;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();

    /* 1. 时钟沿用 G314_HART-TX：HSI/2 / 8 = 2MHz */
    SystemClock_Config();

    /* 1.5 SysTick 1ms 时基：LHL_ADC_PollForConversion 超时判断依赖 LHL_GetTick() */
    if (LHL_SysTick_Init(LHL_TICK_PRIO_HIGH) != LHL_OK)
    {
        while (1)
        {
        }
    }

    /* 2. UART1 打印口 (UART0 接 HART modem，严禁用于打印) */
    UART1_Print_Config();
    printf("\nG314_HART_RX step1: ADC0 AIN8 single-ended, 50SPS\n");

    /* 3. ADC0 配置：先 REF 后 ADC，然后启动连续转换 */
    ADC0_AIN8_Config(&adc_init);
    LHL_ADC_Start(ADC_0);

    while (1)
    {
        if (LHL_ADC_PollForConversion(ADC_0, LHL_MAX_TIMEOUT) != LHL_OK)
        {
            printf("ADC TIMEOUT\n");
            continue;
        }

        raw = LHL_ADC_GetData(ADC_0) & 0xFFFFFFUL;

        /* 单位 mV，按整数 0.01mV 打印，避免 printf 浮点依赖 */
        centi_mv = (uint32_t)(LHL_ADC_GetVoltage(raw, &adc_init) * 100.0f + 0.5f);

        printf("RAW 0x%06lX, %4lu.%02lumV\n",
               (unsigned long)raw,
               (unsigned long)(centi_mv / 100UL),
               (unsigned long)(centi_mv % 100UL));
    }
}

/* 使用内部 HSI 时钟，将 HCLK/APB 时钟统一配置到 2MHz (与 G314_HART-TX 一致) */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;

    Clock_InitStructure.SYSCLKSource   = RCC_SYSCLK_SRC_HSI_DIV2; /* 32MHz HSI / 2 = 16MHz */
    Clock_InitStructure.AHBCLKDivider  = RCC_SYSCLK_DIV8;         /* HCLK = 16MHz / 8 = 2MHz */
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;           /* PCLK1 = HCLK = 2MHz */
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;           /* PCLK2 = HCLK = 2MHz */

    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while (1)
        {
        }
    }
}

/* UART1 作为 printf 口：P1.0=SIN1(AF5)、P1.1=SOUT1(AF5)，38400 8N1 */
void UART1_Print_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure = {0};
    UART_InitTypeDef UART_InitStructure = {0};

    /* P1.0 -> SIN1 (UART1_RX) */
    GPIO_InitStructure.Pin            = GPIO_PIN_0;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate      = GPIO1_0_AF_SIN1;
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);

    /* P1.1 -> SOUT1 (UART1_TX) */
    GPIO_InitStructure.Pin            = GPIO_PIN_1;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIO1_1_AF_SOUT1;
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);

    UART_InitStructure.UART_BaudRate   = DEBUG_UART_BAUDRATE;
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;
    UART_InitStructure.UART_StopBits   = UART_StopBits_1;
    UART_InitStructure.UART_Parity     = UART_Parity_None;
    LHL_UART_Init(pUART1, &UART_InitStructure);
}

/* ADC0：AIN8 对 AVSS 单端，50SPS，PGA=1，单极性，连续转换，软件触发，内部 2.048V 基准 */
void ADC0_AIN8_Config(ADC_InitTypeDef *adc_init)
{
    REF_InitTypeDef REF_InitStructure = {0};

    /* 1. 内部基准 2.048V (不输出 VDRIVE) */
    REF_InitStructure.VREF         = REF_INTERNAL_2P048V;
    REF_InitStructure.VREF_Boost   = DISABLE;
    REF_InitStructure.VDRIVE       = REF_INTERNAL_OFF;
    REF_InitStructure.VDRIVE_Boost = DISABLE;
    LHL_REF_Init(&REF_InitStructure);

    /* 2. ADC0 (显式填满字段；不使能 IEXC / VBIAS，避免破坏 AIN8 脚上的测试电压) */
    adc_init->AINP            = ADC0_AINP_AIN8;                 /* AIN8 (引脚/接线以原理图为准) */
    adc_init->AINM            = ADC0_AINM_AVSS;                 /* 单端对地 (非差分) */
    adc_init->FS              = ADC_SPS_50;                     /* FS=16 -> 50SPS */
    adc_init->PGA             = ADC_PGA_GAIN_1;
    adc_init->Code            = ADC_CODE_UNIPOLAR;
    adc_init->Mode            = ADC_MODE_CONTINUOUS_CONVERSION;
    adc_init->Trigger         = ADC_TRIGGER_SOFTWARE;
    adc_init->ReferenceSelect = ADC_REF_REFP_to_AVSS;
    adc_init->REF_BUFP        = ENABLE;
    adc_init->REF_BUFM        = ENABLE;
    adc_init->REF_Precharge   = ENABLE;
    adc_init->Reference       = ADC_REFERENCE_MV;               /* 2048.0f (mV) */
    LHL_ADC_Init(ADC_0, adc_init);
}

/*********************************End of File**********************************/
