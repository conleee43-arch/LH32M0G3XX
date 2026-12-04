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
void UART_Config(void);
void SystemClock_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    EXTI_InitTypeDef EXTI_InitStructure;    
    RCC_ResetSourceTypeDef reset;
    uint32_t loop_cnt;
    
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();    
    /* 配置串口0：位数8/1/0，波特率115200bps */
    UART_Config();
    
    /* 1. 获取复位源 */
    reset = LHL_RCC_GetResetSource();
    
    /* 2. 遍历所有复位源并打印 */
    printf("\n\n========== System Reset Source Demonstration ==========\n");    
    if(reset.PORReset == SET)
        printf("[ POWER ] Power-on Reset occurred!\n");    
    if(reset.PINReset == SET)
        printf("[ PIN   ] NRST Pin Reset occurred!\n");    
    if(reset.SFTReset == SET)
        printf("[ SOFT  ] Software Reset occurred!\n");    
    if(reset.IWDGReset == SET)
        printf("[ IWDG  ] Independent Watchdog Reset occurred!\n");    
    printf("=======================================================\n");
    
    /* 3. 配置按键K2，按下则触发系统软件复位 */   
    GPIO_InitStructure.Pin = GPIO_PIN_3;                
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;         
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);         // 初始化P0.3为KEY2输入    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);           // 设置P0.3为EXTI3   

    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;      
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  // 下降沿触发
	EXTI_InitStructure.LineCmd = ENABLE;                
	LHL_EXTI_Init(&EXTI_InitStructure);                 // 设置EXTI3
    NVIC_EnableIRQ(EXTI2_3_IRQn);                       // 开启NVIC中断
        
    /* 4. 配置IWDG，触发看门狗复位功能 */    
	LHL_IWDG_Stop();                                    // WDG上电后默认是运行状态，时钟源32K LSI，复位周期约20秒    
    LHL_IWDG_Unlock();                                  // 写入WDG必须先解锁，注意WDG一旦重装载过就自动写保护    
    LHL_IWDG_SetPrescaler(IWDG_Prescaler_32, LHL_NRM_TIMEOUT);  // LSI 32分频大概为1KHz（默认256分频）
    LHL_IWDG_SetReload(4000, LHL_NRM_TIMEOUT);          // Raload寄存器12bit，最大值0xFFF（默认0x9C0）   
	LHL_IWDG_Start();                                   // 自动装载并开始运行，复位时间约4000/1KHz=4S
    
    loop_cnt=0;
	while(1)
	{
        /* 5. 喂狗2次，第3次之后停止喂狗。在此期间若无NRST复位或KEY2按键操作，则等待IWDG复位 */
        if (loop_cnt < 2)
        {
            LHL_IWDG_Reload();                          // Kick IWDG
			printf("[ Counter: %d ] Reload watchdog, keep going!\n", loop_cnt++);
		}
        else if (loop_cnt == 2)
        {
            printf("[ Counter: %d ] Time is up, mcu will reset by watchdog soon.", loop_cnt++);
		}
        else
        {
            printf(".");                                // Nothing to do

        }        
        LHL_Delay_uS(1000000); 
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
