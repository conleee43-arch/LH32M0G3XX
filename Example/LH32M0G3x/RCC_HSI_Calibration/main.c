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
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);

/* Public Varibles -----------------------------------------------------------*/
__RW uint16_t  uICValue;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    LPTIM_InitTypeDef LPTIM_InitStructure;
    XLINK_InitTypeDef XLINK_InitStructure;    
    TIM_InitTypeDef  TIM_InitStructure;
    TIM_SMInitTypeDef TIM_SMInitStructure;
    TIM_ICInitTypeDef  TIM_ICInitStructure;
    uint32_t uFrequency;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
   
    /* 配置K1按键引脚 */
    GPIO_Config();

    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();     
    printf("\n\n***** LH32M0G3x HSI Calibration Demonstration *****\n\n");
    
    /* 1.1 开启LSE */
    if (LHL_RCC_LSEConfig(ENABLE) != LHL_OK)
    {
        while(1);                                                   // LSE Error Handler
    }
    
     /* 1.2 初始化LPTimer，使用LSE为时钟源 */  
    LHL_LPTIM_DeInit(pLPTIM2);     
    LPTIM_InitStructure.Mode = LPTIM_MODE_TIMER_COUNTER;            // 定时器模式
    LPTIM_InitStructure.Clock = LPTIM_CLOCKSOURCE_LSE;              // LPTIM0时钟源LSE
    LPTIM_InitStructure.Prescaler = LPTIM_PRESCALER_DIV1;           // 预分频系数1
    LPTIM_InitStructure.FreeRunning = DISABLE;
    LHL_LPTIM_Init(pLPTIM2, &LPTIM_InitStructure);
    
    /* 2. 配置Cross Link：输入触发源来自LPTIM2，输出端口是TIM1 ITR0 */            
    XLINK_InitStructure.XLink_0_Input = XLINK0_INPUT_LPTIM2_INT;  
    XLINK_InitStructure.XLink_0_Output = XLINK0_OUTPUT_TIM1_ITR0;
    LHL_XLINK_Init(&XLINK_InitStructure);
    
    /* 3.1 TIM1 时基配置 */    
    TIM_InitStructure.Period = 0xFFFF;                              // 周期最大值
    TIM_InitStructure.Prescaler = 0;                                // 不分频，时钟4MHz
    TIM_InitStructure.ClockDivision = TIM_CKD_DIV1;
    TIM_InitStructure.CounterMode = TIM_COUNTERMODE_UP;
    TIM_InitStructure.AutoReloadPreload = ENABLE;
    LHL_TIM_Init(pTIM1, &TIM_InitStructure);
    
    /* 3.2 TIM1 从模式配置 */
    TIM_SMInitStructure.SlaveMode = TIM_SLAVEMODE_TRIGGER;          // 触发模式
    TIM_SMInitStructure.TriggerSource = TIM_TS_ITR0;                // 触发源ITR0，来自LPTIM2
    TIM_SMInitStructure.MasterSlaveSync = DISABLE;
    LHL_TIM_SMInit(pTIM1, &TIM_SMInitStructure);
    
    /* 3.3 TIM1 通道1输入捕获配置 */
    TIM_ICInitStructure.ICPolarity = TIM_ICPOLARITY_RISING;         // 上升沿
    TIM_ICInitStructure.ICSelection = TIM_ICSELECTION_TRC;          // 捕获内部触发源ITR0
    TIM_ICInitStructure.ICPrescaler = TIM_ICPSC_DIV1;
    TIM_ICInitStructure.ICFilter = 0;
    LHL_TIM_IC_Init(pTIM1, &TIM_ICInitStructure, TIM_CHANNEL_1);
    
    /* 3.4 设为单次模式 */
    LHL_TIM_SetOnePulseMode(pTIM1, ENABLE);
    
    /* 3.5 开启捕获中断 */
    LHL_TIM_ITConfig(pTIM1, TIM_IT_CC1, ENABLE);
    NVIC_EnableIRQ(TIM1_IRQn);
    
    /* 4.1 配置MCO时钟引脚输出功能 */
    GPIO_InitStructure.Pin = GPIO_PIN_4;                            // P0.4->MCO
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;              
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;            
    GPIO_InitStructure.Pull = GPIO_NOPULL;                     
    GPIO_InitStructure.SchmittTrigger = DISABLE;                
    GPIO_InitStructure.Alternate = GPIO0_4_AF_ECLKOUT;              // MCO时钟输出功能
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);     
    
    /* 4.2 启动MCO输出HSI，可用于频率计或示波器 */
    LHL_RCC_MCOConfig(RCC_MCOSOURCE_HSI);
    
    printf("Original calibration value for HSI: %x\n", (pRCC->CR>>3));    
    uICValue = 0;
    while(1)
    {
        /* 5. 按K1开启LPTIM2，其LSE时钟驱动的中断间隔被TIM1捕获，通过计数值即可获得当前精确频率，进而校准内部HSI时钟 */
        if (uICValue > 0)
        {
            uFrequency = uICValue * 1024;                           /* SYSCLK=捕获值xPCLK_PSCxLSE/LPTIM_PSC */
            LHL_RCC_CalibrateHSI(uFrequency, 16000000);             /* 校准到的目标频率：调整范围±3% */
            printf("Counter:%d\tFrequency:%dHz\tTrimcode:%x\n",uICValue, uFrequency,(pRCC->CR>>3));
            uICValue = 0;        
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

/* 配置按键K1引脚 */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;  

    /* LED输出 */     
    GPIO_InitStructure.Pin = GPIO_PIN_0;                        // P0.0->LED  
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;          
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = DISABLE;        
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);   

    /* 按键K1 */     
    GPIO_InitStructure.Pin = GPIO_PIN_3;                        // P0.3->KEY1        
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
