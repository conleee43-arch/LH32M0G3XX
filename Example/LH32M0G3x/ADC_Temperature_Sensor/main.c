/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private define ------------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;
    uint32_t adc_result;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* GPIO：LED输出 */
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x Internal Temperature Sensor Demonstration *****\n\n");    
   
    /* 1. 初始化内部基准源 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;                                 // 选择内部基准电压2.5V
    REF_InitStructure.VREF_Boost = DISABLE;                         
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                    
    LHL_REF_Init(&REF_InitStructure);
    
    /* 2. 开启内部温度传感器 */ 
    LHL_ADC_SetTempSensor(ENABLE);    
    
    /* 3. 初始化ADC */    
    ADC_InitStructure.AINP = ADC1_AINP_TEMPP;                                   // 内部温度传感器必须使用ADC1输入通道
    ADC_InitStructure.AINM = ADC1_AINM_TEMPN;
    ADC_InitStructure.FS = ADC_SPS_2P5;                                         // ADC输出速率：2.5SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                                     // 必须设置PGAx1
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                                  // 必须设置双极性数据
    ADC_InitStructure.Mode = ADC_MODE_CONTINUOUS_CONVERSION;        
    ADC_InitStructure.Trigger = ADC_TRIGGER_SOFTWARE;               
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       
    ADC_InitStructure.REF_BUFP = ENABLE;                            
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    ADC_InitStructure.Reference = 2500.0f;                                      // 必须与实际基准电压一致，单位mV
    LHL_ADC_Init(ADC_1, &ADC_InitStructure);
    
    /* 3. 启动ADC转换 */ 
    LHL_ADC_Start(ADC_1);
    
    while(1)
    {   
        /* 4. 使用查询方式判断ADC是否转换完成 */
        if (LHL_ADC_PollForConversion(ADC_1, LHL_MAX_TIMEOUT) != LHL_OK)
        {
            while(1);                                                           // if polling time out error
        }
        
        /* 5. 读取ADC转换结果并打印温度值 */
        adc_result = LHL_ADC_GetData(ADC_1);
                
        printf("RAW 0x%x: %.2fC\n", adc_result, (double)LHL_ADC_GetTemperature(adc_result, &ADC_InitStructure));
    }
}

/* 配置时钟树 */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2;                 // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV4;                        // PCLK = SYSCLK/4 = 4MHz
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;                         // PCLK1 = HCLK
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;                         // PCKL2 = HCLK
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1);                                                               // Error Handler
    }
}

/* GPIO: 配置LED作为输出 */    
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
    
    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);                                     // 亮LED灯   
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
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;                             // AFIO设置
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                                 // P0.1 -> SIN0(UART_RX)
    
    GPIO_InitStructure.Pin = GPIO_PIN_2;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;                            // AFIO设置
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                                 // P0.2 -> SOUT0(UART_TX)

    /* 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;                                  // 最高波特率需小于时钟频率/16
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;                    // 数字位数：8
    UART_InitStructure.UART_StopBits = UART_StopBits_1;                         // 停止位数：1
    UART_InitStructure.UART_Parity = UART_Parity_None;                          // 校验位：无
     LHL_UART_Init(pUART0, &UART_InitStructure);
}

/*********************************End of File**********************************/
