/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __RTD_PROTOCOL_H
#define __RTD_PROTOCOL_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

/* Public define -------------------------------------------------------------*/
#define RTD_PROTOCOL_CHANNEL_COUNT 2U
#define RTD_PROTOCOL_DEFAULT_SLAVE_ADDRESS 0x50U
#define RTD_PROTOCOL_DEFAULT_BAUDRATE_CODE 3U
#define RTD_PROTOCOL_DEFAULT_PARITY_CODE 0U
#define RTD_PROTOCOL_DEFAULT_TEMPERATURE_C (-300.0f)
#define RTD_PROTOCOL_INVALID_RAW_RESISTANCE_OHMS (-1.0f)
#define RTD_PROTOCOL_DEFAULT_GAIN 1.0f
#define RTD_PROTOCOL_DEFAULT_OFFSET_OHMS 0.0f

/* Include -------------------------------------------------------------------*/
#include "rtd_measurement.h"

/**
 * @brief RTD 服务对外暴露的校准命令枚举。
 */
typedef enum {
  RTD_PROTOCOL_COMMAND_NONE = 0,
  RTD_PROTOCOL_COMMAND_CH1_CAPTURE_100,
  RTD_PROTOCOL_COMMAND_CH1_CAPTURE_200,
  RTD_PROTOCOL_COMMAND_CH2_CAPTURE_100,
  RTD_PROTOCOL_COMMAND_CH2_CAPTURE_200,
  RTD_PROTOCOL_COMMAND_SAVE_CALIBRATION,
} RtdProtocolCommand;

/**
 * @brief 一路 RTD 对外快照。
 */
typedef struct {
  float temperatureCelsius;
  float rawResistanceOhms;
  bool openCircuit;
  float calibrationGain;
  float calibrationOffsetOhms;
} RtdProtocolChannelSnapshot;

/**
 * @brief Modbus 侧需要镜像的完整业务快照。
 */
typedef struct {
  uint8_t slaveAddress;
  uint16_t baudrateCode;
  uint16_t parityCode;
  uint16_t calibrationStatus;
  uint16_t calibrationError;
  RtdProtocolChannelSnapshot channels[RTD_PROTOCOL_CHANNEL_COUNT];
} RtdProtocolSnapshot;

/**
 * @brief 串口参数变更请求。
 */
typedef struct {
  uint8_t slaveAddress;
  uint16_t baudrateCode;
  uint16_t parityCode;
} RtdProtocolPortConfig;

#ifdef __cplusplus
}
#endif

#endif

/*********************************End of File**********************************/
