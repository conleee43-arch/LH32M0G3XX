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
#define SEQUENCER_COUNT 4                                   /* ADC序列器通道数 */
#define TCD_COUNT 2                                         /* 双缓冲用到2个描述符 */

typedef struct {
    ADC_DualData_t BufferA[SEQUENCER_COUNT];
    ADC_DualData_t BufferB[SEQUENCER_COUNT];
} ADC_DualData_Buffer_t;                                    /* 双ADC的双缓存区 */ 

/* Global Variable -----------------------------------------------------------*/
__RW uint32_t adcFlag;
__RW uint32_t uCurrentBuffer;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;
    ADC_DualCSInitTypeDef ADC_DualCSInitStruture;            /* 双ADC序列器初始化结构体 */
    ADC_DualConfig_t ADC_DualConfig[SEQUENCER_COUNT]  __ALIGN(128); /* 双ADC序列器参数，必须128位对齐 */
    ADC_DualData_Buffer_t adcBuffer __ALIGN(128);			/* 双ADC的数据缓冲区 */
    DMAMUX_InitTypeDef DMAMUX_InitStructure;
    DMA_HandleTypeDef hDMA0, hDMA1;                         /* 共用到2路DMA */
    DMA_InitTypeDef DMA_InitStructure[TCD_COUNT];           /* TCD描述符需要对应数量的DMA参数结构体 */
    DMA_DES_N_TypeDef TCD_Quene[TCD_COUNT] __ALIGN(32);     /* DMA TCD描述符必须32位对齐*/

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* GPIO：LED输出 */
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x ADC Dual Channel Sequencer with DMA Demonstration *****\n\n");

    /* 1.1 初始化内部基准 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;                         // 内部基准电压2.5V
    REF_InitStructure.VREF_Boost = DISABLE;
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                        // 禁用VDrive输出    
    LHL_REF_Init(&REF_InitStructure);
    
    /* 1.2 初始化ADC0和ADC1通道序列器：首先配置ADC通用参数，模式必须为单次转换。
    * 然后序列器模式专用结构体配置：多个通道号，序列器循环模式，以及序列器触发源 */   
    ADC_InitStructure.FS = ADC_SPS_12P5;                                // 输出速率
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                         
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                      
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       
    ADC_InitStructure.REF_BUFP = ENABLE;                            
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    ADC_InitStructure.Reference = 2500.0f;
    
    ADC_DualCSInitStruture.ADC_CFGs = ADC_DualConfig;                   // 双通道序列器参数表
    ADC_DualCSInitStruture.Active_Channels = SEQUENCER_COUNT;           // 序列通道共4个
    ADC_DualCSInitStruture.Cycle_Mode = DISABLE;                        // 循环使能：软件触发一次，无限循环；硬件触发一次，循环序列后等待下次触发。
    ADC_DualCSInitStruture.Sequencer_Trigger = ADC_TRIGGER_SOFTWARE;    // 循环禁用：软件触发一次，循环序列后停止；硬件触发一次，依次采集一个通道。
    ADC_DualCSInitStruture.AINP0_Channel[0] = ADC0_AINP_AIN0;           // ADC0的序列顺序：0->1->2->3->0->...                                    
    ADC_DualCSInitStruture.AINM0_Channel[0] = ADC0_AINM_AVSS;           
    ADC_DualCSInitStruture.AINP0_Channel[1] = ADC0_AINP_AIN1;           
    ADC_DualCSInitStruture.AINM0_Channel[1] = ADC0_AINM_AVSS;
    ADC_DualCSInitStruture.AINP0_Channel[2] = ADC0_AINP_AIN2;           
    ADC_DualCSInitStruture.AINM0_Channel[2] = ADC0_AINM_AVSS;
    ADC_DualCSInitStruture.AINP0_Channel[3] = ADC0_AINP_AIN3;           
    ADC_DualCSInitStruture.AINM0_Channel[3] = ADC0_AINM_AVSS;
    ADC_DualCSInitStruture.AINP1_Channel[0] = ADC1_AINP_AIN4;           // ADC1的序列顺序：4->5->7->8->4->......
    ADC_DualCSInitStruture.AINM1_Channel[0] = ADC1_AINM_AVSS;
    ADC_DualCSInitStruture.AINP1_Channel[1] = ADC1_AINP_AIN5;
    ADC_DualCSInitStruture.AINM1_Channel[1] = ADC1_AINM_AVSS;
    ADC_DualCSInitStruture.AINP1_Channel[2] = ADC1_AINP_AIN7;           
    ADC_DualCSInitStruture.AINM1_Channel[2] = ADC1_AINM_AVSS;
    ADC_DualCSInitStruture.AINP1_Channel[3] = ADC1_AINP_AIN8;
    ADC_DualCSInitStruture.AINM1_Channel[3] = ADC1_AINM_AVSS; 
    
    LHL_ADC_DualChannelSequencerInit(&ADC_InitStructure, &ADC_DualCSInitStruture);  // 初始化ADC双序列器功能
    
    /* 1.3 通道序列器模式必须使能同步模式和相应ADC的DMA功能 */       
    LHL_ADC_SetSync(ENABLE);                                            // 必须使用同步模式    
    LHL_ADC_DMACmd(ADC_0, ENABLE);                                      // 必须使能ADC0和ADC1的DMA功能
    LHL_ADC_DMACmd(ADC_1, ENABLE);
    
    /* 2. 配置DMAUX：DMA0的请求源来自ADC0 */
    DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_0;
    DMAMUX_InitStructure.Request_Source = REQUEST_SOURCE_ADC0;
    DMAMUX_InitStructure.Periodic_Trigger = DISABLE;
    DMAMUX_InitStructure.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitStructure); 

    /* 3. 配置DMA0：用于读取ADC0和ADC1的数据和状态 */
    hDMA0.Channel = DMA_CHANNEL_0;                                      // 句柄hDMA0
    hDMA0.Mode = DMA_SCATTER_GATHER_MODE;                               // 分散聚合模式
    hDMA0.Request = DMA_HARDWARE_REQUEST;                               // 硬件触发
    hDMA0.TCD_Count = TCD_COUNT;                                        // 2个TCD用于双缓冲
    hDMA0.TCD_List = TCD_Quene;                                         // TCD链表
    hDMA0.TCD_Init = DMA_InitStructure;                                 // TCD初始化队列
    
    DMA_InitStructure[0].Direction = DMA_PERIPH_TO_MEMORY;              // TCD0用于ADC0和ADC1的数据读取
    DMA_InitStructure[0].Src_Address = (uint32_t)(&pADC->IO_CONTROL_IOUT);
    DMA_InitStructure[0].Data_Width = DMA_DATA_WIDTH_16B;        
    DMA_InitStructure[0].Dest_Address = (uint32_t)&adcBuffer.BufferA[0];// 指向缓存区A
    DMA_InitStructure[0].Data_Size = 2;                        
    DMA_InitStructure[0].Repetition = SEQUENCER_COUNT;
    DMA_InitStructure[0].Trans_Mode = DMA_INTERVAL_TRANSMISSION;        // 间隔传输用于读写多个不相邻的寄存器
    DMA_InitStructure[0].Src_Interval_Factor = 3;
    DMA_InitStructure[0].Dest_Interval_Factor = 1;
    DMA_InitStructure[0].Chaining = TO_DMA_CHANNEL_1;                   // 链式触发DMA1用于ADC序列通道切换
    DMA_InitStructure[0].TCD_Address = (int32_t)&TCD_Quene[1];          // 完成后加载TCD1用于数据缓冲区切换
    DMA_InitStructure[0].Auto_Start = DISABLE;
    DMA_InitStructure[0].INT_Major = DISABLE;
    DMA_InitStructure[0].INT_Half = DISABLE; 
    
    DMA_InitStructure[1].Direction = DMA_PERIPH_TO_MEMORY;              // TCD1与TCD0基本一致
    DMA_InitStructure[1].Src_Address = (uint32_t)(&pADC->IO_CONTROL_IOUT);
    DMA_InitStructure[1].Data_Width = DMA_DATA_WIDTH_16B;        
    DMA_InitStructure[1].Dest_Address = (uint32_t)&adcBuffer.BufferB[0];// 指向缓存区B
    DMA_InitStructure[1].Data_Size = 2;                        
    DMA_InitStructure[1].Repetition = 4;
    DMA_InitStructure[1].Trans_Mode = DMA_INTERVAL_TRANSMISSION;
    DMA_InitStructure[1].Src_Interval_Factor = 3;
    DMA_InitStructure[1].Dest_Interval_Factor = 1;
    DMA_InitStructure[1].Chaining = TO_DMA_CHANNEL_1;
    DMA_InitStructure[1].TCD_Address = (int32_t)&TCD_Quene[0];          // 完成后回到TCD0
    DMA_InitStructure[1].Auto_Start = DISABLE;                      
    DMA_InitStructure[1].INT_Major = DISABLE;                       
    DMA_InitStructure[1].INT_Half = DISABLE;
    
	if (LHL_DMA_Init(&hDMA0) != LHL_OK)                            
    {
        while(1);                                                       // DMA Init Error 
    } 
        
    /* 4. 配置DMA1：用于配置ADC0和ADC1的各个设置寄存器 */
    hDMA1.Channel = DMA_CHANNEL_1;                                      // 注意句柄更改->hDMA1
    hDMA1.Mode = DMA_DIRECT_MODE;                                    
    hDMA1.Request = DMA_HARDWARE_REQUEST;
    hDMA1.Init.Direction = DMA_MEMORY_TO_PERIPH;                        
    hDMA1.Init.Src_Address = (uint32_t)&ADC_DualConfig[0];              // 源地址保存了ADC双通道序列器的配置参数列表
    hDMA1.Init.Data_Width = DMA_DATA_WIDTH_16B;      
    hDMA1.Init.Dest_Address = (uint32_t)(&pADC->INTERRUPT_CONTROL_0);   // 目的地址是ADC1 CHANNEL_CFG寄存器
    hDMA1.Init.Data_Size = 2;                                           
    hDMA1.Init.Repetition = SEQUENCER_COUNT;                            // 主循环次数等于序列器通道数
    hDMA1.Init.Trans_Mode = DMA_INTERVAL_TRANSMISSION;
    hDMA1.Init.Src_Interval_Factor = 1;
    hDMA1.Init.Dest_Interval_Factor = 3;
    
    if (LHL_DMA_Init(&hDMA1) != LHL_OK)                            
    {
        while(1);                                                       // DMA Init Error 
    } 
    
    /* 5. 配置完毕，使能DMA1中断 */
    LHL_DMA_ITConfig(&hDMA1, DMA_IT_MAJOR, ENABLE);                     // 开启DMA1主中断
    NVIC_EnableIRQ(DMA1_CH1_IRQn);   
    
    /* 6. 显式启动DMA0 */
    LHL_DMA_Start(&hDMA0);
    
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);
    adcFlag = 0; 
    memset(&adcBuffer,0,sizeof(adcBuffer));
    while(1)
    {
        /* 运行逻辑：通过按键K1手动启动ADC0（在同步模式下ADC1同时启动）
        *      ==》ADC转换完毕，触发DMA0搬运ADC0和ADC1的数据。
        *      ==》DMA0搬运完毕，触发DMA1搬运ADC0和ADC1的配置参数，启动下一组ADC转换通道，直到所有序列通道转换完成 */  
         if (adcFlag > 0)
         {
            if (uCurrentBuffer < (uint32_t)adcBuffer.BufferB)          // 通过获取DMA0的目的地址判断数据存放在哪个Buffer         
            {
                printf ("\nThe dual ADC data is stored in BufferB\n");
            }
            else
            {
                printf ("\nThe dual ADC data is stored in BufferA\n");
            }
            
            printf("[BufferA]\t\t\t\t[BufferB]\n");
            
            printf("ADC0\n");
            for(uint8_t i=0;i<SEQUENCER_COUNT;i++)                      // 打印缓存区的所有数据
            {
                printf("AINP0x%x-AINM0x%x: %x, %.3fmV\t", \
                        adcBuffer.BufferA[i].ADC0_Status&0x1F, \
                        ((adcBuffer.BufferA[i].ADC0_Status&0x3E0)>>5), \
                        adcBuffer.BufferA[i].ADC0_Data, \
                        (double)LHL_ADC_GetVoltage(adcBuffer.BufferA[i].ADC0_Data, &ADC_InitStructure));
                printf("AINP0x%x-AINM0x%x: %x, %.3fmV\t\n", \
                        adcBuffer.BufferB[i].ADC0_Status&0x1F, \
                        ((adcBuffer.BufferB[i].ADC0_Status&0x3E0)>>5), \
                        adcBuffer.BufferB[i].ADC0_Data, \
                        (double)LHL_ADC_GetVoltage(adcBuffer.BufferB[i].ADC0_Data, &ADC_InitStructure));
            }
            
            printf("ADC1\n");
            for(uint8_t i=0;i<SEQUENCER_COUNT;i++)
            {
                printf("AINP0x%x-AINM0x%x: %x, %.3fmV\t", \
                        adcBuffer.BufferA[i].ADC1_Status&0x1F, \
                        ((adcBuffer.BufferA[i].ADC1_Status&0x3E0)>>5), \
                        adcBuffer.BufferA[i].ADC1_Data, \
                        (double)LHL_ADC_GetVoltage(adcBuffer.BufferA[i].ADC1_Data, &ADC_InitStructure));
                printf("AINP0x%x-AINM0x%x: %x, %.3fmV\t\n", \
                        adcBuffer.BufferB[i].ADC1_Status&0x1F, \
                        ((adcBuffer.BufferB[i].ADC1_Status&0x3E0)>>5), \
                        adcBuffer.BufferB[i].ADC1_Data, \
                        (double)LHL_ADC_GetVoltage(adcBuffer.BufferB[i].ADC1_Data, &ADC_InitStructure));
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
    
    GPIO_InitStructure.Pin = GPIO_PIN_3;                        // P0.3 -> K1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;         
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);                   // 设置P0.3为EXTI3
 
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;              // 中断模式
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  
	EXTI_InitStructure.LineCmd = ENABLE;                        // 使能EXTI3
	LHL_EXTI_Init(&EXTI_InitStructure);                 
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                               // 开启NVIC中断
    NVIC_SetPriority(EXTI2_3_IRQn, 0);                          // 设置EXIT3优先级为0    
    
    GPIO_InitStructure.Pin = GPIO_PIN_0;                        // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;              // 驱动能力4mA
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO; 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);                     // 亮LED灯   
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
