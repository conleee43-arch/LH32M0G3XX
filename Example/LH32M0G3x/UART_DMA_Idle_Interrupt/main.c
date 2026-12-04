/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private definition --------------------------------------------------------*/
#define MAX_COMM_SIZE 256                                                       /* 通信环形缓冲区长度 */
#define IDLE_FRAME_INTERVAL 3                                                   /* 空闲帧长度 */
#define COMM_BUAD_RATE 9600                                                     /* 串口波特率 */
#define TCD_COUNT 2

/* Private declaration --------------------------------------------------------*/
void SystemClock_Config(void);
void BTimer_Config(void);
void GPIO_Config(void);

/* Global variable -----------------------------------------------------------*/
bool bCommFlag;                                                                 /* 串口空闲帧标志 */ 

uint32_t flag;
/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    UART_InitTypeDef UART_InitStructure;
    BTIM_Base_InitTypeDef BTIM_InitStructure;
    DMAMUX_InitTypeDef DMAMUX_InitStructure;    
    DMA_HandleTypeDef hDMA0, hDMA1;                     
    DMA_InitTypeDef DMA_InitStructure[TCD_COUNT];               /* 分散聚合模式的多个初始化结构体参数 */
    DMA_DES_N_TypeDef TCD_Quene[TCD_COUNT] __ALIGN(32);         /* DMA TCD描述符必须32位对齐*/
    uint16_t IdleFrameValue;                                    /* 空闲帧对应定时长度 */
    uint32_t BTimerCTRLValue[2];                                /* 定时器配置参数 */
    uint32_t lastBufferIndex, currentBufferIndex, currentCommLength;
    uint8_t commBuffer[MAX_COMM_SIZE];
    
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();  
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置GPIO：P0.0->LED */
    GPIO_Config();
    
    /* 1. 设置 UART GPIO复用引脚 */    
    GPIO_InitStructure.Pin = GPIO_PIN_1;               
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;         
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 // P0.1 -> SIN0(UART_RX)
    
    GPIO_InitStructure.Pin = GPIO_PIN_2;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;        
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 // P0.2 -> SOUT0(UART_TX)
   
    /* 2. 设置UART参数 */
    UART_InitStructure.UART_BaudRate = COMM_BUAD_RATE;          // 硬件最高波特率需小于时钟频率/16
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;    // 数字位数：8
    UART_InitStructure.UART_StopBits = UART_StopBits_1;         // 停止位数：1
    UART_InitStructure.UART_Parity = UART_Parity_None;          // 校验位：无
     LHL_UART_Init(pUART0, &UART_InitStructure);    
    printf ("\n\n======== LH32M0G UART Idle Interrupt with DMA Demonstration ==========\n\n");    
    printf ("Please send any length(<256 Bytes) of letters: \n"); 

    /* 3.1 初始化BTIM TImer Base，用于串口空闲帧超时监控 */      
    BTIM_InitStructure.MDIS = ENABLE;                           // 启用基础定时器
    BTIM_InitStructure.FreezingMode = DISABLE;              
    BTIM_InitStructure.ChainedMode = DISABLE;        
    LHL_BTIM_Base_Init(pBTIM, &BTIM_InitStructure);
    
    /* 3.2 计算空闲间隔：超时时间为IDEL_FRAME_INTERVAL个数据位 */
    IdleFrameValue = (uint16_t) (SystemCoreClock * IDLE_FRAME_INTERVAL * 10 / COMM_BUAD_RATE) - 1;    
    LHL_BTIM_SetPeriod(BTIMER_1, IdleFrameValue);
    
    /* 3.3 配置BTIMER CTRL寄存器参数，DMA1负责写入 */
    BTimerCTRLValue[0] = 0;
    BTimerCTRLValue[1] = BTIM_TCTRL_TEN_Msk | BTIM_TCTRL_TIE_Msk;
    
    /* 3.4 开启BTIM1中断：产生中断表示串口接收到一帧数据，且空闲时间超过空闲间隔设定 */     
    LHL_BTIM_ITConfig(BTIMER_1, ENABLE);                        
    NVIC_EnableIRQ(TIM6_IRQn);                                  // BTIMER1对应TIM6_IRQ
    
    /* 4.1 配置DMAUX 请求源UART0 RX，触发MA0 */
    DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_0;
    DMAMUX_InitStructure.Request_Source = REQUEST_SOURCE_UART0_RX;
    DMAMUX_InitStructure.Periodic_Trigger = DISABLE;
    DMAMUX_InitStructure.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitStructure);  
    
    /* 4.2 配置DMA0，请求源来自DMAMUX UART_RX，用于搬运UART RX数据 */
    hDMA0.Channel = DMA_CHANNEL_0;
    hDMA0.Request = DMA_HARDWARE_REQUEST;
    hDMA0.Mode = DMA_CHAINING_MODE;
    hDMA0.Init.Direction = DMA_PERIPH_TO_MEMORY;                // 外设->内存
    hDMA0.Init.Src_Address = (uint32_t)(&pUART0->RBR_THR_DLL);
    hDMA0.Init.Dest_Address = (uint32_t)commBuffer;             // 串口数据环形缓存区
    hDMA0.Init.Data_Width = DMA_DATA_WIDTH_1B;
    hDMA0.Init.Data_Size = 1;                                   
    hDMA0.Init.Repetition = MAX_COMM_SIZE;                      
    hDMA0.Init.Trans_Mode = DMA_CYCLIC_TRANSMISSION; 
    hDMA0.Init.Chaining = TO_DMA_CHANNEL_1;                     // 链式触发DMA1
    if (LHL_DMA_Init(&hDMA0) != LHL_OK)      
    {
        while(1);                          
    }    
    
    /* 4.3 配置DMA通道1，由DMA0触发，用于搬运BTIM设置参数 */    
    hDMA1.Channel = DMA_CHANNEL_1;                              // 句柄->Handle1
    hDMA1.Request = DMA_HARDWARE_REQUEST;
    hDMA1.Mode = DMA_SCATTER_GATHER_MODE;                       // 分散-聚合模式
    hDMA1.TCD_Count = TCD_COUNT;                                // TCD描述符数量
    hDMA1.TCD_List = TCD_Quene;                                 // TCD描述符链表
    hDMA1.TCD_Init = DMA_InitStructure;                         // TCD初始化队列
    
    DMA_InitStructure[0].Direction = DMA_MEMORY_TO_PERIPH;      // TCD0用于复位BTIM寄存器
    DMA_InitStructure[0].Src_Address = (uint32_t)&BTimerCTRLValue[0];
    DMA_InitStructure[0].Dest_Address = (uint32_t)(&pBTIM->TCTRL_1);
    DMA_InitStructure[0].Data_Width = DMA_DATA_WIDTH_4B;
    DMA_InitStructure[0].Data_Size = 1;                          
    DMA_InitStructure[0].Repetition = 1;                        
    DMA_InitStructure[0].Trans_Mode = DMA_CYCLIC_TRANSMISSION;
    DMA_InitStructure[0].TCD_Address = (int32_t)&TCD_Quene[1];
    DMA_InitStructure[0].Auto_Start = DISABLE;
    DMA_InitStructure[0].INT_Major = DISABLE;
    DMA_InitStructure[0].INT_Half = DISABLE;
    DMA_InitStructure[0].Chaining = TO_DMA_CHANNEL_NONE;
    
    DMA_InitStructure[1].Direction = DMA_MEMORY_TO_PERIPH;      // TCD1用于重启BTIM寄存器
    DMA_InitStructure[1].Src_Address = (uint32_t)&BTimerCTRLValue[1];
    DMA_InitStructure[1].Dest_Address = (uint32_t)(&pBTIM->TCTRL_1);
    DMA_InitStructure[1].Data_Width = DMA_DATA_WIDTH_4B;
    DMA_InitStructure[1].Data_Size = 1;            
    DMA_InitStructure[1].Repetition = 1;             
    DMA_InitStructure[1].Trans_Mode = DMA_CYCLIC_TRANSMISSION;        
    DMA_InitStructure[1].TCD_Address = (int32_t)&TCD_Quene[0];    
    DMA_InitStructure[1].Auto_Start = ENABLE;
    DMA_InitStructure[1].INT_Major = DISABLE;
    DMA_InitStructure[1].INT_Half = DISABLE;
    DMA_InitStructure[1].Chaining = TO_DMA_CHANNEL_NONE;
    if (LHL_DMA_Init(&hDMA1) != LHL_OK)                          
    {
        while(1);                                
    } 
    
    /* 4.5 显式启动DMA0*/
    LHL_DMA_Start(&hDMA0);
    
    lastBufferIndex = (uint32_t)&commBuffer;
    currentBufferIndex = (uint32_t)&commBuffer;
    bCommFlag = false;
    while(1)
    {
        /* 5. DMA不定长接收，实现UART空闲帧功能。使能DMA CH0，自动接收Rx数据存放到commBuffer中。
        *  每次收到1字节UART RX数据，则重置BTIM1，定时周期为3个字节时间长度。
        *  如果BTIM1中断触发，说明超时未接收到有效串口数据，则判定为UART空闲帧 */ 
        if(bCommFlag)
        {
            lastBufferIndex = currentBufferIndex;
            currentBufferIndex = LHL_DMA_GetDestAddress(DMA_CHANNEL_0);
            /* 环形缓冲区数据长度计算 */
            if (currentBufferIndex > lastBufferIndex)
            {
                currentCommLength = currentBufferIndex - lastBufferIndex; 
            }
            else
            {
                currentCommLength = currentBufferIndex + MAX_COMM_SIZE - lastBufferIndex; 
            }            
            /* 依次打印上个通信帧数据 */        
            for (uint32_t i=0;i<currentCommLength;i++)
            {
                printf("%c",*((uint8_t *)lastBufferIndex++));
                if (lastBufferIndex >= (uint32_t)&commBuffer + MAX_COMM_SIZE)
                {
                    lastBufferIndex = (uint32_t)&commBuffer;
                }
            }
            bCommFlag = false;           
        }    
    }
}

/* 配置时钟树：主频16MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2;                 // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV2;                        // PCLK = SYSCLK/4 = 4MHz
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;                         // PCLK1 = HCLK
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;                         // PCKL2 = HCLK
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1);                                                               // Error Handler
    }
}

/* 配置LED */ 
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;  

    LHL_GPIO_DeInit();                                                          // 复位所有GPIO默认状态
    
    GPIO_InitStructure.Pin = GPIO_PIN_0 | GPIO_PIN_4;                           // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;                              // 驱动能力4mA（根据负载调整）
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO; 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);                                     // 亮LED
}

/*********************************End of File**********************************/
