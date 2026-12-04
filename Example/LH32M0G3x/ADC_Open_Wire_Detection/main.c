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

/* Public define -------------------------------------------------------------*/

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    REF_InitTypeDef REF_InitStructure;
    ADC_InitTypeDef ADC_InitStructure;
    uint32_t uADCData, uADCIndex;
    float fADCData;
    FlagStatus bADCError;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* KEY1按键中断，LED输出 */
    GPIO_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x ADC Open Wire Detection Demonstration *****\n\n");
    
    LHL_ADC_DeInit(ADC_0);                                          // 复位ADC外设
    
    /* 1. 初始化内部基准源 */    
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;                     // 内部基准电压2.5V
    REF_InitStructure.VREF_Boost = DISABLE;                         
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;                    // 禁用VDrive输出
    LHL_REF_Init(&REF_InitStructure);
    
    /* 2. 初始化ADC0 */    
    ADC_InitStructure.AINP = ADC0_AINP_AIN0;                        // 输入通道选择
    ADC_InitStructure.AINM = ADC0_AINM_AIN1;
    ADC_InitStructure.FS = ADC_SPS_2P5;                             // ADC输出速率：2.5SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                         // 内部PGA增益 x1
    ADC_InitStructure.Code = ADC_CODE_UNIPOLAR;                     // 单极性数据
    ADC_InitStructure.Mode = ADC_MODE_CONTINUOUS_CONVERSION;        // 单次转换
    ADC_InitStructure.Trigger = ADC_TRIGGER_SOFTWARE;               // 软件触发
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;       // 内部基准
    ADC_InitStructure.REF_BUFP = ENABLE;                            // 使能基准缓冲
    ADC_InitStructure.REF_BUFM = ENABLE;
    ADC_InitStructure.REF_Precharge = DISABLE;
    ADC_InitStructure.Reference = 2500.0f;                          // 基准电压2500mV
    LHL_ADC_Init(ADC_0, &ADC_InitStructure);
    
    /* 3. 启动ADC0 */ 
    LHL_ADC_Start(ADC_0);
    
    uADCIndex = 0;
    bBurnoutCurrent = false;
    while(1)
    {   
        /* 5. LH32M0G开发板硬件设置：输入信号接入AIN1-AIN0之间。
         * 每次按下K1，ADC0开路检测电流输出，再次按下K1，开路检测电流关闭。
         * 主程序内使用查询方式判断ADC是否转换完成。 */
        if (LHL_ADC_PollForConversion(ADC_0, LHL_MAX_TIMEOUT) == LHL_OK)
        {
            uADCData = LHL_ADC_GetData(ADC_0);
            fADCData = LHL_ADC_GetVoltage(uADCData, &ADC_InitStructure);
            bADCError = LHL_ADC_GetError(ADC0_ERROR_PGA_OV);        
            
            /* 5.1 如果ADC结果接近满量程或0电平且PGA溢出错误位置位，则判定传感器信号输入端断线 */
            if (bADCError && ((fADCData > (0.98f * ADC_InitStructure.Reference)) || (fADCData < (0.02f * ADC_InitStructure.Reference))))
            {
                printf("Open Wire Detected! %x\n", pADC->ERROR_STATUS);
            }
            else
            {
                printf("T%d: %x, %f, %x\n", uADCIndex++, uADCData, (double)fADCData, pADC->ERROR_STATUS);
            }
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
    
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);               // LED关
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
