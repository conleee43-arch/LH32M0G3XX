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
static void ADC_RawToBinString(uint32_t val, char *buf);

/* Functions -----------------------------------------------------------------*/
/* 将24位ADC数值转为二进制字符串 */
static void ADC_RawToBinString(uint32_t val, char *buf)
{
    uint32_t raw24 = val & 0xFFFFFF;
    int idx = 0;
    
    buf[idx++] = '0';
    buf[idx++] = 'b';
    for (int i = 23; i >= 0; i--)
    {
        buf[idx++] = (raw24 & (1UL << i)) ? '1' : '0';
        if (i % 4 == 0 && i != 0)
        {
            buf[idx++] = '_';                                                   // 每4位用下划线分隔，方便阅读
        }
    }
    buf[idx] = '\0';
}

int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;
    uint32_t adc_result;
    char bin_str[36];

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* GPIO：LED输出 */
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x ADC Single Channel Polling Demonstration *****\n\n");    
   
    /* 1. 初始化内部基准源 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P048V;                               // 内部基准电压2.048V
    REF_InitStructure.VREF_Boost = DISABLE;                         
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                                // 禁用VDrive输出
    LHL_REF_Init(&REF_InitStructure);
    
    /* 2. 初始化ADC */    
    ADC_InitStructure.AINP = ADC0_AINP_AIN0;                                    // 输入通道选择单端AIN0对地
    ADC_InitStructure.AINM = ADC0_AINM_AIN1;
    ADC_InitStructure.FS = ADC_SPS_977;                                         // ADC输出速率：122SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_128;                                   // 内部PGA增益x128
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                                  // 双极性数据
    ADC_InitStructure.Mode = ADC_MODE_CONTINUOUS_CONVERSION;                    // 连续转换模式
    ADC_InitStructure.Trigger = ADC_TRIGGER_SOFTWARE;                           // 软件触发
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;                   // 内部基准
    ADC_InitStructure.REF_BUFP = ENABLE;                                        // 使能基准缓冲
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = ENABLE;                                   // 使能基准源采样电容预充电(REF_BUF_PREQ_ENABLE)
    ADC_InitStructure.Reference = 2048.0f;                                      // 基准电压2048mV
    LHL_ADC_Init(ADC_0, &ADC_InitStructure);
    
    /* 3. 启动ADC转换 */    
    LHL_ADC_Start(ADC_0);
    
    while(1)
    {   
        /* 4. 使用查询方式判断ADC是否转换完成 */
        if (LHL_ADC_PollForConversion(ADC_0, LHL_MAX_TIMEOUT) != LHL_OK)
        {
            while(1);                                                           // if time out error
        }
        
        /* 5. 读取ADC转换结果 */
        adc_result = LHL_ADC_GetData(ADC_0);
        ADC_RawToBinString(adc_result, bin_str);
        
        printf("RAW %s, %fmV\n", bin_str, (double)LHL_ADC_GetVoltage(adc_result, &ADC_InitStructure));
    }
}

/* 配置时钟树 */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV1;                 // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV1;                        // PCLK = SYSCLK/4 = 4MHz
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
