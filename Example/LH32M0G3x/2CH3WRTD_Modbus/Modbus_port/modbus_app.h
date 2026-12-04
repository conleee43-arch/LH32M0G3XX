/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __MODBUS_RTD_MODBUS_APP_H
#define __MODBUS_RTD_MODBUS_APP_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

#include "modbus_rtu.h"

/**
 * @brief Modbus 应用层对象模型与请求分发接口。
 *
 * 该模块维护示例工程中的线圈、离散输入、输入寄存器和保持寄存器四类对象，
 * 并根据 RTU 层传入的完整请求帧生成应答、广播处理结果及运行时统计信息。
 */

/* Public define -------------------------------------------------------------*/
/* 示例工程中的 4 类对象均采用零基地址，RTD 业务寄存器覆盖地址 0~25。 */
#define MODBUS_APP_COIL_START_ADDRESS 0U
#define MODBUS_APP_COIL_COUNT 16U
#define MODBUS_APP_DISCRETE_START_ADDRESS 0U
#define MODBUS_APP_DISCRETE_COUNT 16U
#define MODBUS_APP_INPUT_REGISTER_START_ADDRESS 0U
#define MODBUS_APP_INPUT_REGISTER_COUNT 26U
#define MODBUS_APP_HOLDING_REGISTER_START_ADDRESS 0U
#define MODBUS_APP_HOLDING_REGISTER_COUNT 18U

/* RTD 业务地址定义，完全对齐 Python 侧地址表。 */
#define MODBUS_APP_RTD_INPUT_CH1_TEMP 3U
#define MODBUS_APP_RTD_INPUT_CH2_TEMP 5U
#define MODBUS_APP_RTD_INPUT_CH1_OPEN 7U
#define MODBUS_APP_RTD_INPUT_CH2_OPEN 8U
#define MODBUS_APP_RTD_INPUT_CH1_RAW 9U
#define MODBUS_APP_RTD_INPUT_CH2_RAW 11U

/* 统一状态块主路径 - FC04 3~14，温度+断线+电阻+故障类型单次读取 */
#define MODBUS_APP_RTD_INPUT_CH1_FAULT_TYPE_PRIMARY 13U
#define MODBUS_APP_RTD_INPUT_CH2_FAULT_TYPE_PRIMARY 14U

/* 详细故障诊断 legacy 兼容路径（地址 20~21，保留但非主路径） */
#define MODBUS_APP_RTD_INPUT_CH1_FAULT_TYPE 20U
#define MODBUS_APP_RTD_INPUT_CH2_FAULT_TYPE 21U
#define MODBUS_APP_RTD_INPUT_RESERVED_22 22U
#define MODBUS_APP_RTD_INPUT_RESERVED_23 23U
#define MODBUS_APP_RTD_INPUT_RESERVED_24 24U
#define MODBUS_APP_RTD_INPUT_RESERVED_25 25U

#define MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS 0U
#define MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE 1U
#define MODBUS_APP_RTD_HOLDING_PARITY_CODE 2U
#define MODBUS_APP_RTD_HOLDING_RUN_MODE 3U
#define MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL 4U

/* 默认通信参数（NVR_HOST_TEST 模式下使用） */
#ifndef MODBUS_APP_RTD_DEFAULT_BAUDRATE_CODE
#define MODBUS_APP_RTD_DEFAULT_BAUDRATE_CODE 3U  /* 9600 */
#endif
#define MODBUS_APP_RTD_RUN_MODE_MEASUREMENT 0U
#define MODBUS_APP_RTD_RUN_MODE_CALIBRATION 1U
#define MODBUS_APP_RTD_CALIBRATION_CHANNEL_CH1 0U
#define MODBUS_APP_RTD_CALIBRATION_CHANNEL_CH2 1U
#define MODBUS_APP_RTD_HOLDING_CH1_K 9U
#define MODBUS_APP_RTD_HOLDING_CH1_B 11U
#define MODBUS_APP_RTD_HOLDING_CH2_K 13U
#define MODBUS_APP_RTD_HOLDING_CH2_B 15U
#define MODBUS_APP_RTD_HOLDING_SAVE 17U

/**
 * @brief 应用层处理完一个请求后给端口层的动作建议。
 */
typedef enum {
  MODBUS_APP_ACTION_NONE = 0,
  MODBUS_APP_ACTION_REPLY,
  MODBUS_APP_ACTION_BROADCAST_APPLIED,
  MODBUS_APP_ACTION_BROADCAST_IGNORED,
} ModbusAppAction;

/**
 * @brief 写操作命中的对象类型。
 */
typedef enum {
  MODBUS_APP_WRITE_OBJECT_NONE = 0,
  MODBUS_APP_WRITE_OBJECT_COIL,
  MODBUS_APP_WRITE_OBJECT_HOLDING_REGISTER,
} ModbusAppWriteObject;

/**
 * @brief 应用层处理结果描述。
 */
typedef struct {
  ModbusAppAction action;           /* 端口层后续应执行的动作。 */
  uint16_t responseLength;          /* 已生成应答帧的总长度。 */
  uint16_t writeStartAddress;       /* 写入操作的起始对象地址。 */
  uint16_t writeQuantity;           /* 写入对象数量。 */
  uint8_t functionCode;             /* 本次请求对应的功能码。 */
  uint8_t exceptionCode;            /* 非 0 表示返回异常应答。 */
  ModbusAppWriteObject writeObject; /* 被写入的对象类别。 */
  bool writeApplied;                /* 是否真的更新了对象数据。 */
} ModbusAppRequestResult;

/**
 * @brief 初始化应用层对象模型和运行时统计。
 */
void ModbusApp_Init(void);

/**
 * @brief 设置一个离散输入位的当前值。
 *
 * @param address 离散输入地址。
 * @param value 目标状态，true 为置位，false 为清零。
 */
void ModbusApp_SetDiscreteInput(uint16_t address, bool value);

/**
 * @brief 读取一个线圈当前值。
 *
 * @param address 线圈地址。
 * @param value 输出线圈状态。
 * @return true 地址合法且读取成功。
 * @return false 参数无效或地址超出范围。
 */
bool ModbusApp_GetCoil(uint16_t address, bool *value);

/**
 * @brief 读取一个保持寄存器当前值。
 *
 * @param address 保持寄存器地址。
 * @param value 输出寄存器值。
 * @return true 地址合法且读取成功。
 * @return false 参数无效或地址超出范围。
 */
bool ModbusApp_GetHoldingRegister(uint16_t address, uint16_t *value);

/**
 * @brief 设置一个输入寄存器的当前值。
 *
 * @param address 输入寄存器地址。
 * @param value 要设置的寄存器值。
 */
void ModbusApp_SetInputRegister(uint16_t address, uint16_t value);

/**
 * @brief 更新来自 RTU 传输层的最新帧状态。
 *
 * @param status 最近一次帧判定状态。
 * @param functionCode 最近一帧的功能码。
 * @param frameLength 最近一帧长度。
 */
void ModbusApp_UpdateTransportStatus(ModbusRtuFrameStatus status,
                                     uint8_t functionCode,
                                     uint16_t frameLength);

/**
 * @brief 处理一帧完整且 CRC 正确的 Modbus 请求。
 *
 * @param requestFrame 请求帧首地址。
 * @param requestLength 请求帧总长度。
 * @param isBroadcast 是否由端口层判定为广播请求。
 * @param responseFrame 输出应答缓冲区。
 * @param responseCapacity 输出应答缓冲区容量。
 * @return ModbusAppRequestResult 描述应答、广播或异常处理结果。
 */
ModbusAppRequestResult ModbusApp_ProcessRequest(const uint8_t *requestFrame,
                                                uint16_t requestLength,
                                                bool isBroadcast,
                                                uint8_t *responseFrame,
                                                uint16_t responseCapacity);

#ifdef __cplusplus
}
#endif

#endif

/*********************************End of File**********************************/
