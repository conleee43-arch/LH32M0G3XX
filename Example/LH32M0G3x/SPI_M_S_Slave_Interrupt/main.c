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

/* Public --------------------------------------------------------------------*/
uint8_t SPI_TX_Buffer[MAX_SIZE] = {0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37};
uint8_t SPI_RX_Buffer[MAX_SIZE]; 
__RW uint8_t counter, flag, index;

/* Private -------------------------------------------------------------------*/

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    GPIO_InitTypeDef GPIO_InitStructure; 
    SPI_InitTypeDef SPI_InitStructure;
    
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    /* 开启Systick */
    LHL_SysTick_Init(LHL_TICK_PRIO_LOWEST);
    /* 配置引脚：P0.0（LED）*/   
    GPIO_Config();
    /* 配置串口1：位数8/1/0，波特率115200bps */        
    UART_Config(); 
   
    /* 1. SPI引脚初始化，SPI0-> Slave */
    GPIO_InitStructure.Pin = GPIO_PIN_0;                                        // P2.0-> Ready Signal Output，指示从机通信已准备好
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_PULLUP;                                      // 默认上拉
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;                
    LHL_GPIO_Init(pGPIO2, &GPIO_InitStructure);
    
    LHL_GPIO_SetPins(pGPIO2, GPIO_PIN_0);                                       // 上电默认先拉高。RDY低有效
    
    GPIO_InitStructure.Pin = GPIO_PIN_4;                                        // P1.4 -> SPI0(Slave) MISO         
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = ENABLE;                  
    GPIO_InitStructure.Alternate = GPIO1_4_AF_MISO0;                
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);                 
    
    GPIO_InitStructure.Pin = GPIO_PIN_5;                                        // P1.5-> SPI0(Slave) SCLK
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIO1_5_AF_SCLK0;                
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);
    
    GPIO_InitStructure.Pin = GPIO_PIN_6;                                        // P1.6-> SPI0(Slave) MOSI
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIO1_6_AF_MOSI0;                
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);
    
    GPIO_InitStructure.Pin = GPIO_PIN_7;                                        // P1.7-> SPI0(Slave) CS
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_PULLUP;                                      // 默认上拉        
    GPIO_InitStructure.SchmittTrigger = ENABLE;                  
    GPIO_InitStructure.Alternate = GPIO1_7_AF_CSN0;                             // 硬件NSS功能
    LHL_GPIO_Init(pGPIO1, &GPIO_InitStructure);
    
    /* 2. SPI外设初始配置 */
    SPI_InitStructure.Mode = SPI_MODE_SLAVE;                                    // SPI0 -> Slave
    SPI_InitStructure.Direction = SPI_DIR_2LINES_FULLDUPLEX;                    // 双线全双工
    SPI_InitStructure.DataSize = SPI_DATASIZE_8BIT;                             // 8位宽度
    SPI_InitStructure.CPOL = SPI_CPOL_HIGH;                                     // CPOL = 1 (Mode 3)
    SPI_InitStructure.CPHA = SPI_CPHA_2EDGE;                                    // CPHA = 1
    SPI_InitStructure.BaudRatePrescaler = SPI_BAUDRATE_PSC_4;                   // SCLK = 1MHz
    SPI_InitStructure.NSS = SPI_NSS_HARD;                                       // 硬件NSS功能
    SPI_InitStructure.FirstBit = SPI_FIRSTBIT_MSB;                              // MSB
    LHL_SPI_Init(pSPI0, &SPI_InitStructure);                                      
    
    /* 3. SPI中断设置 */
    LHL_SPI_ITConfig(pSPI0, SPI_IT_RXNE, ENABLE);                               // 开启SPI接收中断
    NVIC_EnableIRQ(SPI0_IRQn);
    
    counter = 0;
    flag = 0;
    index = 0;
    printf("\n\n***** LH32M0G3x SPI Master&Slave Slave Interrupt Demonstration *****\n\n");
    while(1)
    {
        /* 3. SPI全双工收发（以LH32M0G314 DEMO V2.0为例）：
         * 分别对应连接Master和Slave板上MISO、MOSI、SCLK、CS和P2.0（作为RDY INT）
         * Slave定期准备数据，然后拉低RDY，通知主机发起SPI通信
         * Slave在中断中接收主机发送的数据并同步发送数据，待全部数据发送完毕后，拉高RDY并打印 */
        LHL_GPIO_ResetPins(pGPIO0,GPIO_PIN_0);                                  // 亮灯

        SPI_TX_Buffer[0] = counter++;
        LHL_SPI_SendData(pSPI0, SPI_TX_Buffer[0]);                              // 从机填充首个待发送数据

        LHL_GPIO_ResetPins(pGPIO2, GPIO_PIN_0);                                 // 拉低RDY，通知主机可以发起SPI通信        
        while(flag==0);                                                         // 等待中断处理完毕所有收发数据
        LHL_GPIO_SetPins(pGPIO2, GPIO_PIN_0);                                   // 拉高RDY        
        
        printf("\nSlave SPI Send: ");
        for (int i=0;i<MAX_SIZE;i++)
        {
            printf("%x ", SPI_TX_Buffer[i]);                                    // 打印SPI发送的数据
        }
        printf("\nSlave SPI Received:");
        for (int i=0;i<MAX_SIZE;i++)
        {
            printf("%x ", SPI_RX_Buffer[i]);                                    // 打印SPI收到的数据
        }
        
        flag = 0;
        LHL_GPIO_SetPins(pGPIO0,GPIO_PIN_0);                                    // 熄灯
        
        LHL_Delay(5000);
    }
}

/* 配置时钟树：主频4MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;
    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2;                 // SYSCLK = 32M/2 = 16MHz
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV1;                        // PCLK = SYSCLK/4 = 4MHz
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;                         // PCLK1 = HCLK
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;                         // PCKL2 = HCLK
    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1);                                                               // Error Handler
    }
}

/* 配置引脚：P0.0（LED） */    
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure; 

    GPIO_InitStructure.Pin = GPIO_PIN_0;                                        // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;           
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;        
    GPIO_InitStructure.SchmittTrigger = DISABLE;                  
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);                                       // 熄灯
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
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                                 // P0.1 -> SIN0(UART0_RX)
    
    GPIO_InitStructure.Pin = GPIO_PIN_2;               
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                                 // P0.2 -> SOUT0(UART0_TX)

    /* 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;                                  // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;                    // 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;                         // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;                          // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}

/*********************************End of File**********************************/
