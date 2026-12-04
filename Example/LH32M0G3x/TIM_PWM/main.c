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
uint16_t DutyValue;

/* Private define ------------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);
void MCO_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    TIM_InitTypeDef  TIM_InitStructure;
    TIM_PWMInitTypeDef  TIM_PWMInitStructure;
    uint16_t PrescalerValue, PeriodValue;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    /* 配置P0.0（LED）引脚和P0.3（KEY）按键功能 */ 
    GPIO_Config();
    
    printf("\n\n***** LH32M0G3x TIM Output PWM Demonstration *****\n\n");
    
    /* Compute the prescaler value */
    PrescalerValue = (uint16_t) (SystemCoreClock / 1000000) - 1;// TIM预分频时钟1MHz
    PeriodValue = 1000000 / 10000;                              // TIM PWM周期10KHz
    DutyValue = PeriodValue / 10;                               // TIM PWM初始占空比10%
  
    /* 1. TIM1 通道1 GPIO复用配置 */
    GPIO_InitStructure.Pin = GPIO_PIN_5;                        // P0.5->TIM1 CHANNEL1
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_16mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = ENABLE;                  
    GPIO_InitStructure.Alternate = GPIO0_5_AF_TIM1_CH1;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
#ifdef QFN48_PKG
    GPIO_InitStructure.Pin = GPIO_PIN_3;                        // P1.3->TIM1 CHANNEL2 
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_16mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = ENABLE;                  
    GPIO_InitStructure.Alternate = GPIO1_3_AF_TIM1_CH2;
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);
#endif

    /* 2. TIM1 时基配置 */
    TIM_InitStructure.Prescaler = PrescalerValue;               // 设置定时器时钟1MHz
    TIM_InitStructure.Period = PeriodValue-1;                   // 设置定时器周期10KHz
    TIM_InitStructure.ClockDivision = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;               // 开启ARR预加载

    LHL_TIM_Init(pTIM1, &TIM_InitStructure);
    
    /* 3. TIM1 通道1输出PWM配置 */
    TIM_PWMInitStructure.Pulse = DutyValue;                     // 设置占空比为10%
    TIM_PWMInitStructure.PWMMode = TIM_PWMMODE_PWM1;            // PWM模式1
    TIM_PWMInitStructure.PWMPolarity = TIM_PWMPOLARITY_ACTIVE_HIGH; // PULSE期间输出有效电平
    TIM_PWMInitStructure.PWMPreload = ENABLE;                   // 开启CCR预加载  
    TIM_PWMInitStructure.PWMFastMode = DISABLE;
    LHL_TIM_PWM_Init(pTIM1, &TIM_PWMInitStructure, TIM_CHANNEL_1);
    
#ifdef QFN48_PKG
    TIM_PWMInitStructure.PWMMode = TIM_PWMMODE_PWM2; 
    LHL_TIM_PWM_Init(pTIM1, &TIM_PWMInitStructure, TIM_CHANNEL_2);
#endif

    /* 4. 开启TIM1 的PWM输出 */
    LHL_TIM_Start(pTIM1);

    while(1)
    {   
        /* 5. 在LH32M0G开发板上监测P0.5（TIM1_CH1）和P1.3（TIM1_CH2，仅在QFN48封装上）。
         * 可见占空比10%的10KHz方波。
         * 任务在TIM1中断函数中处理，每次按下按键，PWM占空比增加10%。
         * 另外可见LED闪烁频率与占空比成正比。 */
        LHL_Delay_uS(5000000/DutyValue);
        LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_0);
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
    NVIC_SetPriority(EXTI2_3_IRQn, 1);                          // EXIT3优先级为1    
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
    UART_InitStructure.UART_BaudRate = 9600;              // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;// 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;     // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;      // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}
/*********************************End of File**********************************/
