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
void GPIO_Config(void);

/* Public Varibles -----------------------------------------------------------*/

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    /* 配置K1 按键引脚 */
    GPIO_Config();
    
    /* 1. 配置时钟树 */
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; // SYS=32M/2=16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV4;        // PCLK = SYSCLK/4 = 4MHz
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV4;         // PCLK1 = HCLK/4 = 1MHz
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV2;         // PCKL2 = HCLK/2 = 2MHz
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1);                                               // Error Handler
    }
    
    /* 2. 开启LSE */
    if (LHL_RCC_LSEConfig(ENABLE) != LHL_OK)
    {
        while(1);                                               // Error Handler
    }
    
    /* 3. 配置MCO时钟引脚输出功能 */
    GPIO_InitStructure.Pin = GPIO_PIN_4;                        // P0.4
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;              // 输出
    GPIO_InitStructure.Current = GPIO_CURRENT_16mA;             // 驱动能力16mA
    GPIO_InitStructure.Pull = GPIO_NOPULL;                      // 无上拉/下拉
    GPIO_InitStructure.SchmittTrigger = DISABLE;                // 禁用施密特触发器输入
    GPIO_InitStructure.Alternate = GPIO0_4_AF_ECLKOUT;          // AF为MCO时钟输出功能
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);             
    
    /* 4. 启动MCO输出LSE */
    LHL_RCC_MCOConfig(RCC_MCOSOURCE_LSE);

    while(1)
    {
        /* 5. 检查P0.4上的MCO输出波形频率，应当是LSE 32768Hz
         * 按K1开启或关闭LSE，MCO输出波形应随之显现或关闭
         */
    }
}

/* 配置按键K1引脚 */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;    

    /* 使能按键K1的外部中断功能 */     
    GPIO_InitStructure.Pin = GPIO_PIN_3;                
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;        
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);         // 设置 P0.3 为KEY1输入    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);           // 设置 P0.3 为EXTI3

    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;      
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  // 下降沿触发
	EXTI_InitStructure.LineCmd = ENABLE;                
	LHL_EXTI_Init(&EXTI_InitStructure);                 // 设置EXTI3中断    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                       // 开启NVIC
    NVIC_SetPriority(EXTI2_3_IRQn, 1);                  // EXIT3优先级为1
}

/*********************************End of File**********************************/
