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
I2C_HandleTypeDef hI2C;

/* Private -------------------------------------------------------------------*/

/* Prototype -----------------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    uint8_t I2C_RX_Data[8]={0x00}, I2C_TX_Data[8] = {0xAC,0x33,0x00};
    uint32_t AHT30_RH, AHT30_T;
        
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();  
    /* 配置时钟树：主频8MHz */
	SystemClock_Config();
    /* GPIO：LED和KEY */
    GPIO_Config(); 
	/* 配置串口0：位数8/1/0，波特率115200bps */        
	UART_Config();	    
    printf("\n\n***** LH32M0G3x I2C Master Sensor Demonstration *****\n");
    
    /***************************************************************************
    *   LH32M0G3x I2C 主机读取温湿度传感器例程                                              
    *   主机（LH32M0G314 V2.0开发板）<-----I2C---->从机（AHT30传感器）  
    *   主机使用P2.0（SCL）和P1.4（SDA）
    *   主机配置：主频8MHz，优化等级o1，时钟延展开启，最高中断优先级
    ***************************************************************************/
    
    /* 1. 设置 I2C GPIO复用端口 */    
    GPIO_InitStructure.Pin = GPIO_PIN_0;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_OD;              // I2C SCL开漏输出
    GPIO_InitStructure.Current = GPIO_CURRENT_8mA;
    GPIO_InitStructure.Pull = GPIO_PULLUP;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO2_0_AF_SCL;          
    LHL_GPIO_Init(pGPIO2, &GPIO_InitStructure);                 // P2.0 -> SCL
    
    GPIO_InitStructure.Pin = GPIO_PIN_4;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_OD;              // I2C SDA开漏输出
    GPIO_InitStructure.Current = GPIO_CURRENT_8mA;
    GPIO_InitStructure.Pull = GPIO_PULLUP;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO1_4_AF_SDA;          
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);                 // P1.4 -> SDA
	 
    /* 2. 配置 I2C 外设 */
    LHL_I2C_DeInit();                                           /* 复位I2C外设 */
    
    hI2C.Mode = I2C_MODE_MASTER_TRANSMITTER;                    // 主机发送器模式
    hI2C.Size = 3;                                              // 数据数量
    hI2C.Count = 0;                                             // 已发数据数量
    hI2C.Status = I2C_STATE_IDLE;                               // 起始空闲状态
    hI2C.RxData = I2C_RX_Data;                                  // 接收缓存
    hI2C.TxData = I2C_TX_Data;                                  // 发送缓存
    hI2C.Init.Speed = I2C_STANDARD_SPEED;                       // 100KHz Standard I2C Speed
    hI2C.Init.Address = I2C_SLAVE_ADDRESS;                      // 主机模式下从机地址；从机模式下自身地址
    hI2C.Init.ACK = I2C_ACK_ENABLE;                             // 自动ACK
    hI2C.Init.AddressMode = I2C_ADDRESSMODE_7BIT;               // 7位地址
    LHL_I2C_Init(&hI2C);    
    
    /* 3. I2C 时钟延展功能 */
    LHL_I2C_StretchClockCmd(ENABLE);                            /* 时钟延展默认开启，此处再次显式使能 */

    /* 4. 开启 I2C 中断 */
    LHL_I2C_ITConfig(I2C_IT_EVT|I2C_IT_BUF|I2C_IT_ERR, ENABLE);
    NVIC_SetPriority(I2C1_EV_IRQn,0);                           /* NVIC最高优先级是0 */
    NVIC_EnableIRQ(I2C1_EV_IRQn);
    
    /***************************************************************************
    *   每次按下按键K1，主机首先设为主发送器发出命令字节（0xAC, 0x33, 0x00）
    *   然后延时80mS（AHT30测量时间），切换到主接收器接收数据，共7个Byte
    *   I2C由中断子程序处理
    ***************************************************************************/
    while(1)
    {
        switch(hI2C.Status)
        {
            case I2C_STATE_TRANSMITTED:
                /* 一阶段命令发送 */            
                LHL_Delay_uS(100000);                           // AHT30测量需要等待80mS            
                hI2C.Mode = I2C_MODE_MASTER_RECEIVER;           // 从主发送器转到主接收器 
                hI2C.Size = 7;                                  // AHT30数据共7个Byte
                hI2C.Count = 0;
                hI2C.Status = I2C_STATE_IDLE;
                LHL_I2C_GenerateSTART(ENABLE);                  // 启动接收
                break;
            case I2C_STATE_RECEIVED:
                /* 二阶段数据读取 */
                printf("AHT30 read(count %d):\n", hI2C.Count);
                printf("\tSTATUS: 0x%x\n", hI2C.RxData[0]);                                 // 状态字
                
                AHT30_RH = (uint32_t)((hI2C.RxData[1]<<12) | (hI2C.RxData[2]<<4) | (hI2C.RxData[3]>>4));
                printf("\tRH: 0x%x, %.1f%%\n", AHT30_RH, ((double)AHT30_RH)/(1<<20)*100);   // 湿度值
                
                AHT30_T = (uint32_t)(((hI2C.RxData[3]&0x0F)<<16) | (hI2C.RxData[4]<<8) | hI2C.RxData[5]);
                printf("\tT: 0x%x, %.1fC\n", AHT30_T, ((double)AHT30_T)*200/(1<<20) - 50);  // 温度值
                
                printf("\tCRC: 0x%x\n\n", hI2C.RxData[6]);                                  // CRC
            
                hI2C.Mode = I2C_MODE_MASTER_TRANSMITTER;        // 回到初始主发送器，等待下次按键
                hI2C.Size = 3;
                hI2C.Count = 0;
                hI2C.Status = I2C_STATE_IDLE;
                break;
            case I2C_STATE_IDLE:
            case I2C_STATE_START:
            case I2C_STATE_ADDRESS:
            case I2C_STATE_TRANSMITTING:
            case I2C_STATE_RECEIVING:
                break;
            case I2C_STATE_NACK:    
            case I2C_STATE_STOP:
            case I2C_STATE_BUSY:
            case I2C_STATE_ERROR:
                printf("ERROR: %d, count 0x%x, sr1 0x%x, sr2 0x%x\n", hI2C.Status, hI2C.Count, pI2C->SR1, pI2C->SR2);
                hI2C.Mode = I2C_MODE_MASTER_TRANSMITTER;
                hI2C.Count = 0;
                hI2C.Size = 3;
                hI2C.Status = I2C_STATE_IDLE;
                break;
        }
    }
}

/* 配置时钟树：主频4MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV2;        // PCLK = SYSCLK/2 = 8MHz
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
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;             // AFIO设置
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 // P0.1 -> SIN0(UART_RX)
    
    GPIO_InitStructure.Pin = GPIO_PIN_2;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;        
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 // P0.2 -> SOUT0(UART_TX)

    /* 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;                  // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;    // 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;         // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;          // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}

/* GPIO: 配置外部按键KEY1为EXTI3中断，LED作为输出 */    
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;  
    EXTI_InitTypeDef EXTI_InitStructure;
    
    GPIO_InitStructure.Pin = GPIO_PIN_3;                        // P0.3 -> K1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;         
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);                   // 设置P0.3为EXTI3
 
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;              // 中断模式
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  
	EXTI_InitStructure.LineCmd = ENABLE;                        // 使能EXTI3
	LHL_EXTI_Init(&EXTI_InitStructure);                 
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                               // 开启NVIC中断
    NVIC_SetPriority(EXTI2_3_IRQn, 2);                          // 设置EXIT3优先级为2    
    
    GPIO_InitStructure.Pin = GPIO_PIN_0;                        // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;              // 驱动能力4mA
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO; 
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
    
    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);                       // LED关   
}

/*********************************End of File**********************************/
