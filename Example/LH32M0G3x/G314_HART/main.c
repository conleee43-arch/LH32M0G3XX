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
/* 两线制 4-20mA 电流环参数：ILoop = (DAC_DATA / 65536) * 24mA */
#define DAC_LOOP_FULL_SCALE_MA      (24.0f)
#define DAC_TARGET_CURRENT_MA       (4.0f)
/* 10923 / 65536 * 24.0mA = 4.0001mA；如需针对 R21(49.9Ω) 等板级误差校准可微调此码值 */
#define DAC_4MA_CODE                ((uint16_t)10923U)

/* 原理图引脚定义（注意保留 P2.3 SWCLK / P2.4 SWDIO 及所有模拟引脚不变） */
#define HART_PORT                   pGPIO0
#define HART_CD_PIN                 GPIO_PIN_0  /* 接 LHE2700 CD (推挽输出，无载波时为低) */
#define HART_RXD_PIN                GPIO_PIN_1  /* 接 LHE2700 RXD (输出) */
#define HART_TXD_PIN                GPIO_PIN_2  /* 接 LHE2700 TXD (输入，外部上拉) */
#define HART_RTS_PIN                GPIO_PIN_3  /* 接 LHE2700 RTS (输入，高电平关闭调制器) */

#define LHE2700_CTRL_PORT           pGPIO1
#define LHE2700_XTAL_EN_PIN         GPIO_PIN_4  /* 接 LHE2700 XTAL_EN (低电平关闭 3.6864MHz 晶振) */
#define LHE2700_CLK_CFG0_PIN        GPIO_PIN_5  /* 接 LHE2700 CLK_CFG0 (外部上拉) */
#define LHE2700_CLK_CFG1_PIN        GPIO_PIN_6  /* 接 LHE2700 CLK_CFG1 (外部上拉) */
#define BOARD_KEY_PIN               GPIO_PIN_7  /* 按键输入 (外部上拉) */

#define BOARD_LED_PORT              pGPIO2
#define BOARD_LED_PIN               GPIO_PIN_0  /* 板载 LED1，低有效，高电平关闭以省电 */

/* Private declaration -------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_LowPowerIdle_Config(void);
void DAC_Output_4mA_Init(void);
static uint16_t DAC_CalcCurrentCode(float target_ma);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();

    /* 1. 配置系统时钟到 2MHz (HSI/2 / 8)，降低 MCU 静态功耗 */
    SystemClock_Config();

    /* 2. 配置 GPIO 空闲低功耗状态，消除 P0.0/LHE2700 总线冲突与无关负载 */
    GPIO_LowPowerIdle_Config();

    /* 3. 初始化 DAC 电流环模式并输出恒定 4mA */
    DAC_Output_4mA_Init();

    while (1)
    {
        /* 保持恒定 4mA 静态输出，不翻转 GPIO 或打印串口 */
        __NOP();
    }
}

/* 使用内部 HSI 时钟，将 HCLK/APB 时钟统一配置到 2MHz 以控制两线制静态功耗 */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;

    Clock_InitStructure.SYSCLKSource   = RCC_SYSCLK_SRC_HSI_DIV2; /* 32MHz HSI / 2 = 16MHz */
    Clock_InitStructure.AHBCLKDivider  = RCC_SYSCLK_DIV8;         /* HCLK = 16MHz / 8 = 2MHz */
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;           /* PCLK1 = HCLK = 2MHz */
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;           /* PCLK2 = HCLK = 2MHz */

    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while (1)
        {
        }
    }
}

/* 按原理图将数字 IO 配置为低功耗空闲态，严禁修改 P2.3(SWCLK)/P2.4(SWDIO) 与模拟引脚 */
void GPIO_LowPowerIdle_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 1. P0.0(HART_CD), P0.1(HART_RXD) 为 LHE2700 输出端，必须设为输入防总线冲突 */
    GPIO_InitStructure.Pin            = HART_CD_PIN | HART_RXD_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(HART_PORT, &GPIO_InitStructure);

    /* 2. P0.2(HART_TXD), P0.3(HART_RTS) 设为推挽输出高电平，关闭 FSK 调制且无电阻损耗 */
    GPIO_InitStructure.Pin            = HART_TXD_PIN | HART_RTS_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(HART_PORT, &GPIO_InitStructure);
    LHL_GPIO_SetPins(HART_PORT, HART_TXD_PIN | HART_RTS_PIN);

    /* 3. P1.4(XTAL_EN) 设为推挽输出低电平，关闭 LHE2700 外部 3.6864MHz 晶振 */
    GPIO_InitStructure.Pin            = LHE2700_XTAL_EN_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(LHE2700_CTRL_PORT, &GPIO_InitStructure);
    LHL_GPIO_ResetPins(LHE2700_CTRL_PORT, LHE2700_XTAL_EN_PIN);

    /* 4. P1.5(CLK_CFG0), P1.6(CLK_CFG1), P1.7(KEY) 均有外部上拉电阻，设为输入 */
    GPIO_InitStructure.Pin            = LHE2700_CLK_CFG0_PIN | LHE2700_CLK_CFG1_PIN | BOARD_KEY_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(LHE2700_CTRL_PORT, &GPIO_InitStructure);

    /* 5. P2.0(LED1) 设为推挽输出高电平，关闭 LED1 降低静态电流 */
    GPIO_InitStructure.Pin            = BOARD_LED_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(BOARD_LED_PORT, &GPIO_InitStructure);
    LHL_GPIO_SetPins(BOARD_LED_PORT, BOARD_LED_PIN);
}

/* 按目标电流计算 16-bit DAC 码值，保留用于后续硬件实测微调 */
static uint16_t DAC_CalcCurrentCode(float target_ma)
{
    if (target_ma <= 0.0f)
    {
        return 0U;
    }
    if (target_ma >= DAC_LOOP_FULL_SCALE_MA)
    {
        return 0xFFFFU;
    }
    return (uint16_t)((target_ma / DAC_LOOP_FULL_SCALE_MA) * 65536.0f + 0.5f);
}

/* 初始化 DAC 为两线制 4-20mA 电流环模式，使能 C16(47nF) 滤波并输出恒定 4mA */
void DAC_Output_4mA_Init(void)
{
    DAC_InitTypeDef DAC_InitStructure = {0};
    uint16_t dac_code = DAC_4MA_CODE;

    (void)DAC_CalcCurrentCode(DAC_TARGET_CURRENT_MA);

    /* 显式赋值全部 8 个字段，防止栈垃圾值污染 pDAC->CTRL */
    DAC_InitStructure.Output_Mode        = DAC_OUTPUT;
    DAC_InitStructure.DAC_Mode           = DAC_CURRENT_MODE;
    DAC_InitStructure.DAC_Voltage_Range  = DAC_VOLTAGE_RANGE_5V;
    DAC_InitStructure.CLoad_Capability   = DAC_CLOAD_0_to_100pF;
    DAC_InitStructure.LoopN_Div          = DISABLE;
    DAC_InitStructure.Filter             = ENABLE;  /* 启用 AIN10/FILTER 引脚外接 47nF 滤波电容 */
    DAC_InitStructure.Trigger            = DAC_TRIGGER_SOFTWARE;
    DAC_InitStructure.PWM_Drive_Strength = DAC_DRV_STR_WEAKEST;

    /* LHL_DAC_Init 内部自动开启 AFEEN 与 DACEN 时钟 */
    LHL_DAC_Init(&DAC_InitStructure);

    /* 启动前预置码值防阶跃，启动后再写一次确保有效锁存 */
    LHL_DAC_SetData(dac_code);
    LHL_DAC_Start();
    LHL_DAC_SetData(dac_code);
}

/*********************************End of File**********************************/
