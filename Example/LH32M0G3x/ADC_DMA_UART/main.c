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
#define TCD_COUNT 2

typedef struct {
    uint32_t    ADC0_Data; 
    uint32_t    ADC1_Data;  
} ADC_DoubleData_t;                                     /* 双ADC 数据 */

/* Global Variable -----------------------------------------------------------*/
bool adcFlag;
DMA_HandleTypeDef hDMA0, hDMA1;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;
    DMAMUX_InitTypeDef DMAMUX_InitStructure;
    DMA_InitTypeDef DMA_InitStructure[TCD_COUNT];       /* 分散聚合模式的多个初始化结构体参数 */
    DMA_DES_N_TypeDef TCD_Quene[TCD_COUNT] __ALIGN(32); /* DMA TCD描述符必须32位对齐*/
    ADC_DoubleData_t dADCBuffer;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* GPIO：LED输出 */
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x ADC MAX SPEED with DMA Demonstration *****\n\n");

    /* 1.1 初始化内部基准 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;                     // 内部基准电压2.5V
    REF_InitStructure.VREF_Boost = DISABLE;
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                    // 禁用VDrive输出    
    LHL_REF_Init(&REF_InitStructure);
    
    /* 2. 初始化ADC0和ADC1，设置同步，使能DMA */   
    ADC_InitStructure.AINP = ADC0_AINP_AIN0;                        // ADC0输入通道
    ADC_InitStructure.AINM = ADC0_AINM_AVSS;
    ADC_InitStructure.FS = ADC_SPS_50;                              // 输出速率：50SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                         // 内部PGA增益x1
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                      // 双极性数据
    ADC_InitStructure.Mode = ADC_MODE_CONTINUOUS_CONVERSION;        // 连续转换模式
    ADC_InitStructure.Trigger = ADC_TRIGGER_SOFTWARE;               // 软件触发
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       // 内部基准
    ADC_InitStructure.REF_BUFP = ENABLE;                            // 使能基准缓冲
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    ADC_InitStructure.Reference = 2500.0f;
    LHL_ADC_Init(ADC_0, &ADC_InitStructure);
    
    ADC_InitStructure.AINP = ADC1_AINP_AIN1;                        // ADC1输入通道
    ADC_InitStructure.AINM = ADC0_AINM_AVSS;
    LHL_ADC_Init(ADC_1, &ADC_InitStructure);                        // 除通道外，ADC1与ADC0配置完全相同
    
    LHL_ADC_SetSync(ENABLE);
    
    LHL_ADC_DMACmd(ADC_0, ENABLE);                                  // 使能ADC0的DMA功能
    
    /* 3.1 配置DMAUX：DMA通道0的请求源来自ADC0 */
    DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_0;
    DMAMUX_InitStructure.Request_Source = REQUEST_SOURCE_ADC0;
    DMAMUX_InitStructure.Periodic_Trigger = DISABLE;
    DMAMUX_InitStructure.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitStructure); 

    /* 3.2 配置DMA通道0：搬运ADC0和ADC1数据 */
    hDMA0.Channel = DMA_CHANNEL_0;
    hDMA0.Mode = DMA_SCATTER_GATHER_MODE;                                   
    hDMA0.Request = DMA_HARDWARE_REQUEST;
    hDMA0.TCD_Count = TCD_COUNT;                                        // 2个TCD分别用于ADC0和ADC1
    hDMA0.TCD_List = TCD_Quene;                                         // TCD链表
    hDMA0.TCD_Init = DMA_InitStructure;                                 // TCD初始化队列  
    
    DMA_InitStructure[0].Direction = DMA_PERIPH_TO_MEMORY;              // TCD0用于ADC0
    DMA_InitStructure[0].Src_Address = (uint32_t)(&pADC->ADC_DATA_0);
    DMA_InitStructure[0].Dest_Address = (uint32_t)&dADCBuffer.ADC0_Data;// 指向缓存区ADC0
    DMA_InitStructure[0].Data_Width = DMA_DATA_WIDTH_4B;        
    DMA_InitStructure[0].Data_Size = 1;                        
    DMA_InitStructure[0].Repetition = 1;
    DMA_InitStructure[0].Trans_Mode = DMA_CYCLIC_TRANSMISSION;          
    DMA_InitStructure[0].TCD_Address = (int32_t)&TCD_Quene[1];          // 完成后加载TCD1
    DMA_InitStructure[0].Auto_Start = DISABLE;
    DMA_InitStructure[0].INT_Major = DISABLE;
    DMA_InitStructure[0].INT_Half = DISABLE;
    DMA_InitStructure[0].Chaining = TO_DMA_CHANNEL_NONE;                

    DMA_InitStructure[1].Direction = DMA_PERIPH_TO_MEMORY;              // TCD1用于ADC1
    DMA_InitStructure[1].Src_Address = (uint32_t)(&pADC->ADC_DATA_1);
    DMA_InitStructure[1].Dest_Address = (uint32_t)&dADCBuffer.ADC1_Data;// 指向缓存区ADC1
    DMA_InitStructure[1].Data_Width = DMA_DATA_WIDTH_4B;        
    DMA_InitStructure[1].Data_Size = 1;                        
    DMA_InitStructure[1].Repetition = 1;
    DMA_InitStructure[1].Trans_Mode = DMA_CYCLIC_TRANSMISSION;         
    DMA_InitStructure[1].TCD_Address = (int32_t)&TCD_Quene[0];          // 完成后加载TCD0
    DMA_InitStructure[1].Auto_Start = ENABLE;
    DMA_InitStructure[1].INT_Major = ENABLE;                            // 完成后触发DMA0主中断
    DMA_InitStructure[1].INT_Half = DISABLE;
    DMA_InitStructure[1].Chaining = TO_DMA_CHANNEL_NONE;
    
	if (LHL_DMA_Init(&hDMA0) != LHL_OK)                            
    {
        while(1);                                                       // DMA Init Error 
    } 
                 
    NVIC_EnableIRQ(DMA1_CH0_IRQn);                                      // 开启DMA0主中断
    
    /* 4.1 配置DMAUX 请求源UART0 TX，触发DMA通道1 */
    DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_1;                   
    DMAMUX_InitStructure.Request_Source = REQUEST_SOURCE_UART0_TX;      // 触发源UART0 TX
    DMAMUX_InitStructure.Periodic_Trigger = DISABLE;
    DMAMUX_InitStructure.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitStructure);    
    
    /* 4.2 配置DMA1，负责缓存区数据搬运到UART0 TX串口发送 */
    hDMA1.Channel = DMA_CHANNEL_1;                                      // 句柄->DMA1
    hDMA1.Mode = DMA_DIRECT_MODE;                                   
    hDMA1.Request = DMA_HARDWARE_REQUEST;    
    hDMA1.Init.Direction = DMA_MEMORY_TO_PERIPH;                   
    hDMA1.Init.Src_Address = (uint32_t)&dADCBuffer.ADC0_Data;           // 源：缓存区
    hDMA1.Init.Dest_Address = (uint32_t)(&pUART0->RBR_THR_DLL);         // 目的：UART0 TX寄存器
    hDMA1.Init.Data_Width = DMA_DATA_WIDTH_1B;                 
    hDMA1.Init.Data_Size = 1;                          
    hDMA1.Init.Repetition = 8;                                          // ADC0和ADC1共8个原始数据
    hDMA1.Init.Trans_Mode = DMA_SINGLE_TRANSMISSION;                    // 单次模式
    if (LHL_DMA_Init(&hDMA1) != LHL_OK)
    {
        while(1);                                                       // DMA Init Error 
    }                                    
    
    /* 5 显式使能DMA0*/
    LHL_DMA_Start(&hDMA0);
    
    
    /* 6. 选择普通休眠模式 */
    LHL_PWR_SetPowerMode(PWR_MODE_SLEEP);
    
    adcFlag = false;    
    while(1)
    {
        /* 7. 通过按键K1启动或关闭ADC0和ADC1开始同步转换。
         * ADC转换完成后，DMA0负责搬运数据到缓存，完成后触发主中断，显式使能DMA1。
         * DMA1负责搬运缓存数据到UART TX串口发送寄存器。
         * 没有中断触发时，主控执行休眠 */
        LHL_PWR_EnterSleep();       
    }
}

/* 配置时钟树：主频4MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV8;        // PCLK = SYSCLK/8 = 2MHz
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
    UART_InitStructure.UART_BaudRate = 19200;                   // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;    // 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;         // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;          // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}

/*********************************End of File**********************************/
