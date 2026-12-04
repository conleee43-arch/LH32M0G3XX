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

/* Public Variable -----------------------------------------------------------*/
uint8_t DAC_Flag;
    
/* Functions -----------------------------------------------------------------*/
int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;
    DAC_InitTypeDef DAC_InitStructure;
    DMAMUX_InitTypeDef DMAMUX_InitStructure;
    DMA_HandleTypeDef hDMA0;                            /* DMA0句柄 */
    DMA_InitTypeDef DMA_InitStructure[TCD_COUNT];       /* 分散聚合模式的多个初始化结构体参数 */
    DMA_DES_N_TypeDef TCD_Quene[TCD_COUNT] __ALIGN(32); /* DMA TCD描述符必须32位对齐*/
    __RW uint32_t ADCBuffer, DACBuffer;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* GPIO：KEY按键和LED输出 */
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();
    printf("\n\n***** LH32M0G3x ADC to DAC with DMA SGA Demonstration *****\n\n");    
    
    /* 1.1 初始化内部基准源 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;                         // 内部基准电压2.5V
    REF_InitStructure.VREF_Boost = DISABLE;
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                               
    LHL_REF_Init(&REF_InitStructure);
    
    /* 1.2 初始化ADC */    
    ADC_InitStructure.AINP = ADC0_AINP_AIN0;                            // AIN0->AVSS
    ADC_InitStructure.AINM = ADC0_AINM_AVSS;
    ADC_InitStructure.FS = ADC_SPS_2P5;                                 // 数据速率2.5SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                         
    ADC_InitStructure.Code = ADC_CODE_UNIPOLAR;                         // 单极性
    ADC_InitStructure.Mode = ADC_MODE_CONTINUOUS_CONVERSION;            // 连续转换
    ADC_InitStructure.Trigger = ADC_TRIGGER_SOFTWARE;                   // 软件触发
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       
    ADC_InitStructure.REF_BUFP = ENABLE;                            
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    LHL_ADC_Init(ADC_0, &ADC_InitStructure);
    
    /* 1.3 使能ADC0的DMA功能 */    
    LHL_ADC_DMACmd(ADC_0, ENABLE);
   
    /* 2. 初始化DAC */    
    DAC_InitStructure.Output_Mode = DAC_OUTPUT;                         
    DAC_InitStructure.DAC_Mode = DAC_VOLTAGE_MODE;                      // DAC电压输出
    DAC_InitStructure.DAC_Voltage_Range = DAC_VOLTAGE_RANGE_2P5V;       // 量程2.5V
    DAC_InitStructure.Trigger = DAC_TRIGGER_SOFTWARE;                   // 软件触发
    DAC_InitStructure.CLoad_Capability = DAC_CLOAD_0_to_25nF;           
    DAC_InitStructure.Filter = DISABLE;                                 
    LHL_DAC_Init(&DAC_InitStructure);   
    
    /* 3.1 配置DMAUX：DMA0的请求源来自ADC0 */
    DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_0;
    DMAMUX_InitStructure.Request_Source = REQUEST_SOURCE_ADC0;
    DMAMUX_InitStructure.Periodic_Trigger = DISABLE;
    DMAMUX_InitStructure.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitStructure); 
    
    /* 3.2 配置DMA0，启用分散-聚合模式：
     * TCD0用于读取ADC0数据，
     * TCD1用于数据移位拷贝和状态，
     * TCD2用于输出DAC数据 */
    hDMA0.Channel = DMA_CHANNEL_0;
    hDMA0.Mode = DMA_SCATTER_GATHER_MODE;                               // 分散聚合模式
    hDMA0.Request = DMA_HARDWARE_REQUEST;                               // 硬件触发
    hDMA0.TCD_Count = TCD_COUNT;                                        // TCD描述符数量
    hDMA0.TCD_List = TCD_Quene;                                         // TCD描述符链表
    hDMA0.TCD_Init = DMA_InitStructure;                                 // TCD初始化队列
    
    DMA_InitStructure[0].Direction = DMA_PERIPH_TO_MEMORY;              // TCD0：ADC外设->ADC缓存
    DMA_InitStructure[0].Src_Address = (uint32_t)(&pADC->ADC_DATA_0);   // ADC数据寄存器
    DMA_InitStructure[0].Dest_Address = (uint32_t)&ADCBuffer;
    DMA_InitStructure[0].Data_Width = DMA_DATA_WIDTH_4B;
    DMA_InitStructure[0].Data_Size = 1;                                 
    DMA_InitStructure[0].Repetition = 1;                                
    DMA_InitStructure[0].Trans_Mode = DMA_CYCLIC_TRANSMISSION;          // 循环模式
    DMA_InitStructure[0].TCD_Address = (int32_t)&TCD_Quene[1];           // 完成后加载TCD1
    DMA_InitStructure[0].Auto_Start = DISABLE;
    DMA_InitStructure[0].INT_Major = DISABLE;
    DMA_InitStructure[0].INT_Half = DISABLE;
    DMA_InitStructure[0].Chaining = TO_DMA_CHANNEL_NONE;
    
    DMA_InitStructure[1].Direction = DMA_MEMORY_TO_MEMORY;              // TCD1：ADC缓存->DAC缓存
    DMA_InitStructure[1].Src_Address = (uint32_t)(&ADCBuffer)+1;        // ADC数据为24b，裁剪中间16b给DAC
    DMA_InitStructure[1].Dest_Address = (uint32_t)&DACBuffer;
    DMA_InitStructure[1].Data_Width = DMA_DATA_WIDTH_1B;                        
    DMA_InitStructure[1].Data_Size = 2;                              
    DMA_InitStructure[1].Repetition = 1;                             
    DMA_InitStructure[1].Trans_Mode = DMA_CYCLIC_TRANSMISSION;       
    DMA_InitStructure[1].TCD_Address = (int32_t)&TCD_Quene[2];          // 完成后加载TCD2
    DMA_InitStructure[1].Auto_Start = ENABLE;                           // TCD1加载后自启动
    DMA_InitStructure[1].INT_Major = DISABLE;
    DMA_InitStructure[1].INT_Half = DISABLE;    
    DMA_InitStructure[1].Chaining = TO_DMA_CHANNEL_NONE;
    
    DMA_InitStructure[2].Direction = DMA_MEMORY_TO_PERIPH;              // TCD3：DAC缓存->DAC外设
    DMA_InitStructure[2].Src_Address = (uint32_t)&DACBuffer;            
    DMA_InitStructure[2].Dest_Address = (uint32_t)(&pDAC->DATA);        // DAC数据寄存器
    DMA_InitStructure[2].Data_Width = DMA_DATA_WIDTH_4B;         
    DMA_InitStructure[2].Data_Size = 1;                                     
    DMA_InitStructure[2].Repetition = 1;                         
    DMA_InitStructure[2].Trans_Mode = DMA_CYCLIC_TRANSMISSION;        
    DMA_InitStructure[2].TCD_Address = (int32_t)&TCD_Quene[0];          // 完成后回到TCD0
    DMA_InitStructure[2].Auto_Start = ENABLE;                           // TCD2加载后自启动
    DMA_InitStructure[2].INT_Major = ENABLE;                            // TCD2完成后触发主中断
    DMA_InitStructure[2].INT_Half = DISABLE;    
    DMA_InitStructure[2].Chaining = TO_DMA_CHANNEL_NONE;
    
    if (LHL_DMA_Init(&hDMA0) != LHL_OK)                                 // 初始化TCD队列
    {
        while(1);                                                       // DMA Init Error 
    }  
    
    /* 3.3 使能DMA0 NVIC中断 */
    NVIC_EnableIRQ(DMA1_CH0_IRQn);                                      // DMA0中断源已在TCD描述符中处理
    
    /* 3.4 启动DMA0*/
    LHL_DMA_Start(&hDMA0);
    
    /* 4.DAC输出要求高16位必须写入0x6E94，DMA仅移位低16位输出数据 */
    DACBuffer = 0x6E940000;
    LHL_DAC_Start();
    
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);
    DAC_Flag = 0;
    while(1)
    {
        /* 5. 在LH32M0G31x开发板上短接：JP18 P2-3，JP16 P2-3，JP14 P1-2，JP15 P2-3。
        * 信号源接入AIN0，示波器接入JP25 P2。
        * 按下K1，更改信号源电压，JP25输出电压同步随之变化 */
        if (DAC_Flag >0)
        {
            printf("ADC_CODE:%x\tDAC_CODE:%x\n", ADCBuffer, DACBuffer);
            DAC_Flag = 0;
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
    
    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);             // 亮LED灯   
}

/*********************************End of File**********************************/
