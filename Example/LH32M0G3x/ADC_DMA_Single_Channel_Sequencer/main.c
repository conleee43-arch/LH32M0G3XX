/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private Declaration -------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);

/* Private Define ------------------------------------------------------------*/
#define DATA_SIZE 10
#define SEQUENCER_COUNT 4

/* Global Variable -----------------------------------------------------------*/
__RW uint8_t adcFlag;
__RW uint8_t adcINT;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;
    ADC_SingleCSInitTypeDef ADC_CSInitStruture;             /* 单ADC序列器初始化结构体 */
    ADC_Config_t ADC_Config[SEQUENCER_COUNT] __ALIGN(32);   /* 单ADC序列器参数，必须32位对齐 */
    ADC_Data_t adcBuffer[SEQUENCER_COUNT];                  /* 单ADC序列器缓存区 */
    DMAMUX_InitTypeDef DMAMUX_InitStructure;
    DMA_HandleTypeDef hDMA0, hDMA1;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* GPIO：LED输出 */
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x ADC Single Channel Sequencer with DMA Demonstration *****\n\n");

    /* 1. 初始化内部基准 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;                     // 内部基准电压2.5V
    REF_InitStructure.VREF_Boost = DISABLE;
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                    // 禁用VDrive输出    
    LHL_REF_Init(&REF_InitStructure);
    
    /* 2.1 初始化ADC0和ADC1通道序列器：首先配置ADC通用参数，固定模式单次转换。
    * 然后序列器模式专用结构体配置：多个顺序通道，序列器循环模式，序列器触发源 */   
    ADC_InitStructure.FS = ADC_SPS_12P5;                            // 输出速率12.5SPS（4通道轮询吞吐率近似1SPS）
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                         
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                      
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       
    ADC_InitStructure.REF_BUFP = ENABLE;                            
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    ADC_InitStructure.Reference = 2500.0f;
    
    ADC_CSInitStruture.ADC_ID = ADC_0;                              // ADC0
    ADC_CSInitStruture.ADC_CFG = ADC_Config;                        // 序列配置
    ADC_CSInitStruture.Active_Channels = SEQUENCER_COUNT;           // 序列通道数量
    ADC_CSInitStruture.Cycle_Mode = DISABLE;                        // 循环使能：软件触发一次，无限循环；硬件触发一次，循环序列后等待下次触发。
    ADC_CSInitStruture.Sequencer_Trigger = ADC_TRIGGER_SOFTWARE;    // 循环禁用：软件触发一次，循环序列后停止；硬件触发一次，依次采集一个通道。
    ADC_CSInitStruture.AINP_Channel[0] = ADC0_AINP_AIN0;            // ADC0的序列转换通道：0->1->2->3->0->...                                    
    ADC_CSInitStruture.AINM_Channel[0] = ADC0_AINM_AVSS;           
    ADC_CSInitStruture.AINP_Channel[1] = ADC0_AINP_AIN1;           
    ADC_CSInitStruture.AINM_Channel[1] = ADC0_AINM_AVSS;
    ADC_CSInitStruture.AINP_Channel[2] = ADC0_AINP_AIN2;           
    ADC_CSInitStruture.AINM_Channel[2] = ADC0_AINM_AVSS;
    ADC_CSInitStruture.AINP_Channel[3] = ADC0_AINP_AIN3;           
    ADC_CSInitStruture.AINM_Channel[3] = ADC0_AINM_AVSS;
    
    LHL_ADC_SingleChannelSequencerInit(&ADC_InitStructure, &ADC_CSInitStruture);
    
    /* 2.2 通道序列器模式必须使能相应ADC的DMA功能 */       
    LHL_ADC_DMACmd(ADC_0, ENABLE);                                  // 使能ADC0的DMA功能
    
    /* 3.1 配置DMAUX：DMA0的请求源来自ADC0 */
    DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_0;
    DMAMUX_InitStructure.Request_Source = REQUEST_SOURCE_ADC0;
    DMAMUX_InitStructure.Periodic_Trigger = DISABLE;
    DMAMUX_InitStructure.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitStructure); 

    /* 3.2 配置DMA0：用于读取ADC0数据和状态 */
    hDMA0.Channel = DMA_CHANNEL_0;                                  // 句柄hDMA0
    hDMA0.Mode = DMA_CHAINING_MODE;
    hDMA0.Request = DMA_HARDWARE_REQUEST;
    hDMA0.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hDMA0.Init.Src_Address = (uint32_t)(&pADC->ADC_STATUS_0);       // 源地址读取ADC0数据
    hDMA0.Init.Dest_Address = (uint32_t)adcBuffer;
    hDMA0.Init.Data_Width = DMA_DATA_WIDTH_4B; 
    hDMA0.Init.Data_Size = 2;                                       // 状态和数据共2个寄存器
    hDMA0.Init.Repetition = SEQUENCER_COUNT;                                      
    hDMA0.Init.Trans_Mode = DMA_CYCLIC_TRANSMISSION;      
    hDMA0.Init.Chaining = TO_DMA_CHANNEL_1;                         // 完成后自动触发DMA1    
	if (LHL_DMA_Init(&hDMA0) != LHL_OK)                            
    {
        while(1);                                                   // DMA Init Error 
    }
        
    /* 4.1 配置DMA1：用于配置ADC0的通道寄存器 */
    hDMA1.Channel = DMA_CHANNEL_1;                                  // 句柄更改->hDMA1
    hDMA1.Mode = DMA_DIRECT_MODE;       
    hDMA1.Request = DMA_HARDWARE_REQUEST;
    hDMA1.Init.Direction = DMA_MEMORY_TO_PERIPH;    
    hDMA1.Init.Src_Address = (uint32_t)ADC_Config;                  // 源地址读取ADC0通道序列器的配置参数
    hDMA1.Init.Dest_Address = (uint32_t)(&pADC->ADC_CONTROL_0);     // 目的地址是ADC0寄存器
    hDMA1.Init.Data_Width = DMA_DATA_WIDTH_4B;                          
    hDMA1.Init.Data_Size = 2;                                        
    hDMA1.Init.Repetition = SEQUENCER_COUNT; 
    hDMA1.Init.Trans_Mode = DMA_CYCLIC_TRANSMISSION;  
	if (LHL_DMA_Init(&hDMA1) != LHL_OK)                            
    {
        while(1);                                                   // DMA Init Error 
    }    
    
    /* 4.2 使能DMA1中断 */
    LHL_DMA_ITConfig(&hDMA1, DMA_IT_MAJOR, ENABLE); 
    NVIC_EnableIRQ(DMA1_CH1_IRQn);       
    
    /* 5. 显式启动DMA0*/
    LHL_DMA_Start(&hDMA0);
    
    adcFlag = 0; 
    memset(&adcBuffer,0,sizeof(adcBuffer));
    while(1)
    {
        /* 运行逻辑：通过按键K1手动启动ADC0；
        *      ==》ADC转换完毕，触发DMA0搬运ADC0的数据；
        *      ==》DMA0搬运完毕，触发DMA1根据序列器配置ADC0的下一个转换通道；
        *      ==》DMA1配置完毕，ADC0下一个通道自动启动转换；
        *      ==》待所有ADC通道转换完毕则停止，并触发DMA1主中断 */  
         if (adcFlag > 0)
         {
            printf("\nADC0\n");                   
            for(uint8_t i=0;i<SEQUENCER_COUNT;i++)
            {
                printf("AINP0x%x-AINM0x%x: %x, %.3fmV\n", \
                        adcBuffer[i].ADC_Status&0x1F, \
                        ((adcBuffer[i].ADC_Status>>5)&0x1F), \
                        adcBuffer[i].ADC_Data, \
                        (double)LHL_ADC_GetVoltage(adcBuffer[i].ADC_Data, &ADC_InitStructure));
            }
            
            adcFlag = 0;
        }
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

/* GPIO: 配置外部按键KEY1为EXTI3中断，LED作为输出 */    
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;  
    EXTI_InitTypeDef EXTI_InitStructure;
    
    GPIO_InitStructure.Pin = GPIO_PIN_3;                // P0.3 -> K1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;         
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);           // 设置P0.3为EXTI3
 
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;      // 中断模式
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  
	EXTI_InitStructure.LineCmd = ENABLE;                // 使能EXTI3
	LHL_EXTI_Init(&EXTI_InitStructure);                 
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                       // 开启NVIC中断
    NVIC_SetPriority(EXTI2_3_IRQn, 0);                  // 设置EXIT3优先级为0    
    
    GPIO_InitStructure.Pin = GPIO_PIN_0;                // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;      // 驱动能力4mA
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO; 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);               // 关LED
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
