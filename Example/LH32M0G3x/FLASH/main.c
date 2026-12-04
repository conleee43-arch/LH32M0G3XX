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
#define PROGRAM_SIZE 5

/* Global Variable -----------------------------------------------------------*/


/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint32_t write_data[PROGRAM_SIZE];
    __RW uint32_t* read_data;
    uint8_t comm_data[PROGRAM_SIZE * 4u];
                                                
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频16MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    
    printf("\n\n***** LH32M0G3x FLASH Erase and Program Demonstration *****\n\n");
    
    /* 通过串口获取上位机发送过来的20个Byte数据，并写入 Flash Page 29 */
    printf("Please input 20 bytes to be written into FLASH:\n");
    if (LHL_UART_Receive(pUART0, comm_data, (PROGRAM_SIZE * 4u), LHL_MAX_TIMEOUT) == LHL_OK)
    {
        /* 1. 擦除指定页面Page29：0x0801_D000~0x0801_DFFF */
        printf("\nErasing page 29...");
        if (LHL_FLASH_Erase(FLASH_PAGE_29, FLASH_PAGE_29, LHL_LNG_TIMEOUT) != LHL_OK)
        {
            while(1);                                           // error handler
        }
        
        for (uint32_t i = 0; i < PROGRAM_SIZE; i++)
        {
            memcpy(&write_data[i], &comm_data[i * 4], 4);       // 复制byte到word
        }
        
        printf("\nProgramming address 0x0801D000...");
        /* 2. 写入指定数据到指定地址Page 29：0x0801_D000 */
        if (LHL_FLASH_Program(FLASH_PAGE_29, write_data, PROGRAM_SIZE, LHL_LNG_TIMEOUT) != LHL_OK)
        {
            while(1);                                           // error handler
        }
        
        /* 3. 从指定地址Page 29：0x0801_D000读取刚才写入的数据 */
        printf("\nReading back:\n");
        for (uint8_t i = 0; i< PROGRAM_SIZE; i++)
        {
            read_data = (__RW uint32_t*)(FLASH_PAGE_29 + (i * 4u));
            printf("%x\t", *read_data);
        }
    }
    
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
