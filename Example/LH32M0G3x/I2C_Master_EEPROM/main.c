/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/
 
/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Global --------------------------------------------------------------------*/

/* Private define ------------------------------------------------------------*/
#define EEPROM_ID           (0xA0)
#define EEPROM_ADDRESS      (0x00)
#define DATA_SIZE           (10)

/* Prototype declaration -----------------------------------------------------*/
void SystemClock_Config(void);
void UART_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    I2C_HandleTypeDef hI2C;

    uint8_t I2C_ReadData[DATA_SIZE], I2C_WriteData[DATA_SIZE];
        
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();
    /* 复位GPIO和I2C */
    LHL_GPIO_DeInit();
    LHL_I2C_DeInit();                                           
    /* 配置时钟树：主频4MHz */
	SystemClock_Config(); 
	/* 配置串口0：位数8/1/0，波特率115200bps */        
	UART_Config();	    
    printf("\n\n***** LH32M0G3x I2C EEPROM Read and Write Demonstration *****\n");
    
    /* 1. 设置 I2C GPIO复用端口 */    
    GPIO_InitStructure.Pin = GPIO_PIN_0;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_OD;              // I2C SCL开漏输出
    GPIO_InitStructure.Current = GPIO_CURRENT_8mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO2_0_AF_SCL;              // AFIO设置
    LHL_GPIO_Init(pGPIO2, &GPIO_InitStructure);                 // P2.0 -> SCL
    
    GPIO_InitStructure.Pin = GPIO_PIN_4;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_OD;              // I2C SDA开漏输出
    GPIO_InitStructure.Current = GPIO_CURRENT_8mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO1_4_AF_SDA;              // AFIO设置
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);                 // P1.4 -> SDA
	 
    /* 2. 配置 I2C 外设 */
    
    hI2C.Mode = I2C_MODE_MASTER_TRANSMITTER;                    // 主机发送器模式
    hI2C.Size = DATA_SIZE;                                      // 数据数量
    hI2C.Count = 0;                                             // 已发数据数量
    hI2C.Status = I2C_STATE_IDLE;                               // 起始空闲状态
    hI2C.RxData = I2C_ReadData;                                  // 接收缓存
    hI2C.TxData = I2C_WriteData;                                  // 发送缓存
    hI2C.Init.Speed = I2C_STANDARD_SPEED;                       // 100KHz Standard I2C Speed
    hI2C.Init.Address = 0x01;                                   // 主机模式下从机地址；从机模式下自身地址
    hI2C.Init.ACK = I2C_ACK_ENABLE;                             // 自动ACK
    hI2C.Init.AddressMode = I2C_ADDRESSMODE_7BIT;               // 7位地址
    LHL_I2C_Init(&hI2C);
    
    /* 3. 通过串口获取上位机发送过来的10个数据，并写入 EEPROM Address 0x00 */
    printf("Please input 10 characters to be written into EEPROM:\n");
    if (LHL_UART_Receive(pUART0, I2C_WriteData, DATA_SIZE, LHL_MAX_TIMEOUT) == LHL_OK)
    {
        printf("\nWriting...");
        for (uint8_t i = 0; i< DATA_SIZE; i++)
        {
            LHL_I2C_Write(&I2C_WriteData[i], EEPROM_ID, EEPROM_ADDRESS + i, LHL_NRM_TIMEOUT);
            LHL_Delay_uS(5000);                             // EEPROM单字节写入至少延时5mS
        }
        printf(" Done!\n");
    }
    
    /* 4. 从 EEPROM Address 0x00 回读10个刚刚写入的数据 */
    printf("Reading back from EEPROM address 0x00:\n");
    for (uint8_t i = 0; i < DATA_SIZE; i++)
    {
        LHL_I2C_Read(&I2C_ReadData[i], EEPROM_ID, EEPROM_ADDRESS + i, LHL_NRM_TIMEOUT);
        printf("%x\t", I2C_ReadData[i]);
    }    
 
    while(1);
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
