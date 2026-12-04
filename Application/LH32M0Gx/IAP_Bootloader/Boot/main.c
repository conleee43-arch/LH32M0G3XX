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
void Jump_To_Application(void);
void Perform_System_Reset(void) __attribute__((noreturn));

/* Private Define ------------------------------------------------------------*/

/* Global Variable -----------------------------------------------------------*/
typedef  void (*pFunction)(void);
static pFunction JumpApp;

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint8_t sCommand, status;
    GPIO_PinState ioState;
    __RW uint64_t uIAP_Flag;
    uint32_t size;
    YMODEM_COMM_StatusTypeDef result;
    
    /* 进入Boot，默认关闭中断，外设均使用查询模式 */
    __disable_irq();
    
    /* 用户可根据需要自行开关IWDG */
    LHL_IWDG_Stop();
    
    /* 配置时钟树：主频4MHz */
    SystemClock_Config();
    
    /* 配置按键 K1，读取GPIO状态 */
    GPIO_Config();    
    ioState = LHL_GPIO_ReadPin(pGPIO0, GPIO_PIN_3);
    
    /* 配置标志位：指向SRAM的最后位置 */
    uIAP_Flag = *(volatile uint64_t *)(IAP_FLAG_ADDRESS);            
    
    /* Bootloader通过3个条件判断是否进入Boot：
     * 1. SRAM最后位置的特殊标志位写入IAP_VALID_FLAG，通常由App主动写入并发起复位后请求更新；
     * 2. 上电或复位时，按键K1（P0.0）被按下，检测到低电平，则请求更新；
     * 3. Application所在FLASH区域内容非法（比如被擦写为全FF），没有可供执行的程序，则请求更新。
     */
    if (uIAP_Flag != IAP_VALID_FLAG)                               /* 如果SRAM FLAG未正确置位 */
    {
        if (ioState != GPIO_PIN_RESET)                             /* 如果检测到K1没有按下 */
        {
            if (((*(__IO uint32_t*)IAP_APP_START_ADDRESS) & 0x2FFFE000 ) == 0x20000000) /* 如果判断APP FLASH区域内容有效 */
            {
                Jump_To_Application();                              /* 跳转 App */
                while(1);                                           /* Should never be here */
            }
        }    
    }
    
    /* 上述条件任一有效，则进入Bootloader */   
    *(volatile uint64_t *)(0x20001FF8) = 0xFFFFFFFF;                /* 复位SRAM FLAG */    
    UART_Config();                                                  /* 串口0：位数8/1/0，波特率115200bps */    
    printf("\n======================================================================\n");
    printf("=              (C) COPYRIGHT 2025 Legendsemi                         =\n");
    printf("=                                                                    =\n");
    printf("=          LH32M0G3x In-Application Programming Application          =\n");
    printf("=                                                                    =\n");
    printf("=                                               By FAE Team          =\n");
    printf("======================================================================\n\n");
    
    while (1)
    {
        printf("=================== Main Menu ============================\n\n");
        printf("  Download image to the internal Flash ----------------- 1\n\n");
        printf("  Upload image from the internal Flash ----------------- 2\n\n");
        printf("  Reset system ----------------------------------------- 3\n\n");
        printf("  Execute the loaded application ----------------------- 4\n\n");
        printf("==========================================================\n\n");
	
        /* 接收上位机命令字 */
        LHL_UART_Receive(pUART0, &sCommand, 1, LHL_MAX_TIMEOUT);

        switch (sCommand)
        {
            case '1' :
                /* 1：下载新的App程序并烧录至App Flash区域。按照YModem协议，下位机首先重复发送"C"(0x43) */
                printf("Waiting for the file to be sent...\n");
                result = YModem_Receive(&size);
                
                if (result == YMODEM_COMM_OK)
                {
                    printf("\n\n Programming Completed Successfully! Image size:%d Byte\n\n",size);
                }
                else if (result == YMODEM_COMM_LIMIT)
                {
                    printf("\n\nThe image size is higher than the allowed space memory!\n\n");
                }
                else if (result == YMODEM_COMM_DATA)
                {
                    printf("\n\nVerification failed!\n\n");
                }
                else if (result == YMODEM_COMM_ABORT)
                {
                    printf("\n\nAborted by user.\n\n");
                }
                else
                {
                    printf("\nFailed to receive the file!\n\n");
                }             
                break;
            case '2' :
                /* 2：上传App Flash区域的全部内容。按照YModem协议，首先等待接收方（上位机）发送"C"(0x43) */
                printf("\nReady to send the image file...\n");
                
                LHL_UART_Receive(pUART0, &status, 1, LHL_MAX_TIMEOUT);
                
                if ( status == YMODEM_CRC16)                    /* 接收到正确的首个命令字 */
                {
                    /* Transmit the flash image through YMODEM protocol：首地址、文件名、大小 */
                    status = YModem_Transmit((uint8_t*)IAP_APP_START_ADDRESS, (const uint8_t*)"LH32M0G3xFlashImage.bin", IAP_APP_SIZE);

                    if (status != 0)
                    {
                      printf("\nError Occurred while Transmitting File\n\n");
                    }
                    else
                    {
                      printf("\nFile uploaded successfully\n\n");
                    }
                }
                break;
            case '3' :
                /* 3：系统复位 */
                printf("\nSystem restart...\n");
                Perform_System_Reset();
            case '4' :
                /* 4：跳转用户App程序 */
                printf("\nJump to application now...\n");
                Jump_To_Application();
                break;
            default:
                /* 无效输入 */
                printf("Invalid input! ==> The number should be either 1, 2, 3 or 4\n\n");
                break;
        }
    }
}

/* 跳转APP */
void Jump_To_Application(void)
{
//    LHL_IWDG_Reload();                                          /* 如果开启IWDG，跳转前确认IWDG不会溢出 */
    
    LHL_Disable_All_IRQs();                                     /* 禁用所有中断 */
 
    LHL_Clear_All_IRQs();
    
    LHL_GPIO_DeInit();                                          /* 复位使用到的所有外设 */
    
    LHL_UART_DeInit();

    SCB->VTOR = IAP_APP_START_ADDRESS & 0xFFFFFF80;             /* 重映射中断向量表 */
    
    JumpApp = (pFunction)*(__IO uint32_t*) (IAP_APP_START_ADDRESS + 4);
    
    __set_MSP(*(__IO uint32_t*) IAP_APP_START_ADDRESS);         /* 设置堆栈指针 */    
    
    __LHL_DSB
    __LHL_ISB    
    JumpApp();                                                  /* 跳转APP */
}

/* 系统复位 */
void Perform_System_Reset(void)
{
//    LHL_IWDG_Reload();                                          /* 如果开启IWDG，跳转前确认IWDG不会溢出 */
    
    LHL_GPIO_DeInit();                                          /* 复位GPIO */
    
    NVIC_SystemReset();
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
    GPIO_InitStructure.Pin = GPIO_PIN_1;                        // P0.1 -> SIN0(UART_RX)
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;         
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 
    
    GPIO_InitStructure.Pin = GPIO_PIN_2;                        // P0.2 -> SOUT0(UART_TX)
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;        
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);                 

    /* 设置UART参数 */
    UART_InitStructure.UART_BaudRate = 115200;                  // 最高波特率需小于时钟频率/16
	UART_InitStructure.UART_WordLength = UART_WordLength_8b;    // 数字位数：8
	UART_InitStructure.UART_StopBits = UART_StopBits_1;         // 停止位数：1
	UART_InitStructure.UART_Parity = UART_Parity_None;          // 校验位：无
 	LHL_UART_Init(pUART0, &UART_InitStructure);
}

/* 配置按键 KEY1：默认高电平，按下低电平 */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
  
    GPIO_InitStructure.Pin = GPIO_PIN_3;                        // P0.3 -> KEY1
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Pull = GPIO_PULLUP;                      // 默认加上拉
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    GPIO_InitStructure.Pin = GPIO_PIN_0;                        // P0.0 -> LED
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);
}

/*********************************End of File**********************************/
