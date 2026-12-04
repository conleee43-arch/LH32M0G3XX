/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private -------------------------------------------------------------------*/
void UART_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;  
    EXTI_InitTypeDef EXTI_InitStructure;
    RTC_InitTypeDef RTC_InitStructure;

    /* 软延时防止休眠误操作导致无法连接 */
    LHL_Delay_uS(1000000);
    
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();    
    /* 复位所有GPIO默认状态 */
    LHL_GPIO_DeInit();    
    /* 默认时钟树 */
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();
    printf("\n\n***** LH32M0G3x Power Mode with RTC Demonstration *****\n\n");
    
     /* 1. 配置外部按键KEY1/EXTI3中断作为唤醒源，LED作为输出 */    
    GPIO_InitStructure.Pin = GPIO_PIN_3;                                        // P0.3 -> K1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;         
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);                                   // 设置P0.3为EXTI3
    
    GPIO_InitStructure.Pin = GPIO_PIN_0;                                        // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;                              // 驱动能力4mA
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO; 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);                                     // 亮灯
    
    /* 2. 配置EXTI参数 */     
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;                              // 中断模式
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  
	EXTI_InitStructure.LineCmd = ENABLE;                                        // 使能EXTI3
	LHL_EXTI_Init(&EXTI_InitStructure);                 
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                                               // 开启NVIC中断
    NVIC_SetPriority(EXTI2_3_IRQn, 0);                                          // 设置EXIT3优先级为0
    
    /* 3. 初始化RTC参数 */      
    RTC_InitStructure.ClockSource = RCC_RTCCLKSource_LSI;                       // RTC时钟源LSI
    RTC_InitStructure.Prescaler = 32000-1;                                      // RTC period = RTCCLK/(RTC_PR+1) = (32MHz)/(31999+1) = 1S
    RTC_InitStructure.Counter = 0;                                              // 从0开始计数
    RTC_InitStructure.Alarm = 5-1;                                              // 闹钟时间5S
    
    LHL_RTC_Init(&RTC_InitStructure);
    
    /* 4. 开启RTC闹钟 */ 
    LHL_RTC_ITConfig(RTC_IT_ALRIE, ENABLE);
    NVIC_EnableIRQ(RTCAlarm_IRQn);                                              // RTC Alarm中断在RTCAlarm_IRQn处理
       
    /* 5. 进入低功耗休眠之前，选择合适的休眠模式 */
    LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2);
        
    while(1)
    {
        LHL_Delay_uS(1000000);
        
        printf("Going into sleep now...\n");
        LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);
        
        /* 6. 执行休眠，等待唤醒：
        * 6.1 RTC定时唤醒，定时周期约5S，程序继续在主循环中运行；
        * 6.2 或者KEY1按键中断随时唤醒 */
        LHL_PWR_EnterSleep();
        
        LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);
    }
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
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;                             // AFIO设置
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                                 // P0.1 -> SIN0(UART_RX)
    
    GPIO_InitStructure.Pin = GPIO_PIN_2;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;                            // AFIO设置
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                                 // P0.2 -> SOUT0(UART_TX)

    /* 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;                                  // 最高波特率需小于时钟频率/16
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;                    // 数字位数：8
    UART_InitStructure.UART_StopBits = UART_StopBits_1;                         // 停止位数：1
    UART_InitStructure.UART_Parity = UART_Parity_None;                          // 校验位：无
    LHL_UART_Init(pUART0, &UART_InitStructure);
}

/*********************************End of File**********************************/
