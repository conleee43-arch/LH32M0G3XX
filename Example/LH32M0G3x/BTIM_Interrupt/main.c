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
    BTIM_Base_InitTypeDef BTIM_InitStructure;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    /* 配置引脚P0.4和P1.7 */
    GPIO_Config();
   
    /* 1. 初始化BTIM TImer Base */      
    BTIM_InitStructure.MDIS = ENABLE;                       // 启用基础定时器
    BTIM_InitStructure.FreezingMode = DISABLE;              // 停机模式下停止
    BTIM_InitStructure.ChainedMode = DISABLE;               // 禁用链式模式
    
    LHL_BTIM_Base_Init(pBTIM, &BTIM_InitStructure);
    
    /* 2. 分别开启BTIM0/1中断 */
    LHL_BTIM_ITConfig(BTIMER_0, ENABLE);                    // 使能BTIMER0中断
    NVIC_EnableIRQ(TIM5_IRQn);                              // BTIMER0对应TIM5_IRQ    
    
    LHL_BTIM_ITConfig(BTIMER_1, ENABLE);                    // 使能BTIMER1中断
    NVIC_EnableIRQ(TIM6_IRQn);                              // BTIMER1对应TIM6_IRQ
    
    /* 3. 启动TIM0/1 */
    LHL_BTIM_Start(BTIMER_0, 4000, 0);                      // BTIMER0 = Period/HCLK = 4000/4M = 1mS
    LHL_BTIM_Start(BTIMER_1, 0, 40000);                     // BTIMER1 = Period/HCLK = 40000/4M = 10mS
    
    printf("\n\n***** LH32M0G3x BTIM Interrupt Demonstration *****\n\n");
    while(1)
    {   
        /* 4. 任务在BTIM中断（TIM5和TIM6）函数中处理，可见P0.4和P1.7翻转频率 */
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

/* 配置引脚P0.4和P1.7 */    
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;   

    GPIO_InitStructure.Pin = GPIO_PIN_4;                    // P0.4->BTIM0 中断控制
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;           // AF为普通IO
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure); 

    GPIO_InitStructure.Pin = GPIO_PIN_7;                    // P1.7->BTIM1 中断控制
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;           // AF为普通IO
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
