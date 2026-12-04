/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Global variable------------------------------------------------------------*/
uint16_t uDelayTime;

/* Private define ------------------------------------------------------------*/
void SystemClock_Config(void);
void UART_Config(void);
void GPIO_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint8_t rx = 0;

    /* 进入App，默认开启中断 */
    __enable_irq();

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    
    /* 配置GPIO：LED和KEY */
    GPIO_Config();
    
    /* 配置串口0：115200bps */
    UART_Config();
    
    /* 开启Systick */
    LHL_SysTick_Init(LHL_TICK_PRIO_LOWEST);                     // SYSTICK最低优先级
    
    printf("\nHi! Note this is App 2.\n");

    uDelayTime = 2000;
    while(1)
    {
        /* LED闪烁；按下按键更改闪烁频率 */        
        LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_0);
        LHL_Delay(uDelayTime);
        
         /* 判断是否接收到上位机命令字"0"(0x30) */
        if(LHL_UART_Receive(pUART0, &rx, 1, LHL_MIN_TIMEOUT) == LHL_OK)
        {
            if (rx == 0x30)
            {
                /* 请求更新标志位：指向SRAM的最后位置 */
                *(volatile uint64_t *)(IAP_FLAG_ADDRESS) = IAP_VALID_FLAG;
                
                printf("\nSystem reset to enter boot mode\n");

                LHL_GPIO_DeInit();
                
                /* 系统复位 */     
                __LHL_DSB
                __LHL_ISB                
                NVIC_SystemReset();                         
            }
        }
    }
}

/* 配置时钟树：主频4MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2;     // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV4;            // PCLK = SYSCLK/4 = 4MHz
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;             // PCLK1 = HCLK
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;             // PCKL2 = HCLK
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1);                                                   // CLock Error Handler
    }
}

/* 配置GPIO：LED和KEY */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;
    
    /* 配置GPIO引脚 */
    GPIO_InitStructure.Pin = GPIO_PIN_0;                        // P0.0->LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;      
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;     
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = DISABLE;        
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);         
 
    GPIO_InitStructure.Pin = GPIO_PIN_3;                        // P0.3->KEY 1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;         
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);        
    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);                   // KEY1->EXTI3    
   
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;      
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING; 
	EXTI_InitStructure.LineCmd = ENABLE;
	LHL_EXTI_Init(&EXTI_InitStructure);                         // 设置EXTI3
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                               // 开启NVIC中断
    NVIC_SetPriority(EXTI2_3_IRQn, 2);                          // EXIT3优先级为2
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
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;                 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                     // P0.1 -> SIN0(UART_RX)
        
    GPIO_InitStructure.Pin = GPIO_PIN_2;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;                
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                     // P0.2 -> SOUT0(UART_TX)

    /* 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;                      // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;        // 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;             // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;              // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}

/*********************************End of File**********************************/
