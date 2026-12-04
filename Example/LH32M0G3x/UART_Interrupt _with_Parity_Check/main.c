/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Public variable -----------------------------------------------------------*/
uint8_t uart_buffer[UART_SIZE] = {0};       // 10字节串口收发缓存
__RW uint8_t counter = 0;
   
/* Private define ------------------------------------------------------------*/
void SystemClock_Config(void);
void BTimer_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    UART_InitTypeDef UART_InitStructure;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    /* 配置时钟树：主频8MHz */
    SystemClock_Config();
    
    /* 1. 设置 UART GPIO复用引脚 */    
    GPIO_InitStructure.Pin = GPIO_PIN_1;               
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;                             // 复用AFIO
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                                 // P0.1 -> SIN0(UART_RX)
    
    GPIO_InitStructure.Pin = GPIO_PIN_2;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;                            // 复用AFIO
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                                 // P0.2 -> SOUT0(UART_TX)
   
    /* 2. 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;                                  // 最高波特率小于时钟频率/16
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;                    // 数据位数：8
    UART_InitStructure.UART_StopBits = UART_StopBits_1;                         // 停止位数：1
    UART_InitStructure.UART_Parity = UART_Parity_Even;                          // 校验位：偶校验
    LHL_UART_Init(pUART0, &UART_InitStructure);
    
    /* 3. 开启UART中断并设置优先级；使能错误中断后，BI/FE/PE/OE都可以请求中断 */
    LHL_UART_ITConfig(pUART0, UART_IT_ERBFI | UART_IT_ELSI, ENABLE);            // 使能UART0接收和错误中断    
    NVIC_EnableIRQ(UART0_IRQn);                                                 // 开启NVIC中断
    NVIC_SetPriority(UART0_IRQn, 1);                                            // 设置NVIC优先级为1
    
    printf("\nSend 10 letters to receive its counterpart\n");   
    counter = 0;
    while(1)
    {   
        /* 4. 固定长度收发，任务在UART中断函数中处理 */
        if (counter >= UART_SIZE)
        {
            LHL_UART_ITConfig(pUART0, UART_IT_ETBEI, ENABLE);                   // 使用UART发送中断
            while(counter);                                                     // 等待所有数据清空
        }
    }
}

/* 配置时钟树：主频16MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2;                 // SYSCLK = 32MHz/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV2;                        // PCLK   = SYSCLK/2 = 8MHz
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;                         // PCLK1  = HCLK
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;                         // PCKL2  = HCLK
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1);                                                               // Clock Error Handler
    }
}

/*********************************End of File**********************************/
