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
    LPTIM_InitTypeDef LPTIM_InitStructure;

    /* 软延时防止休眠误操作导致无法连接 */
    LHL_Delay_uS(1000000);
    
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();    
    /* 复位所有GPIO默认状态 */
    LHL_GPIO_DeInit();    
    /* 默认时钟树 */
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x Deepsleep with LPTIM Demonstration *****\n\n");
    
     /* 1.1 配置外部按键KEY1/EXTI3中断作为唤醒源，LED作为输出 */    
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
    
    /* 1.2 配置按键KEY1唤醒中断 */     
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;          
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  
    EXTI_InitStructure.LineCmd = ENABLE;                                        // 使能EXTI3
    LHL_EXTI_Init(&EXTI_InitStructure);                 
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                                               // 开启NVIC中断
    NVIC_SetPriority(EXTI2_3_IRQn, 0);                  
    
    /* 3.1. 初始化LPTimer Base */      
    LPTIM_InitStructure.Mode = LPTIM_MODE_TIMER_COUNTER;                        // 定时器模式
    LPTIM_InitStructure.Clock = LPTIM_CLOCKSOURCE_LSI;                          // LPTIM0时钟源LSI
    LPTIM_InitStructure.Prescaler = LPTIM_PRESCALER_DIV32;                      // 时钟源32分频 = 1KHz
    LPTIM_InitStructure.FreeRunning = DISABLE;                     
    LHL_LPTIM_Init(pLPTIM1, &LPTIM_InitStructure);
    
    /* 3.2. 开启LPTimer中断 */
    LHL_LPTIM_ITConfig(pLPTIM1, ENABLE);    
    NVIC_EnableIRQ(LPTIM1_IRQn);
    
    /* 3.3 将LPTimer设为唤醒源 */
    EXTI_InitStructure.Line = EXTI_LINE_10;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;              
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_RISING;           
    EXTI_InitStructure.LineCmd = ENABLE;                                        // 使能EXTI10
    LHL_EXTI_Init(&EXTI_InitStructure); 
        
    /* 3.4 启动LPTimer1 */
    LHL_LPTIM_Start(pLPTIM1, (1000*10-1));                                       // LPTIMER0 = (Period+1)/Clock = 10000/1000 = 10S
       
    /* 4. 进入低功耗休眠之前，选择合适的休眠模式 */
    LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2);
    
    while(1)
    {
        LHL_Delay_uS(1000000);
        
        printf("Going into sleep now...\n");
        LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);

        /* 5. 执行休眠，等待唤醒：
        * 5.1 等待LPTIM1定时唤醒，定时周期约10S，程序继续在主循环内运行
        * 5.2 或者KEY1按键中断唤醒，程序继续在主循环内运行 */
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
