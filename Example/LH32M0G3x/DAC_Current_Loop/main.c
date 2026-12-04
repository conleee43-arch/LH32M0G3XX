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

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    DAC_InitTypeDef DAC_InitStructure;
    uint16_t dac_code;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();  
    /* 开启Systick */
    LHL_SysTick_Init(LHL_TICK_PRIO_LOWEST);    
   
    /* 1. 初始化DAC */    
    DAC_InitStructure.Output_Mode = DAC_OUTPUT;                         // DAC输出
    DAC_InitStructure.DAC_Mode = DAC_CURRENT_MODE;                      // DAC电流输出模式
    DAC_InitStructure.DAC_Voltage_Range = DAC_VOLTAGE_RANGE_5V;         // Ignore
    DAC_InitStructure.CLoad_Capability = DAC_CLOAD_0_to_100pF;          // Ignore
    DAC_InitStructure.Filter = DISABLE;                                 // 禁用外部Hart功能
    DAC_InitStructure.Trigger = DAC_TRIGGER_SOFTWARE;                   // 软件触发
    DAC_InitStructure.LoopN_Div = DISABLE;                              // 禁用LoopN分压电阻
    DAC_InitStructure.PWM_Drive_Strength = DAC_DRV_STR_WEAKEST;         // Ignore，PWM数字模式时的驱动强度控制
    
    LHL_DAC_Init(&DAC_InitStructure);
    
    /* 2. 启动DAC */  
    LHL_DAC_Start();
    
    printf("\n\n***** LH32M0G3x DAC Current Loop Demonstration *****\n\n");
    
    dac_code = 0;
    while(1)
    {
        /* 3. 在LH32M0G314开发板上，本例使用3线制模式，MCU由USB供电，LOOP环路由外置9V电源供电。
        * 跳线短接：JP23 P1-2，JP18 P1-2，JP24 P2-3，JP15 P1-2，JP19 P1-2，JP8 P1-2，。
        * 外置9V电源由J8 P1（LOOP+）和P2（LOOP-）接入，供电回路可串入万用表。
        * 循环更改DAC CODE之后，环路电流从0mA上升到24mA，然后回到0mA后再次循环 */
        LHL_DAC_SetData(dac_code++);
        LHL_Delay(1);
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
