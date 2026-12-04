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
void UART_Config(void);

/* Private Define ------------------------------------------------------------*/
#define CRC_SIZE 10

/* Global Variable -----------------------------------------------------------*/

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint32_t crc_data[CRC_SIZE]= {0x8D3F2A1B, 0x4C7E9A2D, 0xF12B8C3E, 0xA5D6E7F1, 0x3B9C4F2A,
                                  0x7E1D8F3B, 0x9A2B3C4D, 0xC5D6E7F8, 0x2B9C4F1A,0x6E1D8F2D};
    uint32_t crc32_result;
    uint8_t crc8_result;
                                                
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频16MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config();    
    printf("\n\n***** LH32M0G3x CRC Demonstration *****\n\n");
    
    /* 1. 计算CRC32校验和 */
    crc32_result = LHL_CRC32_Calculate(crc_data, CRC_SIZE);
    crc8_result = LHL_CRC8_Calculate((uint8_t *)crc_data, 4);
    
    /* 2. 输出结果到上位机以供验证 */
    printf("CRC Data: ");
    for(uint8_t i = 0; i < CRC_SIZE; i++)
    {
        printf("%08X ", crc_data[i]);
    }
    printf("\nCRC32 Result: %08X\n", crc32_result);
    printf("\nCRC8 Result: %02X\n", crc8_result);
    
    while(1);
}

/* 配置时钟树：主频16MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV1;        // PCLK = SYSCLK/1 = 16MHz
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
