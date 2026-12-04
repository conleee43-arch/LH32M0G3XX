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
#define TEMPLATE_LED_PORT             pGPIO0
#define TEMPLATE_LED_PIN              GPIO_PIN_0
#define TEMPLATE_UART_PORT            pGPIO0
#define TEMPLATE_UART_RX_PIN          GPIO_PIN_1
#define TEMPLATE_UART_TX_PIN          GPIO_PIN_2
#define TEMPLATE_HEARTBEAT_PERIOD_US  1000000UL

/* Private declaration -------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART0_Config(void);
void DAC_Output_6mA_Init(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint32_t heartbeat = 0U;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();

    /* 1. 配置系统时钟到4MHz，给GPIO/UART提供稳定时钟 */
    SystemClock_Config();

    /* 2. 配置模板默认的LED输出引脚 */
    GPIO_Config();

    /* 3. 配置UART0，并把printf输出重定向到串口 */
    UART0_Config();
	DAC_Output_6mA_Init();

    printf("\r\nTemplate_Minimal booted.\r\n");
    printf("Hello World!\r\n");
    printf("LED=P0.0, UART0_TX=P0.2, UART0_RX=P0.1, HCLK=4MHz\r\n");


    while(1)
    {
        LHL_Delay_uS(TEMPLATE_HEARTBEAT_PERIOD_US);
        LHL_GPIO_TogglePin(TEMPLATE_LED_PORT, TEMPLATE_LED_PIN);

        heartbeat++;
        printf("Heartbeat %lu\r\n", (unsigned long)heartbeat);
    }
}


/* 使用内部HSI时钟，将HCLK/APB时钟统一配置到4MHz */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;

    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; /* 32MHz HSI / 2 = 16MHz */
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV4;        /* HCLK = 16MHz / 4 = 4MHz */
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;         /* PCLK1 = HCLK = 4MHz */
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;         /* PCLK2 = HCLK = 4MHz */

    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while(1)
        {
        }
    }
}

/* 配置模板默认LED引脚：P0.0 */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.Pin = TEMPLATE_LED_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;

    LHL_GPIO_Init(TEMPLATE_LED_PORT, &GPIO_InitStructure);
}

/* 配置UART0：P0.1为RX，P0.2为TX，波特率115200-8N1 */
void UART0_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    UART_InitTypeDef UART_InitStructure;

    GPIO_InitStructure.Pin = TEMPLATE_UART_RX_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;
    LHL_GPIO_Init(TEMPLATE_UART_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.Pin = TEMPLATE_UART_TX_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;
    LHL_GPIO_Init(TEMPLATE_UART_PORT, &GPIO_InitStructure);

    UART_InitStructure.UART_BaudRate = 115200;
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;
    UART_InitStructure.UART_StopBits = UART_StopBits_1;
    UART_InitStructure.UART_Parity = UART_Parity_None;
    LHL_UART_Init(pUART0, &UART_InitStructure);
}


void DAC_Output_6mA_Init(void)
{
    DAC_InitTypeDef DAC_InitStructure;

    // 1. 使能 AFE（模拟前端）和 DAC 时钟（LHL_DAC_Init 内部通常会自动调用）
    RCC_APB2PeriphClockCmd(RCC_APB2ENR_AFEEN_Msk, ENABLE); // [11]
    RCC_APB1PeriphClockCmd(RCC_APB1ENR_DACEN_Msk, ENABLE);  // [11]

    // 2. 配置 DAC 变送参数结构体
    DAC_InitStructure.Output_Mode = DAC_OUTPUT;              // 选择 DAC 模拟输出而非 OWI 或 PWM 模式 [12]
    DAC_InitStructure.DAC_Mode = DAC_CURRENT_MODE;          // 核心：配置为电流输出模式（4-20mA 变送） [12]
    DAC_InitStructure.Trigger = DAC_TRIGGER_SOFTWARE;        // 采用软件触发写码方式 [12]
    DAC_InitStructure.LoopN_Div = DISABLE;                  // 禁用回路负端的分压回读功能 [12]
    DAC_InitStructure.Filter = DISABLE;                     // 关闭 HART 滤波电容通道（如需 HART 可设为 ENABLE） [12]
    
    // 以下字段在电流模式下会被硬件或驱动强制忽略或设置为安全值，初始化以防随机值 [12]
    DAC_InitStructure.DAC_Voltage_Range = DAC_VOLTAGE_RANGE_5V; // [12]
    DAC_InitStructure.CLoad_Capability = DAC_CLOAD_0_to_100pF;  // [12]
    DAC_InitStructure.PWM_Drive_Strength = DAC_DRV_STR_WEAKEST; // [12]

    // 3. 调用 LHL 驱动函数初始化硬件，并开启 DAC
    LHL_DAC_Init(&DAC_InitStructure);  // [12]
    LHL_DAC_Start();                   // 打开 DAC 使能，开始输出 [12]

    // 4. 写入目标 Code 16384 (0x4000) 触发 6mA 输出
    // 注：寄存器写入时高16位必须携带专用钥匙值 DAC_KEY (0x6E940000)，
    // LHL_DAC_SetData 函数内部已自动打好了该钥匙包，用户直接传入 16 位 Code 即可 [13, 14]
    LHL_DAC_SetData(10923);            // 输出 6mA [13]
}

/*********************************End of File**********************************/
