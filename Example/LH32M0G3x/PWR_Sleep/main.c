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
    GPIO_InitTypeDef GPIO_InitStructure;  
    EXTI_InitTypeDef EXTI_InitStructure;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    
    /* 复位所有GPIO默认状态 */
    LHL_GPIO_DeInit();
    
    /* 默认时钟树 */

    /* 软延时防止无法连接 */
    LHL_Delay_uS(1000000);
    
     /* 1. 配置外部按键KEY1/EXTI3中断作为唤醒源，LED作为输出 */    
    GPIO_InitStructure.Pin = GPIO_PIN_3;                // P0.3 -> K1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          // 输入模式
    GPIO_InitStructure.Pull = GPIO_NOPULL;              // 无上拉/下拉电阻
    GPIO_InitStructure.SchmittTrigger = ENABLE;         // 开启施密特触发器输入
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);           // 设置P0.3为EXTI3
    
    GPIO_InitStructure.Pin = GPIO_PIN_0;                // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;      // 驱动能力4mA（根据负载调整）
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO; 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);             // 亮灯
    
    /* 2. 配置EXTI参数 */     
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;      // 中断模式
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  // 下降沿触发
	EXTI_InitStructure.LineCmd = ENABLE;                // 使能EXTI3
	LHL_EXTI_Init(&EXTI_InitStructure);                 
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                       // 开启NVIC中断
    NVIC_SetPriority(EXTI2_3_IRQn, 0);                  // 设置EXIT3优先级为0

    /* 3. 进入低功耗休眠之前，选择合适的休眠模式 */
    LHL_PWR_SetPowerMode(PWR_MODE_SLEEP);
    
    while(1)
    {
        LHL_Delay_uS(5000000);
        
        /* 4. 执行休眠，等待中断唤醒 */
        LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);
        LHL_PWR_EnterSleep();
        LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);
    }
}
/*********************************End of File**********************************/
