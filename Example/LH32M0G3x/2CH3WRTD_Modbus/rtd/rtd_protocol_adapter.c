/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#include "rtd_protocol_adapter.h"
#include "rtd_measurement.h"
#include "rtd_utils.h"
#include "modbus_app.h"
#include <stddef.h>

/* Private function prototypes -----------------------------------------------*/
static bool RtdProtocolAdapter_IsCalibrationMode(void);

/**
 * @brief 将RTD测量结果同步到Modbus寄存器
 *
 * 该函数将RTD测量结果写入对应的Modbus输入寄存器：
 * - CH1温度：地址3-4 (float)
 * - CH2温度：地址5-6 (float)
 * - CH1断线状态：地址7 (uint16, 0=正常, 1=断线)
 * - CH2断线状态：地址8 (uint16, 0=正常, 1=断线)
 * - CH1电阻显示值：地址9-10 (float)
 * - CH2电阻显示值：地址11-12 (float)
 * - CH1/CH2详细故障（主路径）：地址13-14 (uint16)
 * - CH1/CH2详细故障（legacy兼容）：地址20-21 (uint16)
 * - 保留字段：地址22-25（当前固定为0）
 *
 * 注意：断线时温度值写入 -300.0°C 表示无效数据
 */
void RtdProtocolAdapter_SyncToModbus(void)
{
    RtdMeasurementResult_t* results = RtdMeasurement_GetResults();
    bool ch1_fault = (results[0].fault_type != RTD_MEASUREMENT_FAULT_NONE);
    bool ch2_fault = (results[1].fault_type != RTD_MEASUREMENT_FAULT_NONE);
    bool calibration_mode = RtdProtocolAdapter_IsCalibrationMode();
    
    // CH1温度 (float, 地址3-4) - 断线时写入无效值
    if (ch1_fault) {
        RtdUtils_FloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH1_TEMP, -300.0f);
    } else {
        RtdUtils_FloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH1_TEMP,
                                       results[0].temperature_celsius);
    }
    
    // CH1断线 (uint16, 地址7) - 0=正常, 1=断线
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_OPEN,
                              (uint16_t)(ch1_fault ? 1U : 0U));
    
    // CH2温度 (float, 地址5-6) - 断线时写入无效值
    if (ch2_fault) {
        RtdUtils_FloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH2_TEMP, -300.0f);
    } else {
        RtdUtils_FloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH2_TEMP,
                                       results[1].temperature_celsius);
    }
    
    // CH2断线 (uint16, 地址8) - 0=正常, 1=断线
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_OPEN,
                              (uint16_t)(ch2_fault ? 1U : 0U));

    // CH1电阻显示值 (float, 地址9-10)：正常模式输出校准后值，校准模式输出原始值
    RtdUtils_FloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH1_RAW,
                                   calibration_mode ? results[0].raw_resistance_ohms
                                                    : results[0].resistance_ohms);

    // CH2电阻显示值 (float, 地址11-12)：正常模式输出校准后值，校准模式输出原始值
    RtdUtils_FloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH2_RAW,
                                   calibration_mode ? results[1].raw_resistance_ohms
                                                    : results[1].resistance_ohms);

    // CH1详细故障类型（主路径：地址13）
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_FAULT_TYPE_PRIMARY,
                              (uint16_t)results[0].fault_type);

    // CH2详细故障类型（主路径：地址14）
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_FAULT_TYPE_PRIMARY,
                              (uint16_t)results[1].fault_type);

    // CH1详细故障类型（legacy兼容：地址20）
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_FAULT_TYPE,
                              (uint16_t)results[0].fault_type);

    // CH2详细故障类型（legacy兼容：地址21）
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_FAULT_TYPE,
                              (uint16_t)results[1].fault_type);

    // 保留诊断字段 (uint16, 地址22-25) - 保持为0
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_RESERVED_22, 0U);
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_RESERVED_23, 0U);
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_RESERVED_24, 0U);
    ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_RESERVED_25, 0U);
}

static bool RtdProtocolAdapter_IsCalibrationMode(void)
{
    uint16_t run_mode;

    if (!ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_RUN_MODE, &run_mode)) {
        return false;
    }

    return run_mode == MODBUS_APP_RTD_RUN_MODE_CALIBRATION;
}

/**
 * @brief 将RTD测量结果更新到协议层快照
 * @param[out] snapshot 协议层快照
 * @param[in] measurements RTD测量结果
 */
void RtdProtocolAdapter_UpdateSnapshot(RtdProtocolSnapshot* snapshot,
                                      const RtdMeasurementResult_t* measurements)
{
    if (snapshot == NULL || measurements == NULL) {
        return;
    }
    
    // 更新通道1数据
    snapshot->channels[0].temperatureCelsius = measurements[0].temperature_celsius;
    snapshot->channels[0].rawResistanceOhms = measurements[0].raw_resistance_ohms;
    snapshot->channels[0].openCircuit = (measurements[0].fault_type != RTD_MEASUREMENT_FAULT_NONE);
    
    // 更新通道2数据
    snapshot->channels[1].temperatureCelsius = measurements[1].temperature_celsius;
    snapshot->channels[1].rawResistanceOhms = measurements[1].raw_resistance_ohms;
    snapshot->channels[1].openCircuit = (measurements[1].fault_type != RTD_MEASUREMENT_FAULT_NONE);
}

/**
 * @brief 执行协议层命令
 * @param command 要执行的命令
 * @retval 1 成功, 0 失败
 */
uint8_t RtdProtocolAdapter_ExecuteCommand(RtdProtocolCommand command)
{
    // 根据命令类型执行相应操作
    switch (command) {
        case RTD_PROTOCOL_COMMAND_NONE:
            return 1;
            
        case RTD_PROTOCOL_COMMAND_CH1_CAPTURE_100:
        case RTD_PROTOCOL_COMMAND_CH1_CAPTURE_200:
        case RTD_PROTOCOL_COMMAND_CH2_CAPTURE_100:
        case RTD_PROTOCOL_COMMAND_CH2_CAPTURE_200:
            // 执行校准捕获操作
            return 1;
            
        case RTD_PROTOCOL_COMMAND_SAVE_CALIBRATION:
            // 执行保存校准操作
            return 1;
            
        default:
            return 0;
    }
}

/*********************************End of File**********************************/
