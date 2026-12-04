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

/* Global Variable -----------------------------------------------------------*/
uint32_t adc_result0[MAX_ADC_COUNT], adc_result1[MAX_ADC_COUNT];
uint32_t adc_counter0, adc_counter1;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();
    printf("\n\n***** LH32M0G3x ADC Dual Channel Independent Interrupt Demonstration *****\n\n");
   
    /* 1. 初始化内部基准源 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;                     // 内部基准电压2.5V
    REF_InitStructure.VREF_Boost = DISABLE;                         
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                    // 禁用VDrive输出
    LHL_REF_Init(&REF_InitStructure);
    
    /* 2. 初始化ADC0和ADC1 */   
    ADC_InitStructure.AINP = ADC0_AINP_AIN0;                        // ADC0输入通道选择
    ADC_InitStructure.AINM = ADC0_AINM_AIN1;
    ADC_InitStructure.FS = ADC_SPS_5;                               // ADC输出速率：5SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                         // 内部PGA增益x1
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                      // 双极性数据
    ADC_InitStructure.Mode = ADC_MODE_CONTINUOUS_CONVERSION;        // 连续转换模式
    ADC_InitStructure.Trigger = ADC_TRIGGER_SOFTWARE;               // 软件触发
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       // 内部基准
    ADC_InitStructure.REF_BUFP = ENABLE;                            // 使能基准缓冲
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    ADC_InitStructure.Reference = 2500.0f;                          // 基准电压2500mV
    LHL_ADC_Init(ADC_0, &ADC_InitStructure);
    
    ADC_InitStructure.AINP = ADC0_AINP_AIN2;                        // ADC1输入通道
    ADC_InitStructure.AINM = ADC0_AINM_AIN3;
    ADC_InitStructure.FS = ADC_SPS_2P5;                             // ADC输出速率：2.5SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                         
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                      
    ADC_InitStructure.Mode = ADC_MODE_CONTINUOUS_CONVERSION;        
    ADC_InitStructure.Trigger = ADC_TRIGGER_SOFTWARE;               
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       
    ADC_InitStructure.REF_BUFP = ENABLE;                            
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    ADC_InitStructure.Reference = 2500.0f;                          
    LHL_ADC_Init(ADC_1, &ADC_InitStructure);
    
     /* 3. 开启ADC0和ADC1的数据中断 */ 
    LHL_ADC_ITConfig(ADC_0, ADC_IT_RDY, ENABLE);    
    NVIC_EnableIRQ(ADC0_IRQn);
    
    LHL_ADC_ITConfig(ADC_1, ADC_IT_RDY, ENABLE);
    NVIC_EnableIRQ(ADC1_IRQn);
    
    /* 4. 启动ADC转换 */  
    LHL_ADC_Start(ADC_0);
    LHL_ADC_Start(ADC_1);
    
    adc_counter0 = 0;
    adc_counter1 = 0; 
    while(1)
    {   
        /* 5. 中断中分别处理ADC0和ADC1的数据读取 */
        if (adc_counter0 >= MAX_ADC_COUNT)
        {
            // ADC0采样10个数据后依次打印
            for (uint32_t i=0; i<MAX_ADC_COUNT; i++)
            {
                printf("ADC0: D%d, %x, %f\n", i, adc_result0[i], (double)LHL_ADC_GetVoltage(adc_result0[i],  &ADC_InitStructure));
            }
            adc_counter0 = 0;
        }
        
        if (adc_counter1 >= MAX_ADC_COUNT)
        {
            // ADC1采样10个数据后依次打印
            for (uint32_t i=0; i<MAX_ADC_COUNT; i++)
            {
                printf("ADC1: D%d, %x, %f\n", i, adc_result1[i], (double)LHL_ADC_GetVoltage(adc_result1[i],  &ADC_InitStructure));
            }            
            adc_counter1 = 0;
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

/*********************************End of File**********************************/
