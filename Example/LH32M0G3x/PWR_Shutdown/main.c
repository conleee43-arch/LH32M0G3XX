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
void UART_Config(void);
static __RW uint32_t uCount;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;  
    EXTI_InitTypeDef EXTI_InitStructure;

    /* 软延时防止误操作深度休眠导致无法连接 */
    LHL_Delay_uS(2000000);
    
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();    
    /* 复位所有GPIO默认状态 */
    LHL_GPIO_DeInit();    
    /* 主时钟：4MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    
    printf("\n\n***** LH32M0G3x Power Mode Shutdown Demonstration *****\n\n");
    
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
    LHL_PWR_SetPowerMode(PWR_MODE_SHUTDOWN);
    
    uCount = 0;
    
    while(1)
    {
        LHL_Delay_uS(5000000);
        
        /* 4. 执行休眠，等待中断唤醒 */
        printf("T%x\n", uCount);
        LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);
        LHL_PWR_EnterSleep();
        
        /* 5. 应该永远不会运行到此处
         *   Shutdown只能通过RESET按键重启，且SRAM内容丢失 */
        LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);
    }
}

/* 配置时钟树 */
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
    UART_InitStructure.UART_BaudRate = 115200;              // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;// 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;     // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;      // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}
/*********************************End of File**********************************/
