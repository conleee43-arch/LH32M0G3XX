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
DMA_HandleTypeDef hDMA0, hDMA1;
   
/* Private definition --------------------------------------------------------*/
void SystemClock_Config(void);
void BTimer_Config(void);
void GPIO_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    DMAMUX_InitTypeDef DMAMUX_InitStructure;
    GPIO_InitTypeDef GPIO_InitStructure;
    UART_InitTypeDef UART_InitStructure;
    uint32_t commBuffer[COMM_SIZE];     
    
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();  
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置BTimer：用于精确计时 */
    BTimer_Config();
    /* 配置GPIO：P0.0->LED */
    GPIO_Config();
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);
    
    /* 1. 设置 UART GPIO复用引脚 */    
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
   
    /* 2. 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;              // 硬件最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;// 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;     // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;      // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
    
    printf ("\n======== LH32M0G UART with DMA Demonstration ==========\n\n");    
    printf ("Communication buffer init values: \n");    
    for(uint8_t i=0;i<COMM_SIZE;i++)
    {
        printf("%x ", commBuffer[i]);
    }
    printf ("\nPlease send %d letters: \n", COMM_SIZE);  

    /* 3.1 配置DMAUX 请求源UART0 RX，触发DMA通道0 */
    DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_0;               // 配置DMA0触发源
    DMAMUX_InitStructure.Request_Source = REQUEST_SOURCE_UART0_RX;  // 触发源UART0 RX
    DMAMUX_InitStructure.Periodic_Trigger = DISABLE;                // 禁用周期触发
    DMAMUX_InitStructure.Cmd = ENABLE;                              // 使能
    LHL_DMAMUX_Init(&DMAMUX_InitStructure);  
    
    /* 3.2 配置DMAUX 请求源UART0 TX，触发DMA通道1 */
    DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_1;               // 配置DMA1触发源
    DMAMUX_InitStructure.Request_Source = REQUEST_SOURCE_UART0_TX;  // 触发源UART0 TX
    DMAMUX_InitStructure.Periodic_Trigger = DISABLE;
    DMAMUX_InitStructure.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitStructure);
    
    /* 3.3 配置DMA通道0，负责UART0 RX数据搬运到缓存区 */
    hDMA0.Channel = DMA_CHANNEL_0;                                  // DMA0
    hDMA0.Mode = DMA_DIRECT_MODE;                                   // 直接模式
    hDMA0.Request = DMA_HARDWARE_REQUEST;                           // 硬件触发
    hDMA0.Init.Direction = DMA_PERIPH_TO_MEMORY;                    // 外设->内存
    hDMA0.Init.Src_Address = (uint32_t)(&pUART0->RBR_THR_DLL);      // 源：UART0 RX寄存器
    hDMA0.Init.Dest_Address = (uint32_t)&commBuffer;                // 目的：缓存区
    hDMA0.Init.Data_Width = DMA_DATA_WIDTH_4B;                      // 数据宽度等于寄存器宽度
    hDMA0.Init.Data_Size = 1;                                       // 每次读取1个寄存器
    hDMA0.Init.Repetition = COMM_SIZE;                              // 重复读取10次
    hDMA0.Init.Trans_Mode = DMA_CYCLIC_TRANSMISSION;                // 循环模式
    if (LHL_DMA_Init(&hDMA0) != LHL_OK)
    {
        while(1);                                                   // DMA Init Error 
    }   
    LHL_DMA_ITConfig(&hDMA0, DMA_IT_MAJOR, ENABLE);                 // 开启DMA0主中断
    NVIC_EnableIRQ(DMA1_CH0_IRQn);
    
    /* 3.4 配置DMA通道1，负责缓存区数据搬运到UART0 TX数据 */
    hDMA1.Channel = DMA_CHANNEL_1;                                  // 句柄更改为DMA1
    hDMA1.Mode = DMA_DIRECT_MODE;                                   
    hDMA1.Request = DMA_HARDWARE_REQUEST;                           
    hDMA1.Init.Direction = DMA_MEMORY_TO_PERIPH;                    // 内存->外设
    hDMA1.Init.Src_Address = (uint32_t)&commBuffer;                 // 源：缓存区
    hDMA1.Init.Dest_Address = (uint32_t)(&pUART0->RBR_THR_DLL);     // 目的：UART0 TX寄存器
    hDMA1.Init.Data_Width = DMA_DATA_WIDTH_4B;                 
    hDMA1.Init.Data_Size = 1;                          
    hDMA1.Init.Repetition = COMM_SIZE;                         
    hDMA1.Init.Trans_Mode = DMA_SINGLE_TRANSMISSION;                // 单次模式
    if (LHL_DMA_Init(&hDMA1) != LHL_OK)
    {
        while(1);                                                   // DMA Init Error 
    }   
    LHL_DMA_ITConfig(&hDMA1, DMA_IT_MAJOR, ENABLE);                 // 开启DMA1主中断
    NVIC_EnableIRQ(DMA1_CH1_IRQn);
    
    /* 4. DMA定长接收延时。
     *  DMA0默认启动，等待接收UART0 RX 10个数据，存放到commBuffer中。
     *  每收到10个数据，会触发DMA0主中断。
     *  在DMA0主中断中，启动DMA1，发送commBuffer中的10个数据，发送完成后自动停止，并触发DMA1主中断 */
    LHL_DMA_Start(&hDMA0);
    
    while(1);
}

/* 配置时钟树：主频16MHz */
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

void BTimer_Config(void)
{
    BTIM_Base_InitTypeDef BTIM_InitStructure;

    /* 1. 初始化BTIM TImer Base */  
    BTIM_InitStructure.MDIS = ENABLE;                       // 启用BTIM
    BTIM_InitStructure.FreezingMode = DISABLE;              
    BTIM_InitStructure.ChainedMode = ENABLE;                // 启用链式32位模式    
    LHL_BTIM_Base_Init(pBTIM, &BTIM_InitStructure); 
  
    /* 2. Freerun模式启动链式模式定时器，此模式下参数2与参数3必须设置为最大值0xFFFF */   
    LHL_BTIM_Start(BTIMER, 0xFFFF, 0xFFFF);     

}

/* 配置LED */ 
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;  

    LHL_GPIO_DeInit();                                                          // 复位所有GPIO默认状态
    
    GPIO_InitStructure.Pin = GPIO_PIN_0;                                        // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;                              // 驱动能力4mA（根据负载调整）
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO; 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
}

/*********************************End of File**********************************/
