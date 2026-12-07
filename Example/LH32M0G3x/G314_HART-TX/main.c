/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"
#include "hart_tx.h"

/* Private define ------------------------------------------------------------*/
/* 两线制 4-20mA 电流环参数：ILoop = (DAC_DATA / 65536) * 24mA */
#define DAC_LOOP_FULL_SCALE_MA      (24.0f)
#define DAC_TARGET_CURRENT_MA       (4.0f)
/* 10923 / 65536 * 24.0mA = 4.0001mA；如需针对 R21(49.9Ω) 等板级误差校准可微调此码值 */
#define DAC_4MA_CODE                ((uint16_t)10923U)

/* 原理图引脚定义（已按原理图逐脚核对；保留 P2.3 SWCLK / P2.4 SWDIO 及所有模拟引脚不变）
 * 说明：HART P0.0~P0.3 由 hart_tx.h 统一定义并在 hart_tx_init() 中初始化；
 *       以下修正了原基线注释中 P1.4~P1.7/P2.1 错位及 P2.0 LED1 极性写反的问题。
 */
#define LHE2700_CTRL_PORT           pGPIO1
#define LHE2700_DEBUG_SOUT1_PIN     GPIO_PIN_4  /* P1.4: SOUT1 调试点 (非 XTAL_EN!)，本阶段不初始化 UART1，设为模拟态防漏电 */
#define LHE2700_XTAL_EN_PIN         GPIO_PIN_5  /* P1.5: 接 LHE2700 XTAL_EN (板载上拉 strapping=内部 RC，高电平关闭 3.6864MHz 晶振) */
#define LHE2700_CLK_CFG1_PIN        GPIO_PIN_6  /* P1.6: 接 LHE2700 CLK_CFG1 (板载上拉) */
#define LHE2700_CLK_CFG0_PIN        GPIO_PIN_7  /* P1.7: 接 LHE2700 CLK_CFG0 (板载下拉) */

#define BOARD_MISC_PORT             pGPIO2
#define BOARD_LED_PIN               GPIO_PIN_0  /* P2.0: 板载 LED1 经 100k 接阳极，拉高点亮约 31uA，拉低才关闭 (修正旧注释极性) */
#define BOARD_KEY_PIN               GPIO_PIN_1  /* P2.1: 按键输入 (板载上拉；修正原注释错写 P1.7) */

/* Private declaration -------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_LowPowerIdle_Config(void);
void DAC_Output_4mA_Init(void);
static uint16_t DAC_CalcCurrentCode(float target_ma);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint32_t last_tx_tick;

    /* 上电后IWDG默认开启，若无处理约20秒后复位 */
    LHL_IWDG_Stop();

    /* 1. 配置系统时钟到 2MHz (HSI/2 / 8)，降低 MCU 静态功耗 */
    SystemClock_Config();

    /* 1.5 初始化 SysTick 1ms 时基 (优先级低于 UART0=1，保障串口连续喂数不被打断) */
    if (LHL_SysTick_Init(LHL_TICK_PRIO_HIGH) != LHL_OK)
    {
        while (1)
        {
        }
    }

    /* 2. 配置非 HART 相关 GPIO 低功耗空闲状态，保留 P2.3/P2.4(SWD) 与模拟脚 */
    GPIO_LowPowerIdle_Config();

    /* 3. 初始化 DAC 电流环模式并输出恒定 4mA (保持已验证配置，Filter=ENABLE 供 HART 注入) */
    DAC_Output_4mA_Init();

    /* 4. 初始化 HART 物理层发送 (UART0 1200bps 8O1 + RTS/CD 状态机) 与接收空接口 */
    if (hart_tx_init() != LHL_OK)
    {
        while (1)
        {
        }
    }
    hart_rx_init_stub();

    last_tx_tick = LHL_GetTick();

    while (1)
    {
        /* 推进非阻塞 RTS 发送状态机与接收预留空接口；发送期间绝不修改 DAC 码值 */
        hart_tx_poll();
        hart_rx_poll_stub();

        if (!hart_tx_is_busy() && ((LHL_GetTick() - last_tx_tick) >= HART_TX_PERIOD_MS))
        {
            if (hart_tx_send_test_pattern(HART_TX_TEST_REPEAT_COUNT) == LHL_OK)
            {
                last_tx_tick = LHL_GetTick();
            }
        }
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

/* 按核对后原理图将外围控制与辅助 IO 配置为低功耗空闲态；HART_PORT(P0.0~P0.3) 交由 hart_tx_init() 配置。
 * 严禁修改 P2.3(SWCLK)/P2.4(SWDIO) 与模拟引脚(AIN9/FB, AIN10/FILTER, DAC, LOOPN)。
 */
void GPIO_LowPowerIdle_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    /* 1. P1.4(SOUT1 调试测试点) 本阶段不做串口打印，关闭数字输入输出缓冲降低漏电 */
    GPIO_InitStructure.Pin            = LHE2700_DEBUG_SOUT1_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_ANALOG;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(LHE2700_CTRL_PORT, &GPIO_InitStructure);

    /* 2. P1.5(XTAL_EN 上拉), P1.6(CLK_CFG1 上拉), P1.7(CLK_CFG0 下拉) 均由板载 strapping 电阻定态，设为高阻输入 */
    GPIO_InitStructure.Pin            = LHE2700_XTAL_EN_PIN | LHE2700_CLK_CFG1_PIN | LHE2700_CLK_CFG0_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(LHE2700_CTRL_PORT, &GPIO_InitStructure);

    /* 3. P2.1(KEY) 板载上拉输入 (按核对表修正原 P1.7 错配) */
    GPIO_InitStructure.Pin            = BOARD_KEY_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(BOARD_MISC_PORT, &GPIO_InitStructure);

    /* 4. P2.0(LED1) 经 100k 接 LED 阳极：预置并输出低电平才关闭 LED (修正原版拉高导致约 31uA 耗电) */
    LHL_GPIO_ResetPins(BOARD_MISC_PORT, BOARD_LED_PIN);
    GPIO_InitStructure.Pin            = BOARD_LED_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(BOARD_MISC_PORT, &GPIO_InitStructure);
    LHL_GPIO_ResetPins(BOARD_MISC_PORT, BOARD_LED_PIN);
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
