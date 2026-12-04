/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"
#include "rtd/rtd_measurement.h"
#include "log/log.h"
#include "nvr/nvr_params.h"

/* 暂时屏蔽 Modbus 通信功能，仅验证 RTD 测量及断线检测。
 * 待 RTD 功能验证完毕后，取消下方宏定义以重新启用 Modbus。
 * #define MODBUS_ENABLED
 */
#define MODBUS_ENABLED

#ifdef MODBUS_ENABLED
#include "rtd/rtd_protocol.h"
#include "rtd/rtd_utils.h"
#include "rtd/rtd_protocol_adapter.h"
#include "Modbus_port/modbus_app.h"
#include "Modbus_port/modbus_rtu.h"
#include "Modbus_port/Modbus_port.h"
#include <string.h>
#endif /* MODBUS_ENABLED */

/* Private define ------------------------------------------------------------*/
#define APP_LED_PORT              pGPIO0
#define APP_LED_PIN               GPIO_PIN_0

typedef enum
{
    APP_RUN_MODE_MEASUREMENT = 0U,
    APP_RUN_MODE_CALIBRATION = 1U
} AppRunMode_t;

/* Private declaration -------------------------------------------------------*/
static void SystemClock_Config(void);
static void GPIO_Config(void);
static void App_ServiceModbus(void);
static AppRunMode_t App_GetRunMode(void);
static uint8_t App_GetCalibrationChannel(void);
static void App_RunMeasurementMode(void);
static void App_RunCalibrationMode(void);
static void App_ToggleHeartbeat(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    /* 上电后 IWDG 默认开启，先停掉，避免验证阶段被意外复位。 */
    LHL_IWDG_Stop();

    /* 使用 HSI 分频后的 8MHz HCLK，给 GPIO / UART / ADC 提供稳定时钟。 */
    SystemClock_Config();
    GPIO_Config();
    Log_Init();

    /* 初始化 NVR 并从 Flash 恢复参数（必须在 RTD 初始化之前） */
    NVR_Init();

    /* 初始化 RTD 测量模块（内部会输出启动 Log）。 */
    if (RtdMeasurement_Init() == 0U)
    {
        Log_Printf("RTD Measurement Init Failed!\r\n");
        while (1)
        {
        }
    }

#ifdef MODBUS_ENABLED
    /* 初始化 Modbus 端口（内部调用 ModbusApp_Init）。 */
    ModbusPort_Init();
#endif /* MODBUS_ENABLED */

    while (1)
    {
        App_ServiceModbus();

        switch (App_GetRunMode())
        {
        case APP_RUN_MODE_CALIBRATION:
            App_RunCalibrationMode();
            break;

        case APP_RUN_MODE_MEASUREMENT:
        default:
            App_RunMeasurementMode();
            break;
        }

        App_ServiceModbus();
        App_ToggleHeartbeat();
        App_ServiceModbus();
    }
}

static void App_ServiceModbus(void)
{
#ifdef MODBUS_ENABLED
    ModbusPort_Poll();
#endif /* MODBUS_ENABLED */
}

static AppRunMode_t App_GetRunMode(void)
{
#ifdef MODBUS_ENABLED
    uint16_t run_mode;

    if ((ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_RUN_MODE, &run_mode)) &&
        (run_mode == MODBUS_APP_RTD_RUN_MODE_CALIBRATION))
    {
        return APP_RUN_MODE_CALIBRATION;
    }
#endif /* MODBUS_ENABLED */

    return APP_RUN_MODE_MEASUREMENT;
}

static uint8_t App_GetCalibrationChannel(void)
{
#ifdef MODBUS_ENABLED
    uint16_t channel;

    if ((ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL, &channel)) &&
        (channel < RTD_MEASUREMENT_CHANNEL_COUNT))
    {
        return (uint8_t)channel;
    }
#endif /* MODBUS_ENABLED */

    return 0U;
}

static void App_RunMeasurementMode(void)
{
    /* 正常测量模式：刷新两路 RTD 温度、故障和电阻显示值。 */
    RtdMeasurement_Poll();

#ifdef MODBUS_ENABLED
    RtdProtocolAdapter_SyncToModbus();
#endif /* MODBUS_ENABLED */
}

static void App_RunCalibrationMode(void)
{
    static uint8_t s_last_logged_channel = 0xFFU;
    uint8_t channel = App_GetCalibrationChannel();

    /* 校准模式：只刷新当前校准通道，供上位机捕获 100Ω/200Ω 校准点。 */
    if (s_last_logged_channel != channel)
    {
        Log_Printf("CAL: MCU sampling RTD%u only\r\n", (unsigned)(channel + 1U));
        s_last_logged_channel = channel;
    }
    RtdMeasurement_PollChannel(channel);

#ifdef MODBUS_ENABLED
    RtdProtocolAdapter_SyncToModbus();
#endif /* MODBUS_ENABLED */
}

static void App_ToggleHeartbeat(void)
{
    LHL_GPIO_TogglePin(APP_LED_PORT, APP_LED_PIN);
}

/* 使用内部 HSI 时钟，将 HCLK / APB 时钟统一配置到 8MHz。 */
static void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;

    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2; /* 32MHz HSI / 2 = 16MHz */
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV2;        /* HCLK = 16MHz / 2 = 8MHz */
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;         /* PCLK1 = HCLK = 8MHz */
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;         /* PCLK2 = HCLK = 8MHz */

    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while (1)
        {
        }
    }
}

/* 仅保留示波和联调用的 LED。ADC/IEXC 使用的模拟引脚不做 GPIO 数字配置。 */
static void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.Pin = APP_LED_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;

    LHL_GPIO_Init(APP_LED_PORT, &GPIO_InitStructure);
    LHL_GPIO_SetPins(APP_LED_PORT, APP_LED_PIN);
}

/*********************************End of File**********************************/
