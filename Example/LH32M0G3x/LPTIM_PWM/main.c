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
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    LPTIM_InitTypeDef LPTIM_InitStructure;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();
    printf("\n\n***** LH32M0G3x LPTIM PWM Demonstration *****\n\n");

    /* 1. 配置引脚P1.6为LPTIM1输出 */   
    GPIO_Config();    
   
    /* 2. 初始化LPTimer Base */      
    LPTIM_InitStructure.Mode = LPTIM_MODE_TIMER_COUNTER;        // 定时器模式
    LPTIM_InitStructure.Clock = LPTIM_CLOCKSOURCE_LSI;          // LPTIM0时钟源LSI
    LPTIM_InitStructure.Prescaler = LPTIM_PRESCALER_DIV1;       // 预分频系数2
    LPTIM_InitStructure.FreeRunning = DISABLE;                  // 禁用自由运行模式    
    LHL_LPTIM_Init(pLPTIM1, &LPTIM_InitStructure);
   
    /* 3. 启动LPTIMer1 PWM输出 */
    // 参数2：LPTIMER1周期 = (Period+1)/Clock = 32/32000 = 100mS
    // 参数3：PWM占空比（低电平时间），生成1mS低脉冲
    LHL_LPTIM_PWM_Start(pLPTIM1, 3199, 32);
        
    while(1)
    {   
        /* 3. LPTIM1运行，可见P1.6的PWM输出波形：1mS低电平，100mS周期 */
    }
}

/* 配置时钟树 */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV4;        // PCLK = SYSCLK/4 = 4MHz
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;         // PCLK1 = HCLK
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;         // PCKL2 = HCLK
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1);                                               // Error Handler
    }
}

/* 配置引脚P1.6为LPTIM1输出 */    
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;                    

    GPIO_InitStructure.Pin = GPIO_PIN_6;                    // P1.6->LPTIM0 PWM输出
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;          // 驱动能力4mA（根据负载调整）
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIO1_6_AF_LPTIM_CH1;    // AF为LPTIM输出
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);          
}

/* 配置串口0：位数8/1/0，波特率115200bps */
void UART_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
	UART_InitTypeDef UART_InitStructure;
    
    /* 设置 UART GPIO复用端口 */    
    GPIO_InitStructure.Pin = GPIO_PIN_1;               
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;         // AFIO设置
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);             // P0.1 -> SIN0(UART_RX)
    
    GPIO_InitStructure.Pin = GPIO_PIN_2;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;        // AFIO设置
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);             // P0.2 -> SOUT0(UART_TX)

    /* 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;              // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;// 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;     // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;      // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}

/*********************************End of File**********************************/
