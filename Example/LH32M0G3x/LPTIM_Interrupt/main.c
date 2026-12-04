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
    /* 配置P0.0和P0.4引脚 */ 
    GPIO_Config();  
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();   
    printf("\n\n***** LH32M0G3x LPTIM Interrupt Demonstration *****\n\n");

    /* 1. 初始化LPTimer Base */      
    LPTIM_InitStructure.Mode = LPTIM_MODE_TIMER_COUNTER;        // 定时器模式
    LPTIM_InitStructure.Clock = LPTIM_CLOCKSOURCE_LSI;          // LPTIM0时钟源LSI
    LPTIM_InitStructure.Prescaler = LPTIM_PRESCALER_DIV1;       // 预分频系数2
    LPTIM_InitStructure.FreeRunning = DISABLE;                  // 禁用自由运行模式    
    LHL_LPTIM_Init(pLPTIM1, &LPTIM_InitStructure);
    
    LPTIM_InitStructure.Clock = LPTIM_CLOCKSOURCE_HCLK;         // LPTIM1时钟源HCLK
    LHL_LPTIM_Init(pLPTIM2, &LPTIM_InitStructure);
    
    /* 2. 开启LPTimer中断 */
    LHL_LPTIM_ITConfig(pLPTIM1, ENABLE);    
    NVIC_EnableIRQ(LPTIM1_IRQn);  

    LHL_LPTIM_ITConfig(pLPTIM2, ENABLE);    
    NVIC_EnableIRQ(LPTIM2_IRQn);    
    
    /* 3. 启动LPTimer1和2 */
    LHL_LPTIM_Start(pLPTIM1, 32767);                            // LPTIMER1 = (Period+1)/Clock = 32768/32768 = 1S
    
    LHL_LPTIM_Start(pLPTIM2, 32767);                            // LPTIMER2 = (Period+1)/Clock = 32768/4M ≈ 8mS
    
    while(1)
    {   
        /* 4. 任务在LPTIM中断函数中处理，可见P0.0(LED)和P0.4的翻转频率 */
    }
}

/* 配置时钟树:主频4MHz */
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

/* 配置P0.0和P0.4引脚 */    
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;                    

    GPIO_InitStructure.Pin = GPIO_PIN_0 | GPIO_PIN_4;       // P0.0->LED输出; P0.4->JP1_P3
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;           // AF为普通IO
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);        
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
