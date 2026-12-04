/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0g3x_lhl_config.h"

/* Private Declaration -------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);

/* Private Define ------------------------------------------------------------*/

/* Global Variable -----------------------------------------------------------*/
uint32_t adc0_result, adc1_result;
uint32_t adc0_counter, adc1_counter;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;
    LPTIM_InitTypeDef LPTIM_InitStructure;    
    XLINK_InitTypeDef XLINK_InitStructure;    
    GPIO_InitTypeDef GPIO_InitStructure;
    uint32_t tick;
    
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x ADC Dual Hardware Trigger Demonstration *****\n\n");

    /* 1. 初始化内部基准源 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;                     // 内部基准电压2.5V
    REF_InitStructure.VREF_Boost = DISABLE;                         
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                    // 禁用VDrive输出
    LHL_REF_Init(&REF_InitStructure);
    
    /* 2. 初始化ADC0和ADC1 */    
    ADC_InitStructure.AINP = ADC0_AINP_AIN0;                        // ADC0输入通道选择
    ADC_InitStructure.AINM = ADC0_AINM_AIN1;
    ADC_InitStructure.FS = ADC_SPS_50;                              // ADC输出速率：50SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                         // 内部PGA增益x1
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                      // 双极性数据
    ADC_InitStructure.Mode = ADC_MODE_SINGLE_CONVERSION;            // 单次转换
    ADC_InitStructure.Trigger = ADC_TRIGGER_HARDWARE;               // 硬件触发
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       // 内部基准
    ADC_InitStructure.REF_BUFP = ENABLE;                            // 使能基准缓冲
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    ADC_InitStructure.Reference = 2500.0f;                          // 基准电压2500mV
    LHL_ADC_Init(ADC_0, &ADC_InitStructure);
    
    ADC_InitStructure.AINP = ADC0_AINP_AIN2;                        // ADC1输入通道选择
    ADC_InitStructure.AINM = ADC0_AINM_AIN3;
    LHL_ADC_Init(ADC_1, &ADC_InitStructure);                        // 复用ADC0设置
    
     /* 3. 开启ADC0和ADC1的数据中断 */ 
    LHL_ADC_ITConfig(ADC_0, ADC_IT_RDY, ENABLE);    
    NVIC_EnableIRQ(ADC0_IRQn);
    NVIC_SetPriority(ADC0_IRQn, 1);
    
    LHL_ADC_ITConfig(ADC_1, ADC_IT_RDY, ENABLE);
    NVIC_EnableIRQ(ADC1_IRQn);
    NVIC_SetPriority(ADC1_IRQn, 0);
    
    /* 4. 配置LPTIM0为ADC0硬件触发源 */
    /* 4.1 初始化LPTIM0 */
    LPTIM_InitStructure.Mode = LPTIM_MODE_TIMER_COUNTER;            // 定时器模式
    LPTIM_InitStructure.Clock = LPTIM_CLOCKSOURCE_HCLK;             // LPTIM0时钟源HCLK
    LPTIM_InitStructure.Prescaler = LPTIM_PRESCALER_DIV256;         // 预分频系数256，Clock=4M/256=15625Hz
    LPTIM_InitStructure.FreeRunning = DISABLE;                      // 禁用自由运行模式    
    LHL_LPTIM_Init(pLPTIM1, &LPTIM_InitStructure);                  // 配置LPTIM0
    
    /* 4.2 配置Cross Link，连接LPTIM0与ADC0 */
    XLINK_InitStructure.XLink_0_Input = XLINK0_INPUT_LPTIM0_INT;      
    XLINK_InitStructure.XLink_0_Output = XLINK0_OUTPUT_ADC0_TRIG;
    LHL_XLINK_Init(&XLINK_InitStructure);
    
    /* 4.3 启动LPTIM0，每个定时周期自动触发ADC0进行单次转换 */
    LHL_LPTIM_Start(pLPTIM1, 15624);                                // LPTIMER0周期=(Period+1)/Clock=15625/15625= 1S
    
    /* 5. 配置P0.3(按键K1) 为ADC1硬件触发源 */ 
    /* 5.1 初始化P0.3 AFIO设置 */
    GPIO_InitStructure.Pin = GPIO_PIN_3;                            // P0.3->KEY_1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = ENABLE;                  
    GPIO_InitStructure.Alternate = GPIO0_3_AF_XB_IN3;               // AF为Cross Link XB_IN3
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure); 
    
    /* 5.2 配置Cross Link，连接XB_IN3与ADC1 */
    XLINK_InitStructure.XLink_0_Input = XLINK0_INPUT_LU_OUT0;  
    XLINK_InitStructure.XLink_0_Output = XLINK0_OUTPUT_ADC1_TRIG;
    LHL_XLINK_Init(&XLINK_InitStructure);

    /* 5.3 GPIO无需启动，对按键电平取反，用上升沿触发ADC1进行单次转换 */
    LHL_XLINK_InvertSingal(XLINK1_INPUT_XB_IN3, XLINK1_OUTPUT_LU_OUT0);     
    
    adc0_counter = 0;
    adc1_counter = 0;
    tick = 0;    
    while(1)
    {   
        /* 6. 中断中处理ADC0和ADC1的数据读取，主循环内有新数据即打印。
         * ADC0由LPTIM0每1秒触发一次转换；
         * ADC1由按键K1每次按动触发一次转换。 */
        if (adc0_counter > 0)
        {
            printf("ADC0: D%d, %x, %f\n", tick++, adc0_result, (double)LHL_ADC_GetVoltage(adc0_result, &ADC_InitStructure));
            adc0_counter = 0;
        }
        if (adc1_counter > 0)
        {
            printf("\t\t\t\tADC1: D%d, %x, %f\n", tick++, adc1_result, (double)LHL_ADC_GetVoltage(adc1_result, &ADC_InitStructure));
            adc1_counter = 0;
        }
    }
}

/* 配置时钟树 */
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
