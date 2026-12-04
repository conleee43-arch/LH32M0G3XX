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
EEPROM_HandleTypeDef hEEPROM;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint32_t read_data[PROGRAM_SIZE], write_data[PROGRAM_SIZE];
    uint8_t comm_data[PROGRAM_SIZE * 4u];
    uint8_t start_address = 0;
                                                
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
	LHL_IWDG_Stop();
    /* 配置时钟树：主频16MHz */
    SystemClock_Config();
    /* 配置串口0：位数8/1/0，波特率115200bps */        
    UART_Config(); 
    printf("\n\n***** LH32M0G3x EEPROM Demonstration *****\n\n");
    
    /* 设置P0.3为外部按键中断 */
    GPIO_Config();
    
    /* 1. 初始化EEPROM，需要设置ID和两个FLASH页面 */
    hEEPROM.Init.Device_ID = 0x01;
    hEEPROM.Init.PageA = FLASH_PAGE_28;
    hEEPROM.Init.PageB = FLASH_PAGE_29;
    if (LHL_EEPROM_Init(&hEEPROM) != LHL_OK)
    {
        while(1);                                               // FLASH页面错误
    }
    
    while(1)
    {
        /* 2. 读取EEPROM从start address开始的5个数据 */
        LHL_EEPROM_Read(&hEEPROM, start_address, read_data, PROGRAM_SIZE);
        
        printf("\nReading back(Address:%x):", start_address);
        for (uint8_t i = 0; i < PROGRAM_SIZE; i++)
        {
            printf(" %x",read_data[i]);
        }

        /* 3. 通过串口获取上位机发送过来的20个Byte数据 */
        printf("\n\nPlease input 20 bytes to be written into EEPROM:");
        if (LHL_UART_Receive(pUART0, comm_data, (PROGRAM_SIZE * 4u), LHL_MAX_TIMEOUT) == LHL_OK)
        {
            for (int i = 0; i < PROGRAM_SIZE; i++)
            {
                memcpy(&write_data[i], &comm_data[i * 4], 4);   // 复制byte到word
            }
            
            /* 4. 写入EEPROM */
            LHL_EEPROM_Write(&hEEPROM, start_address, write_data, PROGRAM_SIZE);      
        }
        
        start_address++;                                        // 循环写入地址
        if (start_address == 0xFF) start_address = 0;           // 禁止写入地址0xFF
    }

}

void LHL_EEPROM_InitCallback(EEPROM_HandleTypeDef *handle)
{
    uint32_t inital_data[PROGRAM_SIZE] = {0x01,0x02,0x03,0x04,0x05};

    /* EEPROM存储首次运行 */
    printf("EEPROM Device %d First Run!\n", handle->Init.Device_ID);
    
    /* 此时可以采取的操作比如：格式化PageA和B，然后写入参数到首个默认的PageA */
    LHL_EEPROM_ChipErase(handle);
    
    LHL_EEPROM_Write(handle, 0x00, inital_data, PROGRAM_SIZE);
}

void LHL_EEPROM_InitErrorCallback(EEPROM_HandleTypeDef *handle)
{
    /* EEPROM默认存储无法正确识别，初始化失败 */
    printf("EEPROM Device %d Init Error!\n", handle->Init.Device_ID);
    
    /* 此时可以采取的操作比如：重新格式化EEPROM存储区域 */
    LHL_EEPROM_ChipErase(handle);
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

/* 配置P0.3：外部按键中断 */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;                
    EXTI_InitTypeDef EXTI_InitStructure;
    
    GPIO_InitStructure.Pin = GPIO_PIN_3;                
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;          
    GPIO_InitStructure.Pull = GPIO_NOPULL;              
    GPIO_InitStructure.SchmittTrigger = ENABLE;         
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;       
	LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);         // 初始化P0.3为KEY输入    
    LHL_GPIO_SetEXTILine(pGPIO0, GPIO_PIN_3);           // 设置P0.3为EXTI3
        
    EXTI_InitStructure.Line = EXTI_LINE_3;
    EXTI_InitStructure.Mode = EXTI_MODE_INTERRUPT;      
	EXTI_InitStructure.Trigger = EXTI_TRIGGER_FALLING;  
	EXTI_InitStructure.LineCmd = ENABLE;                
	LHL_EXTI_Init(&EXTI_InitStructure);                 // 设置EXTI3
    
    NVIC_EnableIRQ(EXTI2_3_IRQn);                       // 开启NVIC EXTI3中断
    NVIC_SetPriority(EXTI2_3_IRQn, 2);                      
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
