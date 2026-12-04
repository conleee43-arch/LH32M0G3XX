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

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;                // GPIO配置结构体
    EXTI_InitTypeDef EXTI_InitStructure;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();

    /* 0. 复位所有GPIO引脚 */      
    LHL_GPIO_DeInit();
    
    /* 1. 配置引脚参数 */
    GPIO_InitStructure.Pin = GPIO_PIN_0;                // Pin0
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;      // 输出模式
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;      // 驱动能力4mA（根据负载调整）
    GPIO_InitStructure.Pull = GPIO_NOPULL;              // 无上拉/下拉电阻
    GPIO_InitStructure.SchmittTrigger = DISABLE;        // 禁用施密特触发器输入
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       // AF为普通IO功能
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);         // 初始化P0.0为LED输出
 
    GPIO_InitStructure.Pin = GPIO_PIN_3;                // Pin3
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          // 输入模式
    GPIO_InitStructure.Pull = GPIO_NOPULL;              // 无上拉/下拉电阻
    GPIO_InitStructure.SchmittTrigger = ENABLE;         // 开启施密特触发器输入
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);         // 初始化P0.3为KEY输入
    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);           // 设置P0.3为EXTI0
    
    /* 2. 配置EXTI参数 */     
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;      // EXTI中断模式
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  // 下降沿触发
	EXTI_InitStructure.LineCmd = ENABLE;                // 使能EXTI3
	LHL_EXTI_Init(&EXTI_InitStructure);                 // 设置EXTI3
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                       // 开启NVIC中断
    NVIC_SetPriority(EXTI2_3_IRQn, 2);                  // 设置EXIT3优先级为2

    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);             // LED闪烁1次 
    LHL_Delay_uS(100000);
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);
    while(1)
    {
        /* 3. 功能演示，等待P0.3(KEY2)按键中断处理 */
    }
}

/*********************************End of File**********************************/
