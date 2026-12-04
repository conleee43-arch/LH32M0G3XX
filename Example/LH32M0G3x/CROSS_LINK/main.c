/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private Declaration -------------------------------------------------------*/
void SystemClock_Config(void);

/* Private Define ------------------------------------------------------------*/

/* Global Variable -----------------------------------------------------------*/

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;   
    XLINK_InitTypeDef XLINK_InitStructure;    

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    
    /* 1. 配置P0.3(KEY1) 为输入触发源 */ 
    GPIO_InitStructure.Pin = GPIO_PIN_3;                        // P0.3- > KEY1按键输入
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = ENABLE;                  
    GPIO_InitStructure.Alternate = GPIO0_3_AF_XB_IN3;           // AF为Cross Link XB_IN3功能
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure); 
    
    /* 2. 配置P0.4 为输出端口 */
    GPIO_InitStructure.Pin = GPIO_PIN_4;                        // P0.4 -> 输出端口
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIO0_4_AF_XB_OUT0;          // AF为Cross Link XB_OUT0功能
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    /* 3. 配置Cross Link的输入触发源和输出端口 */            
    XLINK_InitStructure.XLink_0_Input = XLINK0_INPUT_XB_IN3;      
    XLINK_InitStructure.XLink_0_Output = XLINK0_OUTPUT_XB_OUT0;
    LHL_XLINK_Init(&XLINK_InitStructure);                       // 设定Cross Link用P0.3去触发P0.4

    while(1)
    {   
        /* 4. 在LH32M0G314开发板上，短接JP1_P3（对应P0.4）和JP2_P1（对应LED_1）,
         * 按下按键KEY_1（对应P0.3），即可看到LED_1亮起；松开按键，LED熄灭。
         * 也可不接LED，直接观察P0.4输出与P0.3输入之间的关联 */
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

/*********************************End of File**********************************/
