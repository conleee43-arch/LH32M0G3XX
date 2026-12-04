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

/* Private declaration -------------------------------------------------------*/
void GPIO_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    /* 配置引脚P0.0（LED）*/
    GPIO_Config();

    /* 1. 初始化Systick */
    LHL_SysTick_Init(LHL_TICK_PRIO_LOWEST);                 // 设置Systick优先级最低

    while(1)
    {
        /* 2. 使用LHL库函数延时1秒
         * 注意LHL_Delay与LHL_Delay_uS不同，使用Systick硬延时，不可在中断内使用
         * 如果要在中断内使用，初始化Systick时优先级必须设为最高，其他中断优先级-1 */
        LHL_Delay(1000);        

        LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_0);             // P0.0 LED翻转
    }
}

/* 配置引脚P0.0（LED） */    
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;                    // 配置LED引脚参数
    
    GPIO_InitStructure.Pin = GPIO_PIN_0;       
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;          
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA; 
    GPIO_InitStructure.Pull = GPIO_NOPULL; 
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;           // AF为普通IO功能
    
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);             // 初始化P0.0为LED推挽输出       
}
/*********************************End of File**********************************/
