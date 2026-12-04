/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Public define -------------------------------------------------------------*/
__RW bool pvd_flag = false;

/* Private define ------------------------------------------------------------*/
void GPIO_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    PVD_InitTypeDef PVD_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();  
    /* 默认时钟树，初始化LED引脚 */
    GPIO_Config();
    
    /* 1. 配置PVD监控IOVDD */       
    PVD_InitStructure.DetectionSignal = PVD_MODE_IOVDD;         // 监测IOVDD
    PVD_InitStructure.ThresholdVoltage = PVD_TH_4_5V;           // 阈值电压4.5V
    PVD_InitStructure.State = ENABLE;                           // 使能PVD
    LHL_PVD_Init(&PVD_InitStructure);                   
    
    /* 2. 配置EXTI参数 */     
    EXTI_InitStructure.Line = EXTI_LINE_8;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;              // 中断模式
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_RISING_FALLING;   // 上升沿及下降沿同时触发
	EXTI_InitStructure.LineCmd = ENABLE;                        // 使能EXTI8
	LHL_EXTI_Init(&EXTI_InitStructure);                 
    
    /* 3. 开启NVIC PVD中断 */  
    NVIC_EnableIRQ(PVD_IRQn);                                   // 开启NVIC中断
    NVIC_SetPriority(PVD_IRQn, 0);                              // 设置PVD优先级为0

    pvd_flag = false;
    while(1)
    {
        if (pvd_flag)
        {
            /* 4.1 如果IOVDD电压低于PVD阈值（<4.5V），则快速闪烁 */
            LHL_Delay_uS(100000);
        }
        else
        {
            /* 4.2 如果IOVDD恢复到高于PVD阈值（>4.5V），则缓慢闪烁
             * @note 暂时无法实现恢复检测 */
            LHL_Delay_uS(2000000);
        }
        LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_0);        
    }
}

/* 配置LED作为输出 */ 
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;  

    LHL_GPIO_DeInit();                                  // 复位所有GPIO默认状态
    
    GPIO_InitStructure.Pin = GPIO_PIN_0;                // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;      // 驱动能力4mA（根据负载调整）
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO; 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);             // 亮灯
}

/*********************************End of File**********************************/
