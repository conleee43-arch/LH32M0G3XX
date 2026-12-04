/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "modbus_app.h"
#include "Modbus_port.h"

#include <stddef.h>
#include <string.h>
#include "rtd_calibrate.h"
#include "rtd_utils.h"
#include "nvr/nvr_params.h"

#ifdef NVR_HOST_TEST
#define ModbusApp_LogPrintf(...) ((void)0)
#else
#include "log/log.h"
#define ModbusApp_LogPrintf(...) ((void)Log_Printf(__VA_ARGS__))
#endif

/* Private define ------------------------------------------------------------*/
/* 当前示例支持的 Modbus 功能码集合。 */
#define MODBUS_APP_FUNC_READ_COILS 0x01U
#define MODBUS_APP_FUNC_READ_DISCRETE_INPUTS 0x02U
#define MODBUS_APP_FUNC_READ_HOLDING_REGISTERS 0x03U
#define MODBUS_APP_FUNC_READ_INPUT_REGISTERS 0x04U
#define MODBUS_APP_FUNC_WRITE_SINGLE_COIL 0x05U
#define MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER 0x06U
#define MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS 0x0FU
#define MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS 0x10U
#define MODBUS_APP_FUNC_ERROR_MASK 0x80U

/* Modbus 标准异常码定义。 */
#define MODBUS_APP_EXCEPTION_ILLEGAL_FUNCTION 0x01U
#define MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS 0x02U
#define MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE 0x03U
#define MODBUS_APP_EXCEPTION_SERVER_DEVICE_FAILURE 0x04U

/* 单帧允许访问的最大对象数量，遵循常见 Modbus RTU 限制。 */
#define MODBUS_APP_MAX_READ_BITS 2000U
#define MODBUS_APP_MAX_READ_REGISTERS 125U
#define MODBUS_APP_MAX_WRITE_BITS 1968U
#define MODBUS_APP_MAX_WRITE_REGISTERS 123U

/* RTD 业务地址定义，完全对齐 Python 侧地址表。 */
#define MODBUS_APP_RTD_DEFAULT_DEVICE_ADDRESS 0x50U
#define MODBUS_APP_RTD_DEFAULT_BAUDRATE_CODE 3U
#define MODBUS_APP_RTD_DEFAULT_PARITY_CODE 0U
#define MODBUS_APP_RTD_MAX_BAUDRATE_CODE 9U
#define MODBUS_APP_RTD_MAX_PARITY_CODE 2U

#define MODBUS_APP_RTD_DEFAULT_INVALID_TEMPERATURE (-300.0f)
#define MODBUS_APP_RTD_DEFAULT_INVALID_RAW_RESISTANCE (-1.0f)
#define MODBUS_APP_RTD_DEFAULT_CH1_K 1.0f
#define MODBUS_APP_RTD_DEFAULT_CH1_B 0.0f
#define MODBUS_APP_RTD_DEFAULT_CH2_K 1.0f
#define MODBUS_APP_RTD_DEFAULT_CH2_B 0.0f

/* Private declaration -------------------------------------------------------*/
/* 以大端格式读取 Modbus 帧中的 16 位字段。 */
static uint16_t ModbusApp_ReadUInt16Be(const uint8_t *buffer);
/* 以大端格式写入 Modbus 帧中的 16 位字段。 */
static void ModbusApp_WriteUInt16Be(uint8_t *buffer, uint16_t value);
/* 从位图中读取一个对象状态位。 */
static bool ModbusApp_GetBit(const uint8_t *buffer, uint16_t address);
/* 向位图中写入一个对象状态位。 */
static void ModbusApp_SetBit(uint8_t *buffer, uint16_t address, bool value);
/* 构造统一初始化的请求处理结果对象。 */
static ModbusAppRequestResult ModbusApp_MakeResultTemplate(
  ModbusAppAction action, uint8_t functionCode, uint8_t exceptionCode);
/* 填写写操作的对象类型、起始地址和数量元数据。 */
static void ModbusApp_SetWriteMetadata(ModbusAppRequestResult *result,
                     ModbusAppWriteObject writeObject,
                     uint16_t writeStartAddress,
                     uint16_t writeQuantity);
/* 为正常应答补齐 CRC 并返回结果描述。 */
static ModbusAppRequestResult ModbusApp_MakeReply(uint8_t functionCode,
                                                  uint8_t *responseFrame,
                                                  uint16_t payloadLength);
/* 生成异常应答或广播忽略结果。 */
static ModbusAppRequestResult ModbusApp_MakeException(
    uint8_t deviceAddress, uint8_t functionCode, uint8_t exceptionCode,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity);
/* 处理 01/02 功能码对应的位对象读取请求。 */
static ModbusAppRequestResult ModbusApp_HandleReadBits(
    uint8_t deviceAddress, uint8_t functionCode, const uint8_t *requestFrame,
    uint16_t requestLength, bool isBroadcast, const uint8_t *bitBuffer,
    uint16_t startAddressBase, uint16_t itemCount, uint8_t *responseFrame,
    uint16_t responseCapacity);
/* 处理 03/04 功能码对应的寄存器读取请求。 */
static ModbusAppRequestResult ModbusApp_HandleReadRegisters(
    uint8_t deviceAddress, uint8_t functionCode, const uint8_t *requestFrame,
    uint16_t requestLength, bool isBroadcast, const uint16_t *registerBuffer,
    uint16_t startAddressBase, uint16_t itemCount, uint8_t *responseFrame,
    uint16_t responseCapacity);
/* 处理 05 单线圈写入请求。 */
static ModbusAppRequestResult ModbusApp_HandleWriteSingleCoil(
    uint8_t deviceAddress, const uint8_t *requestFrame, uint16_t requestLength,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity);
/* 处理 06 单保持寄存器写入请求。 */
static ModbusAppRequestResult ModbusApp_HandleWriteSingleRegister(
    uint8_t deviceAddress, const uint8_t *requestFrame, uint16_t requestLength,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity);
/* 处理 0F 多线圈写入请求。 */
static ModbusAppRequestResult ModbusApp_HandleWriteMultipleCoils(
    uint8_t deviceAddress, const uint8_t *requestFrame, uint16_t requestLength,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity);
/* 处理 10 多保持寄存器写入请求。 */
static ModbusAppRequestResult ModbusApp_HandleWriteMultipleRegisters(
    uint8_t deviceAddress, const uint8_t *requestFrame, uint16_t requestLength,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity);
/* 判断保持寄存器地址是否允许主站写入。 */
static bool ModbusApp_IsWritableHoldingRegister(uint16_t address);
/* 校验保持寄存器写入值是否满足 RTD 业务约束。 */
static uint8_t ModbusApp_ValidateHoldingRegisterValue(uint16_t address,
                                                      uint16_t value);
/* 写入保持寄存器，并触发命令寄存器对应的模拟副作用。
 * @return 0=成功, 非0=失败（失败时触发异常） */
static uint8_t ModbusApp_WriteHoldingRegister(uint16_t address, uint16_t value);
/* 载入 RTD 对外协议的默认寄存器值。 */
static void ModbusApp_ResetRtdDefaults(void);
/* 将 float 按 Python 约定的小端字节序镜像到输入寄存器。 */
static void ModbusApp_WriteFloatToInputRegisters(uint16_t startAddress,
                                                 float value);
/* 将 float 按 Python 约定的小端字节序镜像到保持寄存器。 */
static void ModbusApp_WriteFloatToHoldingRegisters(uint16_t startAddress,
                                                   float value);
/* 将保持寄存器中的 K/B 参数同步到运行时校准模块。 */
static void ModbusApp_SyncHoldingCalibrationParamsToRuntime(void);
/* 在关键校准参数写入完成时输出 UART0 诊断日志。 */
static void ModbusApp_LogCalibrationRuntimeUpdate(uint16_t address);
/* 判断地址是否属于 K/B 校准参数区。 */
static bool ModbusApp_IsCalibrationHoldingRegister(uint16_t address);
/* 判断地址是否属于通信配置寄存器区。 */
static bool ModbusApp_IsCommHoldingRegister(uint16_t address);
/* 将当前通信寄存器镜像持久化到 NVR，并在成功后请求延迟重配置。 */
static uint8_t ModbusApp_PersistCommHoldingRegisters(void);
/* 将通信寄存器镜像和 NVR RAM 镜像回滚到指定快照。 */
static void ModbusApp_RestoreCommHoldingRegisters(uint16_t slaveAddr,
                                                  uint16_t baudCode,
                                                  uint16_t parityCode);
/* 记录一次请求对运行时统计量的影响。 */
static void ModbusApp_NoteRequest(uint8_t functionCode, bool isBroadcast,
                                  bool isWriteOperation, uint8_t exceptionCode);

/* Private variable ----------------------------------------------------------*/
static uint16_t s_holdingRegisters[MODBUS_APP_HOLDING_REGISTER_COUNT];
static uint16_t s_inputRegisters[MODBUS_APP_INPUT_REGISTER_COUNT];
static uint8_t s_coilBits[(MODBUS_APP_COIL_COUNT + 7U) / 8U];
static uint8_t s_discreteBits[(MODBUS_APP_DISCRETE_COUNT + 7U) / 8U];

/* Functions -----------------------------------------------------------------*/
/* 初始化对象镜像，并装载 RTD 地址表默认值。 */
void ModbusApp_Init(void) {
  memset(s_holdingRegisters, 0, sizeof(s_holdingRegisters));
  memset(s_inputRegisters, 0, sizeof(s_inputRegisters));
  memset(s_coilBits, 0, sizeof(s_coilBits));
  memset(s_discreteBits, 0, sizeof(s_discreteBits));

  ModbusApp_ResetRtdDefaults();
}

/* 更新一个离散输入位。 */
void ModbusApp_SetDiscreteInput(uint16_t address, bool value) {
  if (address >= MODBUS_APP_DISCRETE_COUNT) {
    return;
  }

  ModbusApp_SetBit(s_discreteBits, address, value);
}

/* 按应用层对象地址读取线圈值，供日志输出和测试代码复用。 */
bool ModbusApp_GetCoil(uint16_t address, bool *value) {
  if ((value == NULL) || (address < MODBUS_APP_COIL_START_ADDRESS) ||
      (address >= (MODBUS_APP_COIL_START_ADDRESS + MODBUS_APP_COIL_COUNT))) {
    return false;
  }

  *value = ModbusApp_GetBit(
      s_coilBits, (uint16_t)(address - MODBUS_APP_COIL_START_ADDRESS));
  return true;
}

/* 按应用层对象地址读取保持寄存器值。 */
bool ModbusApp_GetHoldingRegister(uint16_t address, uint16_t *value) {
  if ((value == NULL) || (address < MODBUS_APP_HOLDING_REGISTER_START_ADDRESS) ||
      (address >= (MODBUS_APP_HOLDING_REGISTER_START_ADDRESS +
                   MODBUS_APP_HOLDING_REGISTER_COUNT))) {
    return false;
  }

  *value =
      s_holdingRegisters[address - MODBUS_APP_HOLDING_REGISTER_START_ADDRESS];
  return true;
}

/* 按应用层对象地址设置输入寄存器值。 */
void ModbusApp_SetInputRegister(uint16_t address, uint16_t value) {
  if (address < MODBUS_APP_INPUT_REGISTER_START_ADDRESS ||
      address >= (MODBUS_APP_INPUT_REGISTER_START_ADDRESS +
                  MODBUS_APP_INPUT_REGISTER_COUNT)) {
    return;
  }

  s_inputRegisters[address - MODBUS_APP_INPUT_REGISTER_START_ADDRESS] = value;
}

/* 当前版本不再把传输层状态投射到对外寄存器，仅保留接口兼容。 */
void ModbusApp_UpdateTransportStatus(ModbusRtuFrameStatus status,
                                     uint8_t functionCode,
                                     uint16_t frameLength) {
  (void)status;
  (void)functionCode;
  (void)frameLength;
}

/* 校验并分发一帧请求，根据功能码生成应答、广播结果或异常结果。 */
ModbusAppRequestResult ModbusApp_ProcessRequest(const uint8_t *requestFrame,
                                                uint16_t requestLength,
                                                bool isBroadcast,
                                                uint8_t *responseFrame,
                                                uint16_t responseCapacity) {
  ModbusAppRequestResult result =
      ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_NONE, 0U, 0U);
  uint8_t deviceAddress;
  uint8_t functionCode;
  bool requestIsBroadcast;

  if ((requestFrame == NULL) || (requestLength < MODBUS_RTU_MIN_FRAME_SIZE) ||
      (responseFrame == NULL) || (responseCapacity == 0U)) {
    return result;
  }

  if (!ModbusRtu_FrameHasValidCrc(requestFrame, requestLength)) {
    return result;
  }

  deviceAddress = requestFrame[0];
  functionCode = requestFrame[1];
  requestIsBroadcast = isBroadcast ||
                       (deviceAddress == MODBUS_RTU_BROADCAST_ADDRESS);

  result.functionCode = functionCode;

  switch (functionCode) {
  case MODBUS_APP_FUNC_READ_COILS:
    result = ModbusApp_HandleReadBits(
        deviceAddress, functionCode, requestFrame, requestLength,
        requestIsBroadcast, s_coilBits, MODBUS_APP_COIL_START_ADDRESS,
        MODBUS_APP_COIL_COUNT, responseFrame, responseCapacity);
    break;
  case MODBUS_APP_FUNC_READ_DISCRETE_INPUTS:
    result = ModbusApp_HandleReadBits(
        deviceAddress, functionCode, requestFrame, requestLength,
        requestIsBroadcast, s_discreteBits, MODBUS_APP_DISCRETE_START_ADDRESS,
        MODBUS_APP_DISCRETE_COUNT, responseFrame, responseCapacity);
    break;
  case MODBUS_APP_FUNC_READ_HOLDING_REGISTERS:
    result = ModbusApp_HandleReadRegisters(
        deviceAddress, functionCode, requestFrame, requestLength,
        requestIsBroadcast, s_holdingRegisters,
        MODBUS_APP_HOLDING_REGISTER_START_ADDRESS,
        MODBUS_APP_HOLDING_REGISTER_COUNT, responseFrame, responseCapacity);
    break;
  case MODBUS_APP_FUNC_READ_INPUT_REGISTERS:
    result = ModbusApp_HandleReadRegisters(
        deviceAddress, functionCode, requestFrame, requestLength,
        requestIsBroadcast, s_inputRegisters,
        MODBUS_APP_INPUT_REGISTER_START_ADDRESS,
        MODBUS_APP_INPUT_REGISTER_COUNT, responseFrame, responseCapacity);
    break;
  case MODBUS_APP_FUNC_WRITE_SINGLE_COIL:
    result = ModbusApp_HandleWriteSingleCoil(deviceAddress, requestFrame,
                                             requestLength, requestIsBroadcast,
                                             responseFrame, responseCapacity);
    break;
  case MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER:
    result = ModbusApp_HandleWriteSingleRegister(
        deviceAddress, requestFrame, requestLength, requestIsBroadcast,
        responseFrame, responseCapacity);
    break;
  case MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS:
    result = ModbusApp_HandleWriteMultipleCoils(deviceAddress, requestFrame,
                                                requestLength,
                                                requestIsBroadcast,
                                                responseFrame,
                                                responseCapacity);
    break;
  case MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS:
    result = ModbusApp_HandleWriteMultipleRegisters(
        deviceAddress, requestFrame, requestLength, requestIsBroadcast,
        responseFrame, responseCapacity);
    break;
  default:
    result = ModbusApp_MakeException(
        deviceAddress, functionCode, MODBUS_APP_EXCEPTION_ILLEGAL_FUNCTION,
        requestIsBroadcast, responseFrame, responseCapacity);
    break;
  }

  return result;
}

static uint16_t ModbusApp_ReadUInt16Be(const uint8_t *buffer) {
  return (uint16_t)(((uint16_t)buffer[0] << 8) | buffer[1]);
}

static ModbusAppRequestResult ModbusApp_MakeResultTemplate(
    ModbusAppAction action, uint8_t functionCode, uint8_t exceptionCode) {
  ModbusAppRequestResult result;

  result.action = action;
  result.responseLength = 0U;
  result.writeStartAddress = 0U;
  result.writeQuantity = 0U;
  result.functionCode = functionCode;
  result.exceptionCode = exceptionCode;
  result.writeObject = MODBUS_APP_WRITE_OBJECT_NONE;
  result.writeApplied = false;
  return result;
}

static void ModbusApp_SetWriteMetadata(ModbusAppRequestResult *result,
                                       ModbusAppWriteObject writeObject,
                                       uint16_t writeStartAddress,
                                       uint16_t writeQuantity) {
  if (result == NULL) {
    return;
  }

  result->writeObject = writeObject;
  result->writeStartAddress = writeStartAddress;
  result->writeQuantity = writeQuantity;
  result->writeApplied = true;
}

static void ModbusApp_WriteUInt16Be(uint8_t *buffer, uint16_t value) {
  buffer[0] = (uint8_t)(value >> 8);
  buffer[1] = (uint8_t)(value & 0x00FFU);
}

static bool ModbusApp_GetBit(const uint8_t *buffer, uint16_t address) {
  return (buffer[address / 8U] & (uint8_t)(1U << (address % 8U))) != 0U;
}

static void ModbusApp_SetBit(uint8_t *buffer, uint16_t address, bool value) {
  uint8_t mask = (uint8_t)(1U << (address % 8U));

  if (value) {
    buffer[address / 8U] |= mask;
  } else {
    buffer[address / 8U] &= (uint8_t)(~mask);
  }
}

static void ModbusApp_ResetRtdDefaults(void) {
  float ch1Gain;
  float ch1Offset;
  float ch2Gain;
  float ch2Offset;

  /* 从 NVR RAM 镜像读取通信配置 */
  s_holdingRegisters[MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS] =
      NVR_GetSlaveAddr();
  s_holdingRegisters[MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE] =
      NVR_GetBaudCode();
  s_holdingRegisters[MODBUS_APP_RTD_HOLDING_PARITY_CODE] =
      NVR_GetParityCode();
  s_holdingRegisters[MODBUS_APP_RTD_HOLDING_RUN_MODE] =
      MODBUS_APP_RTD_RUN_MODE_MEASUREMENT;
  s_holdingRegisters[MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL] =
      MODBUS_APP_RTD_CALIBRATION_CHANNEL_CH1;

  ModbusApp_WriteFloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH1_TEMP,
                                       MODBUS_APP_RTD_DEFAULT_INVALID_TEMPERATURE);
  ModbusApp_WriteFloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH2_TEMP,
                                       MODBUS_APP_RTD_DEFAULT_INVALID_TEMPERATURE);
  s_inputRegisters[MODBUS_APP_RTD_INPUT_CH1_OPEN] = 0U;
  s_inputRegisters[MODBUS_APP_RTD_INPUT_CH2_OPEN] = 0U;
  ModbusApp_WriteFloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH1_RAW,
                                       MODBUS_APP_RTD_DEFAULT_INVALID_RAW_RESISTANCE);
  ModbusApp_WriteFloatToInputRegisters(MODBUS_APP_RTD_INPUT_CH2_RAW,
                                       MODBUS_APP_RTD_DEFAULT_INVALID_RAW_RESISTANCE);

  RtdCalibrate_GetParams(0U, &ch1Gain, &ch1Offset);
  RtdCalibrate_GetParams(1U, &ch2Gain, &ch2Offset);
  ModbusApp_WriteFloatToHoldingRegisters(MODBUS_APP_RTD_HOLDING_CH1_K, ch1Gain);
  ModbusApp_WriteFloatToHoldingRegisters(MODBUS_APP_RTD_HOLDING_CH1_B, ch1Offset);
  ModbusApp_WriteFloatToHoldingRegisters(MODBUS_APP_RTD_HOLDING_CH2_K, ch2Gain);
  ModbusApp_WriteFloatToHoldingRegisters(MODBUS_APP_RTD_HOLDING_CH2_B, ch2Offset);
  s_holdingRegisters[MODBUS_APP_RTD_HOLDING_SAVE] = 0U;
}

static void ModbusApp_WriteFloatToInputRegisters(uint16_t startAddress,
                                                 float value) {
  uint16_t firstWord;
  uint16_t secondWord;

  if ((startAddress + 1U) >= MODBUS_APP_INPUT_REGISTER_COUNT) {
    return;
  }

  RtdUtils_FloatToRegisterWords(value, &firstWord, &secondWord);
  s_inputRegisters[startAddress] = firstWord;
  s_inputRegisters[startAddress + 1U] = secondWord;
}

static void ModbusApp_WriteFloatToHoldingRegisters(uint16_t startAddress,
                                                   float value) {
  uint16_t firstWord;
  uint16_t secondWord;

  if ((startAddress + 1U) >= MODBUS_APP_HOLDING_REGISTER_COUNT) {
    return;
  }

  RtdUtils_FloatToRegisterWords(value, &firstWord, &secondWord);
  s_holdingRegisters[startAddress] = firstWord;
  s_holdingRegisters[startAddress + 1U] = secondWord;
}

static void ModbusApp_SyncHoldingCalibrationParamsToRuntime(void) {
  float ch1Gain = RtdUtils_RegisterWordsToFloat(
      s_holdingRegisters[MODBUS_APP_RTD_HOLDING_CH1_K],
      s_holdingRegisters[MODBUS_APP_RTD_HOLDING_CH1_K + 1U]);
  float ch1Offset = RtdUtils_RegisterWordsToFloat(
      s_holdingRegisters[MODBUS_APP_RTD_HOLDING_CH1_B],
      s_holdingRegisters[MODBUS_APP_RTD_HOLDING_CH1_B + 1U]);
  float ch2Gain = RtdUtils_RegisterWordsToFloat(
      s_holdingRegisters[MODBUS_APP_RTD_HOLDING_CH2_K],
      s_holdingRegisters[MODBUS_APP_RTD_HOLDING_CH2_K + 1U]);
  float ch2Offset = RtdUtils_RegisterWordsToFloat(
      s_holdingRegisters[MODBUS_APP_RTD_HOLDING_CH2_B],
      s_holdingRegisters[MODBUS_APP_RTD_HOLDING_CH2_B + 1U]);

  RtdCalibrate_SetParams(0U, ch1Gain, ch1Offset);
  RtdCalibrate_SetParams(1U, ch2Gain, ch2Offset);
}

static void ModbusApp_LogCalibrationRuntimeUpdate(uint16_t address) {
  if (address == (MODBUS_APP_RTD_HOLDING_CH1_B + 1U)) {
    ModbusApp_LogPrintf("CAL: CH1 K/B updated in RAM\r\n");
  } else if (address == (MODBUS_APP_RTD_HOLDING_CH2_B + 1U)) {
    ModbusApp_LogPrintf("CAL: CH2 K/B updated in RAM\r\n");
  }
}

static bool ModbusApp_IsCalibrationHoldingRegister(uint16_t address) {
  return (address >= MODBUS_APP_RTD_HOLDING_CH1_K) &&
         (address <= (MODBUS_APP_RTD_HOLDING_CH2_B + 1U));
}

static bool ModbusApp_IsCommHoldingRegister(uint16_t address) {
  return (address == MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS) ||
         (address == MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE) ||
         (address == MODBUS_APP_RTD_HOLDING_PARITY_CODE);
}

static uint8_t ModbusApp_PersistCommHoldingRegisters(void) {
  uint16_t slaveAddr = s_holdingRegisters[MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS];
  uint16_t baudCode = s_holdingRegisters[MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE];
  uint16_t parityCode = s_holdingRegisters[MODBUS_APP_RTD_HOLDING_PARITY_CODE];

  NVR_SetSlaveAddr(slaveAddr);
  NVR_SetBaudCode(baudCode);
  NVR_SetParityCode(parityCode);

  if (NVR_Save() == 0U) {
    return MODBUS_APP_EXCEPTION_SERVER_DEVICE_FAILURE;
  }

  ModbusPort_RequestCommReconfig(slaveAddr, baudCode, parityCode);
  return 0U;
}

static void ModbusApp_RestoreCommHoldingRegisters(uint16_t slaveAddr,
                                                  uint16_t baudCode,
                                                  uint16_t parityCode) {
  s_holdingRegisters[MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS] = slaveAddr;
  s_holdingRegisters[MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE] = baudCode;
  s_holdingRegisters[MODBUS_APP_RTD_HOLDING_PARITY_CODE] = parityCode;

  NVR_SetSlaveAddr(slaveAddr);
  NVR_SetBaudCode(baudCode);
  NVR_SetParityCode(parityCode);
}

static ModbusAppRequestResult ModbusApp_MakeReply(uint8_t functionCode,
                                                  uint8_t *responseFrame,
                                                  uint16_t payloadLength) {
  ModbusAppRequestResult result =
      ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_REPLY, functionCode, 0U);
  uint16_t crcValue;

  crcValue = ModbusRtu_CalculateCrc16(responseFrame, payloadLength);
  responseFrame[payloadLength] = (uint8_t)(crcValue & 0x00FFU);
  responseFrame[payloadLength + 1U] = (uint8_t)(crcValue >> 8);
  result.responseLength = (uint16_t)(payloadLength + 2U);
  return result;
}

static ModbusAppRequestResult ModbusApp_MakeException(
    uint8_t deviceAddress, uint8_t functionCode, uint8_t exceptionCode,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity) {
  ModbusAppRequestResult result = ModbusApp_MakeResultTemplate(
      MODBUS_APP_ACTION_NONE, functionCode, exceptionCode);

  ModbusApp_NoteRequest(functionCode, isBroadcast, false, exceptionCode);
  if (isBroadcast) {
    result.action = MODBUS_APP_ACTION_BROADCAST_IGNORED;
    return result;
  }

  if (responseCapacity < 5U) {
    return result;
  }

  responseFrame[0] = deviceAddress;
  responseFrame[1] = (uint8_t)(functionCode | MODBUS_APP_FUNC_ERROR_MASK);
  responseFrame[2] = exceptionCode;
  /* 使用异常功能码 (0x06 | 0x80 = 0x86) 构造响应 */
  result = ModbusApp_MakeReply((uint8_t)(functionCode | MODBUS_APP_FUNC_ERROR_MASK),
                               responseFrame, 3U);
  result.exceptionCode = exceptionCode;
  return result;
}

static ModbusAppRequestResult ModbusApp_HandleReadBits(
    uint8_t deviceAddress, uint8_t functionCode, const uint8_t *requestFrame,
    uint16_t requestLength, bool isBroadcast, const uint8_t *bitBuffer,
    uint16_t startAddressBase, uint16_t itemCount, uint8_t *responseFrame,
    uint16_t responseCapacity) {
  uint16_t startAddress;
  uint16_t quantity;
  uint16_t byteCount;
  uint16_t offset;

  if (requestLength != 8U) {
    return ModbusApp_MakeException(deviceAddress, functionCode,
                                   MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE,
                                   isBroadcast, responseFrame,
                                   responseCapacity);
  }

  startAddress = ModbusApp_ReadUInt16Be(&requestFrame[2]);
  quantity = ModbusApp_ReadUInt16Be(&requestFrame[4]);
  if ((quantity == 0U) || (quantity > MODBUS_APP_MAX_READ_BITS)) {
    return ModbusApp_MakeException(deviceAddress, functionCode,
                                   MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE,
                                   isBroadcast, responseFrame,
                                   responseCapacity);
  }

  if ((startAddress < startAddressBase) ||
      (((uint32_t)startAddress + quantity) >
       ((uint32_t)startAddressBase + itemCount))) {
    return ModbusApp_MakeException(deviceAddress, functionCode,
                                   MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS,
                                   isBroadcast, responseFrame,
                                   responseCapacity);
  }

  if (isBroadcast) {
    ModbusApp_NoteRequest(functionCode, true, false, 0U);
    return ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_BROADCAST_IGNORED,
                                        functionCode, 0U);
  }

  byteCount = (uint16_t)((quantity + 7U) / 8U);
  if (responseCapacity < (uint16_t)(5U + byteCount)) {
    return ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_NONE, functionCode,
                                        0U);
  }

  responseFrame[0] = deviceAddress;
  responseFrame[1] = functionCode;
  responseFrame[2] = (uint8_t)byteCount;
  memset(&responseFrame[3], 0, byteCount);
  for (offset = 0U; offset < quantity; offset++) {
    if (ModbusApp_GetBit(bitBuffer, (uint16_t)(startAddress - startAddressBase +
                                               offset))) {
      responseFrame[3U + (offset / 8U)] |= (uint8_t)(1U << (offset % 8U));
    }
  }

  ModbusApp_NoteRequest(functionCode, false, false, 0U);
  return ModbusApp_MakeReply(functionCode, responseFrame,
                             (uint16_t)(3U + byteCount));
}

static ModbusAppRequestResult ModbusApp_HandleReadRegisters(
    uint8_t deviceAddress, uint8_t functionCode, const uint8_t *requestFrame,
    uint16_t requestLength, bool isBroadcast, const uint16_t *registerBuffer,
    uint16_t startAddressBase, uint16_t itemCount, uint8_t *responseFrame,
    uint16_t responseCapacity) {
  uint16_t startAddress;
  uint16_t quantity;
  uint16_t offset;
  uint16_t byteCount;

  if (requestLength != 8U) {
    return ModbusApp_MakeException(deviceAddress, functionCode,
                                   MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE,
                                   isBroadcast, responseFrame,
                                   responseCapacity);
  }

  startAddress = ModbusApp_ReadUInt16Be(&requestFrame[2]);
  quantity = ModbusApp_ReadUInt16Be(&requestFrame[4]);
  if ((quantity == 0U) || (quantity > MODBUS_APP_MAX_READ_REGISTERS)) {
    return ModbusApp_MakeException(deviceAddress, functionCode,
                                   MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE,
                                   isBroadcast, responseFrame,
                                   responseCapacity);
  }

  if ((startAddress < startAddressBase) ||
      (((uint32_t)startAddress + quantity) >
       ((uint32_t)startAddressBase + itemCount))) {
    return ModbusApp_MakeException(deviceAddress, functionCode,
                                   MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS,
                                   isBroadcast, responseFrame,
                                   responseCapacity);
  }

  if (isBroadcast) {
    ModbusApp_NoteRequest(functionCode, true, false, 0U);
    return ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_BROADCAST_IGNORED,
                                        functionCode, 0U);
  }

  byteCount = (uint16_t)(quantity * 2U);
  if (responseCapacity < (uint16_t)(5U + byteCount)) {
    return ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_NONE, functionCode,
                                        0U);
  }

  responseFrame[0] = deviceAddress;
  responseFrame[1] = functionCode;
  responseFrame[2] = (uint8_t)byteCount;
  for (offset = 0U; offset < quantity; offset++) {
    ModbusApp_WriteUInt16Be(&responseFrame[3U + (offset * 2U)],
                            registerBuffer[startAddress - startAddressBase +
                                           offset]);
  }

  ModbusApp_NoteRequest(functionCode, false, false, 0U);
  return ModbusApp_MakeReply(functionCode, responseFrame,
                             (uint16_t)(3U + byteCount));
}

static ModbusAppRequestResult ModbusApp_HandleWriteSingleCoil(
    uint8_t deviceAddress, const uint8_t *requestFrame, uint16_t requestLength,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity) {
  uint16_t coilAddress;
  uint16_t coilValue;
  ModbusAppRequestResult result;

  if (requestLength != 8U) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_SINGLE_COIL,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE, isBroadcast, responseFrame,
        responseCapacity);
  }

  coilAddress = ModbusApp_ReadUInt16Be(&requestFrame[2]);
  coilValue = ModbusApp_ReadUInt16Be(&requestFrame[4]);
  if ((coilAddress < MODBUS_APP_COIL_START_ADDRESS) ||
      (coilAddress >=
       (MODBUS_APP_COIL_START_ADDRESS + MODBUS_APP_COIL_COUNT))) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_SINGLE_COIL,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS, isBroadcast, responseFrame,
        responseCapacity);
  }

  if ((coilValue != 0xFF00U) && (coilValue != 0x0000U)) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_SINGLE_COIL,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE, isBroadcast, responseFrame,
        responseCapacity);
  }

  ModbusApp_SetBit(s_coilBits, (uint16_t)(coilAddress - MODBUS_APP_COIL_START_ADDRESS),
                   coilValue == 0xFF00U);
  ModbusApp_NoteRequest(MODBUS_APP_FUNC_WRITE_SINGLE_COIL, isBroadcast, true,
                        0U);
  if (isBroadcast) {
    result = ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_BROADCAST_APPLIED,
                                          MODBUS_APP_FUNC_WRITE_SINGLE_COIL,
                                          0U);
    ModbusApp_SetWriteMetadata(&result, MODBUS_APP_WRITE_OBJECT_COIL,
                               coilAddress, 1U);
    return result;
  }

  if (responseCapacity < 8U) {
    return ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_NONE,
                                        MODBUS_APP_FUNC_WRITE_SINGLE_COIL,
                                        0U);
  }

  memcpy(responseFrame, requestFrame, 6U);
  result = ModbusApp_MakeReply(MODBUS_APP_FUNC_WRITE_SINGLE_COIL, responseFrame,
                               6U);
  ModbusApp_SetWriteMetadata(&result, MODBUS_APP_WRITE_OBJECT_COIL,
                             coilAddress, 1U);
  return result;
}

static ModbusAppRequestResult ModbusApp_HandleWriteSingleRegister(
    uint8_t deviceAddress, const uint8_t *requestFrame, uint16_t requestLength,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity) {
  uint16_t registerAddress;
  uint16_t registerValue;
  uint16_t oldSlaveAddr = 0U;
  uint16_t oldBaudCode = 0U;
  uint16_t oldParityCode = 0U;
  uint8_t exceptionCode;
  bool persistCommConfig;
  ModbusAppRequestResult result;

  if (requestLength != 8U) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE, isBroadcast, responseFrame,
        responseCapacity);
  }

  registerAddress = ModbusApp_ReadUInt16Be(&requestFrame[2]);
  registerValue = ModbusApp_ReadUInt16Be(&requestFrame[4]);
  if ((registerAddress < MODBUS_APP_HOLDING_REGISTER_START_ADDRESS) ||
      (registerAddress >= (MODBUS_APP_HOLDING_REGISTER_START_ADDRESS +
                           MODBUS_APP_HOLDING_REGISTER_COUNT))) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS, isBroadcast, responseFrame,
        responseCapacity);
  }

  if (!ModbusApp_IsWritableHoldingRegister(registerAddress)) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS, isBroadcast, responseFrame,
        responseCapacity);
  }

  exceptionCode =
      ModbusApp_ValidateHoldingRegisterValue(registerAddress, registerValue);
  if (exceptionCode != 0U) {
    return ModbusApp_MakeException(deviceAddress,
                                   MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER,
                                   exceptionCode, isBroadcast, responseFrame,
                                   responseCapacity);
  }

  persistCommConfig = ModbusApp_IsCommHoldingRegister(registerAddress);
  if (persistCommConfig) {
    oldSlaveAddr = s_holdingRegisters[MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS];
    oldBaudCode = s_holdingRegisters[MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE];
    oldParityCode = s_holdingRegisters[MODBUS_APP_RTD_HOLDING_PARITY_CODE];
  }

  exceptionCode = ModbusApp_WriteHoldingRegister(registerAddress, registerValue);
  if (exceptionCode != 0U) {
    return ModbusApp_MakeException(deviceAddress,
                                   MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER,
                                   MODBUS_APP_EXCEPTION_SERVER_DEVICE_FAILURE,
                                   isBroadcast, responseFrame,
                                   responseCapacity);
  }

  if (persistCommConfig) {
    exceptionCode = ModbusApp_PersistCommHoldingRegisters();
    if (exceptionCode != 0U) {
      ModbusApp_RestoreCommHoldingRegisters(oldSlaveAddr, oldBaudCode,
                                            oldParityCode);
      return ModbusApp_MakeException(
          deviceAddress, MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER,
          MODBUS_APP_EXCEPTION_SERVER_DEVICE_FAILURE, isBroadcast,
          responseFrame, responseCapacity);
    }
  }

  ModbusApp_NoteRequest(MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER, isBroadcast,
                        true, 0U);
  if (isBroadcast) {
    result = ModbusApp_MakeResultTemplate(
        MODBUS_APP_ACTION_BROADCAST_APPLIED,
        MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER, 0U);
    ModbusApp_SetWriteMetadata(&result,
                               MODBUS_APP_WRITE_OBJECT_HOLDING_REGISTER,
                               registerAddress, 1U);
    return result;
  }

  if (responseCapacity < 8U) {
    return ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_NONE,
                                        MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER,
                                        0U);
  }

  memcpy(responseFrame, requestFrame, 6U);
  result = ModbusApp_MakeReply(MODBUS_APP_FUNC_WRITE_SINGLE_REGISTER,
                               responseFrame, 6U);
  ModbusApp_SetWriteMetadata(&result,
                             MODBUS_APP_WRITE_OBJECT_HOLDING_REGISTER,
                             registerAddress, 1U);
  return result;
}

static ModbusAppRequestResult ModbusApp_HandleWriteMultipleCoils(
    uint8_t deviceAddress, const uint8_t *requestFrame, uint16_t requestLength,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity) {
  uint16_t startAddress;
  uint16_t quantity;
  uint16_t offset;
  uint8_t byteCount;
  ModbusAppRequestResult result;

  if (requestLength < 9U) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE, isBroadcast, responseFrame,
        responseCapacity);
  }

  startAddress = ModbusApp_ReadUInt16Be(&requestFrame[2]);
  quantity = ModbusApp_ReadUInt16Be(&requestFrame[4]);
  byteCount = requestFrame[6];
  if ((quantity == 0U) || (quantity > MODBUS_APP_MAX_WRITE_BITS) ||
      (byteCount != (uint8_t)((quantity + 7U) / 8U)) ||
      (requestLength != (uint16_t)(9U + byteCount))) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE, isBroadcast, responseFrame,
        responseCapacity);
  }

  if ((startAddress < MODBUS_APP_COIL_START_ADDRESS) ||
      (((uint32_t)startAddress + quantity) >
       ((uint32_t)MODBUS_APP_COIL_START_ADDRESS + MODBUS_APP_COIL_COUNT))) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS, isBroadcast, responseFrame,
        responseCapacity);
  }

  for (offset = 0U; offset < quantity; offset++) {
    ModbusApp_SetBit(s_coilBits,
                     (uint16_t)(startAddress - MODBUS_APP_COIL_START_ADDRESS +
                                offset),
                     (requestFrame[7U + (offset / 8U)] &
                      (uint8_t)(1U << (offset % 8U))) != 0U);
  }

  ModbusApp_NoteRequest(MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS, isBroadcast,
                        true, 0U);
  if (isBroadcast) {
    result = ModbusApp_MakeResultTemplate(
        MODBUS_APP_ACTION_BROADCAST_APPLIED,
        MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS, 0U);
    ModbusApp_SetWriteMetadata(&result, MODBUS_APP_WRITE_OBJECT_COIL,
                               startAddress, quantity);
    return result;
  }

  if (responseCapacity < 8U) {
    return ModbusApp_MakeResultTemplate(MODBUS_APP_ACTION_NONE,
                                        MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS,
                                        0U);
  }

  responseFrame[0] = deviceAddress;
  responseFrame[1] = MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS;
  memcpy(&responseFrame[2], &requestFrame[2], 4U);
  result = ModbusApp_MakeReply(MODBUS_APP_FUNC_WRITE_MULTIPLE_COILS,
                               responseFrame, 6U);
  ModbusApp_SetWriteMetadata(&result, MODBUS_APP_WRITE_OBJECT_COIL,
                             startAddress, quantity);
  return result;
}

static ModbusAppRequestResult ModbusApp_HandleWriteMultipleRegisters(
    uint8_t deviceAddress, const uint8_t *requestFrame, uint16_t requestLength,
    bool isBroadcast, uint8_t *responseFrame, uint16_t responseCapacity) {
  uint16_t startAddress;
  uint16_t quantity;
  uint16_t offset;
  uint16_t currentAddress;
  uint16_t currentValue;
  uint16_t oldSlaveAddr = 0U;
  uint16_t oldBaudCode = 0U;
  uint16_t oldParityCode = 0U;
  uint8_t byteCount;
  uint8_t exceptionCode;
  bool persistCommConfig = false;
  ModbusAppRequestResult result;

  if (requestLength < 9U) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE, isBroadcast, responseFrame,
        responseCapacity);
  }

  startAddress = ModbusApp_ReadUInt16Be(&requestFrame[2]);
  quantity = ModbusApp_ReadUInt16Be(&requestFrame[4]);
  byteCount = requestFrame[6];
  if ((quantity == 0U) || (quantity > MODBUS_APP_MAX_WRITE_REGISTERS) ||
      (byteCount != (uint8_t)(quantity * 2U)) ||
      (requestLength != (uint16_t)(9U + byteCount))) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE, isBroadcast, responseFrame,
        responseCapacity);
  }

  if ((startAddress < MODBUS_APP_HOLDING_REGISTER_START_ADDRESS) ||
      (((uint32_t)startAddress + quantity) >
       ((uint32_t)MODBUS_APP_HOLDING_REGISTER_START_ADDRESS +
        MODBUS_APP_HOLDING_REGISTER_COUNT))) {
    return ModbusApp_MakeException(
        deviceAddress, MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS,
        MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS, isBroadcast, responseFrame,
        responseCapacity);
  }

  for (offset = 0U; offset < quantity; offset++) {
    currentAddress = (uint16_t)(startAddress + offset);
    currentValue = ModbusApp_ReadUInt16Be(&requestFrame[7U + (offset * 2U)]);

    if (!ModbusApp_IsWritableHoldingRegister(currentAddress)) {
      return ModbusApp_MakeException(
          deviceAddress, MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS,
          MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS, isBroadcast,
          responseFrame, responseCapacity);
    }

    exceptionCode =
        ModbusApp_ValidateHoldingRegisterValue(currentAddress, currentValue);
    if (exceptionCode != 0U) {
      return ModbusApp_MakeException(deviceAddress,
                                     MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS,
                                     exceptionCode, isBroadcast, responseFrame,
                                     responseCapacity);
    }

    persistCommConfig =
        persistCommConfig || ModbusApp_IsCommHoldingRegister(currentAddress);
  }

  if (persistCommConfig) {
    oldSlaveAddr = s_holdingRegisters[MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS];
    oldBaudCode = s_holdingRegisters[MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE];
    oldParityCode = s_holdingRegisters[MODBUS_APP_RTD_HOLDING_PARITY_CODE];
  }

  for (offset = 0U; offset < quantity; offset++) {
    currentAddress = (uint16_t)(startAddress + offset);
    currentValue = ModbusApp_ReadUInt16Be(&requestFrame[7U + (offset * 2U)]);
    exceptionCode = ModbusApp_WriteHoldingRegister(currentAddress, currentValue);
    if (exceptionCode != 0U) {
      return ModbusApp_MakeException(deviceAddress,
                                     MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS,
                                     MODBUS_APP_EXCEPTION_SERVER_DEVICE_FAILURE,
                                     isBroadcast, responseFrame,
                                     responseCapacity);
    }
  }

  if (persistCommConfig) {
    exceptionCode = ModbusApp_PersistCommHoldingRegisters();
    if (exceptionCode != 0U) {
      ModbusApp_RestoreCommHoldingRegisters(oldSlaveAddr, oldBaudCode,
                                            oldParityCode);
      return ModbusApp_MakeException(
          deviceAddress, MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS,
          MODBUS_APP_EXCEPTION_SERVER_DEVICE_FAILURE, isBroadcast,
          responseFrame, responseCapacity);
    }
  }

  ModbusApp_NoteRequest(MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS, isBroadcast,
                        true, 0U);
  if (isBroadcast) {
    result = ModbusApp_MakeResultTemplate(
        MODBUS_APP_ACTION_BROADCAST_APPLIED,
        MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS, 0U);
    ModbusApp_SetWriteMetadata(&result,
                               MODBUS_APP_WRITE_OBJECT_HOLDING_REGISTER,
                               startAddress, quantity);
    return result;
  }

  if (responseCapacity < 8U) {
    return ModbusApp_MakeResultTemplate(
        MODBUS_APP_ACTION_NONE, MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS, 0U);
  }

  responseFrame[0] = deviceAddress;
  responseFrame[1] = MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS;
  memcpy(&responseFrame[2], &requestFrame[2], 4U);
  result = ModbusApp_MakeReply(MODBUS_APP_FUNC_WRITE_MULTIPLE_REGISTERS,
                               responseFrame, 6U);
  ModbusApp_SetWriteMetadata(&result,
                             MODBUS_APP_WRITE_OBJECT_HOLDING_REGISTER,
                             startAddress, quantity);
  return result;
}

static bool ModbusApp_IsWritableHoldingRegister(uint16_t address) {
  switch (address) {
  case MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS:
  case MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE:
  case MODBUS_APP_RTD_HOLDING_PARITY_CODE:
  case MODBUS_APP_RTD_HOLDING_RUN_MODE:
  case MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL:
  case MODBUS_APP_RTD_HOLDING_SAVE:
    return true;
  default:
    return ModbusApp_IsCalibrationHoldingRegister(address);
  }
}

static uint8_t ModbusApp_ValidateHoldingRegisterValue(uint16_t address,
                                                      uint16_t value) {
  switch (address) {
  case MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS:
    return ((value >= 1U) && (value <= 247U))
               ? 0U
               : MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE;
  case MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE:
    return (value <= MODBUS_APP_RTD_MAX_BAUDRATE_CODE)
               ? 0U
               : MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE;
  case MODBUS_APP_RTD_HOLDING_PARITY_CODE:
    return (value <= MODBUS_APP_RTD_MAX_PARITY_CODE)
               ? 0U
               : MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE;
  case MODBUS_APP_RTD_HOLDING_RUN_MODE:
    return ((value == MODBUS_APP_RTD_RUN_MODE_MEASUREMENT) ||
            (value == MODBUS_APP_RTD_RUN_MODE_CALIBRATION))
               ? 0U
               : MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE;
  case MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL:
    return ((value == MODBUS_APP_RTD_CALIBRATION_CHANNEL_CH1) ||
            (value == MODBUS_APP_RTD_CALIBRATION_CHANNEL_CH2))
               ? 0U
               : MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE;
  case MODBUS_APP_RTD_HOLDING_SAVE:
    return (value == 1U) ? 0U : MODBUS_APP_EXCEPTION_ILLEGAL_DATA_VALUE;
  default:
    return ModbusApp_IsCalibrationHoldingRegister(address)
               ? 0U
               : MODBUS_APP_EXCEPTION_ILLEGAL_DATA_ADDRESS;
  }
}

static uint8_t ModbusApp_WriteHoldingRegister(uint16_t address, uint16_t value) {
  s_holdingRegisters[address] = value;

  if (ModbusApp_IsCalibrationHoldingRegister(address)) {
    ModbusApp_SyncHoldingCalibrationParamsToRuntime();
    ModbusApp_LogCalibrationRuntimeUpdate(address);
    return 0U;
  }

  /* 通信配置寄存器 (0/1/2)：由请求处理层在整帧完成后统一持久化并申请重配置。 */
  if (ModbusApp_IsCommHoldingRegister(address)) {
    return 0U;
  }

  if (address == MODBUS_APP_RTD_HOLDING_RUN_MODE) {
    ModbusApp_LogPrintf("CAL: run mode=%u (%s)\r\n",
                        (unsigned)value,
                        (value == MODBUS_APP_RTD_RUN_MODE_CALIBRATION)
                            ? "calibration"
                            : "measurement");
    return 0U;
  }

  if (address == MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL) {
    ModbusApp_LogPrintf("CAL: selected channel=RTD%u\r\n",
                        (unsigned)(value + 1U));
    return 0U;
  }

  /* 保存寄存器 (17)：触发 NVR 保存，成功后回零 */
  if ((address == MODBUS_APP_RTD_HOLDING_SAVE) && (value == 1U)) {
    ModbusApp_LogPrintf("CAL: saving K/B params to NVR\r\n");
    uint8_t saveResult = RtdCalibrate_Save();
    if (saveResult != 0U) {
      s_holdingRegisters[MODBUS_APP_RTD_HOLDING_SAVE] = 0U;
      ModbusApp_LogPrintf("CAL: NVR save OK\r\n");
      return 0U;
    }
    ModbusApp_LogPrintf("CAL: NVR save failed\r\n");
    return MODBUS_APP_EXCEPTION_SERVER_DEVICE_FAILURE;
  }

  return 0U;
}

static void ModbusApp_NoteRequest(uint8_t functionCode, bool isBroadcast,
                                  bool isWriteOperation,
                                  uint8_t exceptionCode) {
  (void)functionCode;
  (void)isBroadcast;
  (void)isWriteOperation;
  (void)exceptionCode;
}

/*********************************End of File**********************************/
