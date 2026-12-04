/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Public --------------------------------------------------------------------*/
uint8_t uart_buffer[MAX_SIZE];                                                  // 串口收发缓存
__RW uint8_t counter;

/* Private -------------------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);

/* Functions ------------------ -----------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;
    UART_InitTypeDef UART_InitStructure;
    uint32_t timeout;

    /* 软延时防止低功耗休眠致无法连接 */
    LHL_Delay_uS(1000000);
    
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    /* 复位所有GPIO引脚 */      
    LHL_GPIO_DeInit();
    /* 配置GPIO：P0.0->LED */
    GPIO_Config();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    
    /* 1. 配置UART TX/RX和LED引脚参数 */        
    GPIO_InitStructure.Pin = GPIO_PIN_4;                                        // P1.4同时做UART_RX和EXTI4功能。
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;                                  // 输入模式
    GPIO_InitStructure.Pull = GPIO_PULLUP;                                      // 上拉电阻
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.SchmittTrigger = ENABLE;                                 // 开启施密特触发器输入
    GPIO_InitStructure.Alternate = GPIO1_4_AF_SIN0;                             // 上电时初始化为UART_RX
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);
       
    GPIO_InitStructure.Pin = GPIO_PIN_5;                                        // P1.5 -> SOUT0(URAT_TX)
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO1_5_AF_SOUT0;
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);
   
    /* 2. 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 4800;                                    // 低功耗波特率限制：DeepSleep2低于4800bps，DeepSleep1低于19200bps
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;                    // 数字位数：8
    UART_InitStructure.UART_StopBits = UART_StopBits_1;                         // 停止位数：1
    UART_InitStructure.UART_Parity = UART_Parity_None;                          // 校验位：无
    LHL_UART_Init(pUART0, &UART_InitStructure);
    
    /* 3. 开启UART中断并设置优先级 */
    LHL_UART_ITConfig(pUART0, UART_IT_ERBFI, ENABLE);                           // 使能UART0接收中断
    NVIC_SetPriority(UART0_IRQn, 1);                                            // 设置UART0优先级为1
    NVIC_EnableIRQ(UART0_IRQn);
    
    /* 4. 配置EXTI中断并设置优先级 */        
    LHL_GPIO_SetEXTILine(pGPIO1, GPIO_PIN_4);                                   // P1.4 -> EXTI4
    
    EXTI_InitStructure.Line = EXTI_LINE_4;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;                              // 中断模式
    EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;                          // 下降沿触发
    EXTI_InitStructure.LineCmd = ENABLE;                                        // 使能EXTI4
    LHL_EXTI_Init(&EXTI_InitStructure);                                         
    
    NVIC_SetPriority(EXTI4_7_IRQn, 0);                                          // 设置EXTI4优先级为0
    NVIC_EnableIRQ(EXTI4_7_IRQn);                                               // 使能EXTI4 NVIC中断
        
    /* 4. 进入低功耗休眠之前的准备工作，设置休眠模式 */
    LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2);

    printf("\n\n***** LH32M0G3x Deepsleep Power Mode with LPUART Demonstration *****\n\n");
    printf("Initialization completed, ready to sleep...\n");
    printf("Waiting for data frame to wakeup!\n");
    while(1)
    {
        counter = 0;
        timeout = 0xFFFF;
    
        /* 6. 执行休眠 */
        LHL_PWR_EnterSleep();
        
        /* 7. 如果收到的数据超过5个字节则开始发送串口缓存数据 */
        while ((counter < MAX_SIZE/2) && (timeout > 0))
        {
            timeout--;
        }

        LHL_UART_Transmit(pUART0, uart_buffer, MAX_SIZE, LHL_NRM_TIMEOUT);
        
        /* 8. 确认串口数据收发完毕后，清除EXTI4 Pending Interrupt并重新使能 */
        LHL_EXTI_ClearPending(EXTI_LINE_4);
            
        NVIC_ClearPendingIRQ(EXTI4_7_IRQn);
            
        NVIC_EnableIRQ(EXTI4_7_IRQn);
          
        LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);                                   // 熄灯准备休眠
    }
}

/* 配置时钟树：主频4MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2;                 // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV4;                        // PCLK = SYSCLK/1 = 4MHz
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;                         // PCLK1 = HCLK
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;                         // PCKL2 = HCLK    
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1);                                                               // Error Handler
    }
}

/* 配置GPIO：P0.0->LED */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.Pin = GPIO_PIN_0;                                        // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;                              // 驱动能力4mA
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);                                       // 熄灯
}

/*********************************End of File**********************************/
