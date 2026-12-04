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


/* Private define ------------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    TIM_InitTypeDef  TIM_InitStructure;
    TIM_PWMInitTypeDef  TIM_PWMInitStructure;
    uint16_t PrescalerValue, PeriodValue, DutyValue;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置P0.0（LED）引脚和P0.3（KEY）按键功能 */ 
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();    
    printf("\n\n***** LH32M0G3x TIM Output One Pulse Mode Demonstration *****\n\n");
    
    /* Compute the prescaler value */
    PrescalerValue = (uint16_t) (SystemCoreClock / 1000000) - 1;    // TIM预分频时钟1MHz
    PeriodValue = 1000000 / 1000;                                   // TIM PWM周期1KHz
    DutyValue = PeriodValue * 9 / 10;                               // TIM PWM初始占空比90%
  
    /* 1. TIM1 通道1 GPIO复用配置 */
    GPIO_InitStructure.Pin = GPIO_PIN_5;                            // P0.5->TIM1 CHANNEL1
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_16mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = ENABLE;                  
    GPIO_InitStructure.Alternate = GPIO0_5_AF_TIM1_CH1;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    /* 2. TIM1 时基配置 */
    TIM_InitStructure.Prescaler = PrescalerValue;                   // 设置定时器时钟
    TIM_InitStructure.Period = PeriodValue-1;                       // 设置定时器周期
    TIM_InitStructure.ClockDivision = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);
    
    /* 3. TIM1 通道1输出PWM配置 */
    TIM_PWMInitStructure.Pulse = DutyValue;                         // 设置占空比为90%
    TIM_PWMInitStructure.PWMMode = TIM_PWMMODE_PWM1;                // PWM模式1：CNT<CCR输出有效电平，之后翻转
    TIM_PWMInitStructure.PWMPolarity = TIM_PWMPOLARITY_ACTIVE_LOW;  // 有效电平为低
    TIM_PWMInitStructure.PWMPreload = ENABLE;
    TIM_PWMInitStructure.PWMFastMode = DISABLE;
    LHL_TIM_PWM_Init(pTIM1, &TIM_PWMInitStructure, TIM_CHANNEL_1);    
  
    /* 4. 定时器单脉冲模式，UEV事件后自动停止 */
    LHL_TIM_SetOnePulseMode(pTIM1, ENABLE);
    
    /* 5. 使能TIM1 CC1通道1中断 */
    LHL_TIM_ITConfig(pTIM1, TIM_IT_UPDATE, ENABLE);    
    NVIC_EnableIRQ(TIM1_IRQn);
    NVIC_SetPriority(TIM1_IRQn, 0);
    
    while(1)
    {   
        /* 6. 任务在TIM1中断函数中处理，每次按下按键K1，开启定时器，单脉冲输出一次。
         *  脉冲波形：开始低电平900uS，然后高电平脉宽100uS，然后恢复低电平。
         *  输出完毕，触发UEV中断，翻转LED */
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

/* 配置P0.0（LED）引脚和P0.3（KEY）按键功能 */    
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;    

    GPIO_InitStructure.Pin = GPIO_PIN_0;                        // P0.0->LED输出
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;               // AF为普通IO
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);

    GPIO_InitStructure.Pin = GPIO_PIN_3;                        // P0.3->KEY1输入     
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;        
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);                   // 设置 P0.3 为EXTI3

    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;      
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;          // 下降沿触发
	EXTI_InitStructure.LineCmd = ENABLE;                
	LHL_EXTI_Init(&EXTI_InitStructure);                         // 设置EXTI3中断
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                               // 开启NVIC
    NVIC_SetPriority(EXTI2_3_IRQn, 0);                          // EXIT3优先级    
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
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;             // AFIO设置
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 // P0.1 -> SIN0(UART_RX)
        
    GPIO_InitStructure.Pin = GPIO_PIN_2;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;            // AFIO设置
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 // P0.2 -> SOUT0(UART_TX)

    /* 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;                  // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;    // 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;         // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;          // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}

/*********************************End of File**********************************/
