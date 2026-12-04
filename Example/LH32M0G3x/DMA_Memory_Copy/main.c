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
    
uint32_t srcBuffer[DATA_SIZE] = {0x01020304, 0x02030405, 0x03040506, 0x04050607,0x090A0B0C,
                                0x0D0E0F10, 0x11121314, 0x15161718, 0x191A1B1C, 0x1D1E1F20};
                                
uint32_t destBuffer[DATA_SIZE] = {0}; 
   
/* Private definination ------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    DMA_HandleTypeDef hDMA0;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop(); 
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置GPIO：P0.0->LED */
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();  
    printf ("\n======== LH32M0G DMA Memory Copy Demonstration ==========\n\n");    

    printf ("Source Memory Initial Value: \n");
    for(uint8_t i=0;i<DATA_SIZE;i++)
    {
        printf("%x ", srcBuffer[i]);
    }

    printf ("\nDestination Memory Initial Value: \n");
    for(uint8_t i=0;i<DATA_SIZE;i++)
    {
        printf("%x ", destBuffer[i]);
    }
    
    /* 1. 配置DMA0，用于内存复制 */  
    hDMA0.Channel = DMA_CHANNEL_0;                			// DMA0
    hDMA0.Request = DMA_SOFTWARE_REQUEST;         			// 软件触发
    hDMA0.Mode = DMA_DIRECT_MODE;              				// 直接模式
    hDMA0.Init.Direction = DMA_MEMORY_TO_MEMORY;			// 内存->内存
    hDMA0.Init.Data_Size = DATA_SIZE;                    	// 每次传输10个数据
    hDMA0.Init.Data_Width = DMA_DATA_WIDTH_4B;		    	// 传输数据的宽度
    hDMA0.Init.Src_Address = (uint32_t)srcBuffer;           // 源地址
    hDMA0.Init.Dest_Address = (uint32_t)destBuffer;		    // 目的地址
    hDMA0.Init.Trans_Mode = DMA_SINGLE_TRANSMISSION;      	// 单次模式
    hDMA0.Init.Repetition = 1;                            	// 不重复传输
    if (LHL_DMA_Init(&hDMA0) != LHL_OK)
    {
        while(1);                                           // DMA Init Error 
    }
    
    /* 2. 使能DMA中断 */
    LHL_DMA_ITConfig(&hDMA0, DMA_IT_MAJOR, ENABLE);         // 开启DMA0主中断
    NVIC_EnableIRQ(DMA1_CH0_IRQn);          
    
    while(1)
    {
        /* 3. 自动传输，从src拷贝到dest，完成后触发DMA_CH0中断*/
        LHL_DMA_Start(&hDMA0);
        
        LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);
        LHL_Delay_uS(10000000);                             // 延时10S
    }    
}

/* 配置时钟树：主频4MHz */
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

/* 配置LED */ 
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;  

    LHL_GPIO_DeInit();                                  // 复位所有GPIO默认状态
    
    GPIO_InitStructure.Pin = GPIO_PIN_0;                // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;      // 驱动能力4mA（根据负载调整）
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO; 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);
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
