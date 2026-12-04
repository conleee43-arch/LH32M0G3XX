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

typedef struct {
    uint32_t BufferA[DATA_SIZE];
    uint32_t BufferB[DATA_SIZE];
} ADC_DATA_t;                                   /* 双缓冲要求ADC缓存为转换次数的2倍 */

/* Global Variable -----------------------------------------------------------*/
uint8_t adcFlag;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;
    DMAMUX_InitTypeDef DMAMUX_InitStructure;
    DMA_HandleTypeDef hDMA0;
    ADC_DATA_t adcData;                

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* GPIO：LED输出 */
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x ADC Double Buffering with DMA Demonstration *****\n\n");

    /* 1.1 初始化内部基准 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;                     // 内部基准电压2.5V
    REF_InitStructure.VREF_Boost = DISABLE;
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                    // 禁用VDrive输出    
    LHL_REF_Init(&REF_InitStructure);
    
    /* 1.2 初始化ADC0 */   
    ADC_InitStructure.AINP = ADC0_AINP_AIN0;                        // ADC0输入通道选择
    ADC_InitStructure.AINM = ADC0_AINM_AIN1;
    ADC_InitStructure.FS = ADC_SPS_2P5;                             // 输出速率2.5SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                         // PGA x 1
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                      // 双极性数据
    ADC_InitStructure.Mode = ADC_MODE_CONTINUOUS_CONVERSION;        // 连续转换
    ADC_InitStructure.Trigger = ADC_TRIGGER_SOFTWARE;               // 软件触发
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       // 内部基准
    ADC_InitStructure.REF_BUFP = ENABLE;                            // 使能基准缓冲
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    ADC_InitStructure.Reference = 2500.0f;                          // 参考电压2500mV
    LHL_ADC_Init(ADC_0, &ADC_InitStructure);
     
    /* 1.3 使能ADC0的DMA功能 */      
    LHL_ADC_DMACmd(ADC_0, ENABLE);                                  
    
    /* 2.1 配置DMAUX：DMA通道0的请求源来自ADC0 */
    DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_0;
    DMAMUX_InitStructure.Request_Source = REQUEST_SOURCE_ADC0;
    DMAMUX_InitStructure.Periodic_Trigger = DISABLE;
    DMAMUX_InitStructure.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitStructure); 

    /* 2.2 配置DMA通道0 */
    hDMA0.Channel = DMA_CHANNEL_0;
    hDMA0.Mode = DMA_DIRECT_MODE;                                   // Direct Mode
    hDMA0.Request = DMA_HARDWARE_REQUEST;
    hDMA0.Init.Direction = DMA_PERIPH_TO_MEMORY;                    // 外设->内存
    hDMA0.Init.Src_Address = (uint32_t)(&pADC->ADC_DATA_0);
    hDMA0.Init.Dest_Address = (uint32_t)&adcData;
    hDMA0.Init.Data_Width = DMA_DATA_WIDTH_4B;
    hDMA0.Init.Data_Size = 1;                                      
    hDMA0.Init.Repetition = DATA_SIZE*2;                            // 双缓冲的大循环采样双倍数据
    hDMA0.Init.Trans_Mode = DMA_CYCLIC_TRANSMISSION;                // 循环模式
    
    if (LHL_DMA_Init(&hDMA0) != LHL_OK)                             
    {
        while(1);                                                   // DMA Init Error 
    }     
    
    /* 2.3 使能DMA0中断并启动*/
    LHL_DMA_ITConfig(&hDMA0, DMA_IT_MAJOR | DMA_IT_HALF, ENABLE);   // 双缓冲必须开启半中断和主中断
    NVIC_EnableIRQ(DMA1_CH0_IRQn);
    
    LHL_DMA_Start(&hDMA0);
    
    memset(&adcData, 0, sizeof(adcData));    
    adcFlag = 0;
    while(1)
    {
        /* 3. 通过按键K1触发ADC0开始自动转换，每次ADC0转换完成，触发DMA0搬运数据到adcData
         * 当DMA0搬运ADC0的数据达到10个，则触发半中断，数据此时放在A区；
         * 继续搬运数据达到20个，则触发主中断，数据此时存放在B区；
         * 所有数据搬运完成后自动停止，等待下次按键再次触发。注意PRINTF效率有限，DR较高时会来不及打印*/   
        if (adcFlag > 0) {
            if (adcFlag == 1)
            {
                /* 半中断标志位 */
                printf("\n\nHALF Interrupt! The latest %d ADC data is stored in BufferA:\n", DATA_SIZE);
            }
            else
            {
                /* 主中断标志位 */
                printf("\n\nMAJOR Interrupt! The latest %d ADC data are stored in BufferB:\n", DATA_SIZE);
            }
            for(uint8_t i=0;i<DATA_SIZE;i++)
            {
                /* 打印所有缓存数据 */
                printf("%x, %.3f\t",adcData.BufferA[i], (double)LHL_ADC_GetVoltage(adcData.BufferA[i], &ADC_InitStructure));
                printf("%x, %.3f\n",adcData.BufferB[i], (double)LHL_ADC_GetVoltage(adcData.BufferB[i], &ADC_InitStructure));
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
