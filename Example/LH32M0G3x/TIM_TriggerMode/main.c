/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Global variable -----------------------------------------------------------*/
__RW uint16_t uICValue;
__RW uint8_t uCaptureIndex;

/* Private define ------------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    TIM_InitTypeDef  TIM_InitStructure;
    TIM_SMInitTypeDef TIM_SMInitStructure;
    TIM_ICInitTypeDef  TIM_ICInitStructure;
    uint32_t uFrequency;
    uint16_t uPrescaler;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置P0.0（LED）引脚和P0.3（KEY）按键功能 */ 
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();     
    printf("\n\n***** LH32M0G3x TIM ETR Trigger Mode Demonstration *****\n\n");

    /* 1. TIM1 通道1 GPIO复用配置 */
    GPIO_InitStructure.Pin = GPIO_PIN_5;                            // P0.5->TIM1 CHANNEL1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;           
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = ENABLE;                  
    GPIO_InitStructure.Alternate = GPIO0_5_AF_TIM1_CH1;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    /* 2. TIM1 时基配置 */
    uFrequency = LHL_RCC_GetPCLK2Freq();                            // TIMER时钟
    uPrescaler =  uFrequency * 10 / 65536;                          // 计算10秒溢出时长
    
    TIM_InitStructure.Period = 0xFFFF;                              // 周期最大值
    TIM_InitStructure.Prescaler = uPrescaler-1;                     // 预分频系数
    TIM_InitStructure.ClockDivision = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);
    
    /* 3. TIM1 从模式配置 */
    TIM_SMInitStructure.SlaveMode = TIM_SLAVEMODE_TRIGGER;
    TIM_SMInitStructure.TriggerSource = TIM_TS_TI1FP1;              // 通道1兼做触发和捕获，极性由ICPolarity设定
    TIM_SMInitStructure.MasterSlaveSync = DISABLE;
    LHL_TIM_SMInit(pTIM1, &TIM_SMInitStructure);
    
    /* 4. TIM1 通道1输入捕获配置 */
    TIM_ICInitStructure.ICPolarity = TIM_ICPOLARITY_FALLING;         // 下降沿
    TIM_ICInitStructure.ICSelection = TIM_ICSELECTION_DIRECTTI;
    TIM_ICInitStructure.ICPrescaler = TIM_ICPSC_DIV1;
    TIM_ICInitStructure.ICFilter = 0x1;
    LHL_TIM_IC_Init(pTIM1, &TIM_ICInitStructure, TIM_CHANNEL_1);
 
    /* 5. 使能TIM1 通道1捕获和更新中断 */
    LHL_TIM_ITConfig(pTIM1, TIM_IT_UPDATE|TIM_IT_CC1, ENABLE);    
    NVIC_EnableIRQ(TIM1_IRQn);
    NVIC_SetPriority(TIM1_IRQn, 0);
    
    /* 6. 设置TIM1 单脉冲模式 */
    LHL_TIM_SetOnePulseMode(pTIM1, ENABLE);
    
    uCaptureIndex = 0;
    while(1)
    {   
        /* 7. 在LH32M0G开发板上连接P0.3（KEY1/JP1_P1）和P0.5（TIM1_CH1/JP13_P3）。
         * 首次按下按键K1，触发定时器启动，亮LED；
         * 再次按键，捕获当前计数值并打印；
         * 共计10秒后停止整个计数周期，关LED。 */         
        if (uCaptureIndex == 0x01)
        {
            printf("Start timing...%d\n\n", uICValue);
            uCaptureIndex = 0;
        }
        else if (uCaptureIndex == 0x02)
        {
            printf("Capture:0x%x\t%.3fS\n", uICValue, (double)uICValue*(uPrescaler+1)/uFrequency);            
            uCaptureIndex = 0;            
         }
        else if (uCaptureIndex == 0xFF)
        {
            printf("Stop timing!\n\n");
            uCaptureIndex = 0;
        }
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
