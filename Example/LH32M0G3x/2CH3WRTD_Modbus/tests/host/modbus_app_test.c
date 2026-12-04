#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "modbus_app.h"
#include "Modbus_port.h"
#include "modbus_rtu.h"
#include "rtd_calibrate.h"
#include "nvr/nvr_params.h"

#define TEST_DEVICE_ADDRESS 0x50u

static int assert_true(int condition, const char *message) {
  if (!condition) {
    fprintf(stderr, "%s\n", message);
    return 1;
  }
  return 0;
}

static void reset_nvr_sim_flash(void) {
  memset(NVR_Sim_GetPageA(), 0xFF, NVR_PAGE_SIZE);
  memset(NVR_Sim_GetPageB(), 0xFF, NVR_PAGE_SIZE);
}

static uint16_t append_crc(uint8_t *frame, uint16_t payload_length) {
  uint16_t crc_value = ModbusRtu_CalculateCrc16(frame, payload_length);
  frame[payload_length] = (uint8_t)(crc_value & 0x00FFu);
  frame[payload_length + 1u] = (uint8_t)(crc_value >> 8);
  return (uint16_t)(payload_length + 2u);
}

static void write_u16_be(uint8_t *buffer, uint16_t value) {
  buffer[0] = (uint8_t)(value >> 8);
  buffer[1] = (uint8_t)(value & 0x00FFu);
}

static uint16_t build_read_request(uint8_t *frame, uint8_t function_code,
                                   uint16_t start_address,
                                   uint16_t quantity) {
  frame[0] = TEST_DEVICE_ADDRESS;
  frame[1] = function_code;
  write_u16_be(&frame[2], start_address);
  write_u16_be(&frame[4], quantity);
  return append_crc(frame, 6u);
}

static uint16_t build_single_register_write(uint8_t *frame, uint16_t address,
                                            uint16_t value) {
  frame[0] = TEST_DEVICE_ADDRESS;
  frame[1] = 0x06u;
  write_u16_be(&frame[2], address);
  write_u16_be(&frame[4], value);
  return append_crc(frame, 6u);
}

static uint16_t build_multi_register_write(uint8_t *frame, uint16_t start_address,
                                           const uint16_t *values,
                                           uint16_t quantity) {
  uint16_t offset;

  frame[0] = TEST_DEVICE_ADDRESS;
  frame[1] = 0x10u;
  write_u16_be(&frame[2], start_address);
  write_u16_be(&frame[4], quantity);
  frame[6] = (uint8_t)(quantity * 2u);
  for (offset = 0u; offset < quantity; ++offset) {
    write_u16_be(&frame[7u + (offset * 2u)], values[offset]);
  }
  return append_crc(frame, (uint16_t)(7u + (quantity * 2u)));
}

static uint16_t build_register_reply(uint8_t *frame, uint8_t function_code,
                                     const uint16_t *values,
                                     uint16_t quantity) {
  uint16_t offset;

  frame[0] = TEST_DEVICE_ADDRESS;
  frame[1] = function_code;
  frame[2] = (uint8_t)(quantity * 2u);
  for (offset = 0u; offset < quantity; ++offset) {
    write_u16_be(&frame[3u + (offset * 2u)], values[offset]);
  }
  return append_crc(frame, (uint16_t)(3u + (quantity * 2u)));
}

static void float_to_words(float value, uint16_t *first_word,
                           uint16_t *second_word) {
  uint8_t raw[sizeof(float)];

  memcpy(raw, &value, sizeof(raw));
  *first_word = (uint16_t)(((uint16_t)raw[0] << 8) | raw[1]);
  *second_word = (uint16_t)(((uint16_t)raw[2] << 8) | raw[3]);
}

static int expect_normal_reply(ModbusAppRequestResult result,
                               const uint8_t *expected_frame,
                               uint16_t expected_length,
                               const uint8_t *actual_frame) {
  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "expected a unicast reply")) {
    return 1;
  }
  if (assert_true(result.exceptionCode == 0u, "unexpected exception code")) {
    return 1;
  }
  if (assert_true(result.responseLength == expected_length,
                  "unexpected reply length")) {
    return 1;
  }
  if (assert_true(memcmp(actual_frame, expected_frame, expected_length) == 0,
                  "unexpected reply bytes")) {
    return 1;
  }
  return 0;
}

static int expect_exception_reply(ModbusAppRequestResult result,
                                  uint8_t expected_function,
                                  uint8_t expected_exception,
                                  const uint8_t *actual_frame,
                                  uint16_t actual_length) {
  uint8_t expected_frame[5] = {TEST_DEVICE_ADDRESS,
                               (uint8_t)(expected_function | 0x80u),
                               expected_exception,
                               0u,
                               0u};
  uint16_t expected_length = append_crc(expected_frame, 3u);

  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "expected exception reply")) {
    return 1;
  }
  if (assert_true(result.exceptionCode == expected_exception,
                  "unexpected exception code")) {
    return 1;
  }
  if (assert_true(actual_length == expected_length,
                  "unexpected exception length")) {
    return 1;
  }
  if (assert_true(memcmp(actual_frame, expected_frame, expected_length) == 0,
                  "unexpected exception bytes")) {
    return 1;
  }
  return 0;
}

static int test_read_input_registers_exposes_measurement_and_raw_resistance(void) {
  uint8_t request[8] = {0};
  uint8_t response[32] = {0};
  uint8_t expected[32] = {0};
  uint16_t expected_registers[10] = {0};
  ModbusAppRequestResult result;

  ModbusApp_Init();
  float_to_words(25.5f, &expected_registers[0], &expected_registers[1]);
  float_to_words(-10.25f, &expected_registers[2], &expected_registers[3]);
  expected_registers[4] = 0u;
  expected_registers[5] = 1u;
  float_to_words(100.25f, &expected_registers[6], &expected_registers[7]);
  float_to_words(-1.0f, &expected_registers[8], &expected_registers[9]);

  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_TEMP, expected_registers[0]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_TEMP + 1u, expected_registers[1]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_TEMP, expected_registers[2]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_TEMP + 1u, expected_registers[3]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_OPEN, expected_registers[4]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_OPEN, expected_registers[5]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_RAW, expected_registers[6]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_RAW + 1u, expected_registers[7]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_RAW, expected_registers[8]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_RAW + 1u, expected_registers[9]);

  (void)build_read_request(request, 0x04u, 3u, 10u);
  (void)build_register_reply(expected, 0x04u, expected_registers, 10u);

  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));
  return expect_normal_reply(result, expected, 25u, response);
}

static int test_read_input_registers_exposes_fault_diagnostics_block(void) {
  uint8_t request[8] = {0};
  uint8_t response[32] = {0};
  uint8_t expected[32] = {0};
  uint16_t expected_registers[6] = {0};
  ModbusAppRequestResult result;

  ModbusApp_Init();
  expected_registers[0] = 1u;
  expected_registers[1] = 2u;
  expected_registers[2] = 1u;
  expected_registers[3] = 0u;
  expected_registers[4] = 0xAAAAu;
  expected_registers[5] = 0x5555u;

  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_FAULT_TYPE,
                             expected_registers[0]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_FAULT_TYPE,
                             expected_registers[1]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_RESERVED_22,
                             expected_registers[2]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_RESERVED_23,
                             expected_registers[3]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_RESERVED_24,
                             expected_registers[4]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_RESERVED_25,
                             expected_registers[5]);

  (void)build_read_request(request, 0x04u, MODBUS_APP_RTD_INPUT_CH1_FAULT_TYPE,
                           6u);
  (void)build_register_reply(expected, 0x04u, expected_registers, 6u);

  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));
  return expect_normal_reply(result, expected, 17u, response);
}

static int test_read_unified_rtd_status_block(void) {
  uint8_t request[8] = {0};
  uint8_t response[64] = {0};
  uint8_t expected[64] = {0};
  uint16_t expected_registers[12] = {0};
  ModbusAppRequestResult result;

  ModbusApp_Init();
  float_to_words(25.5f, &expected_registers[0], &expected_registers[1]);
  float_to_words(-10.25f, &expected_registers[2], &expected_registers[3]);
  expected_registers[4] = 0u;
  expected_registers[5] = 1u;
  float_to_words(100.25f, &expected_registers[6], &expected_registers[7]);
  float_to_words(-1.0f, &expected_registers[8], &expected_registers[9]);
  expected_registers[10] = 0u;
  expected_registers[11] = 4u;

  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_TEMP, expected_registers[0]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_TEMP + 1u, expected_registers[1]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_TEMP, expected_registers[2]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_TEMP + 1u, expected_registers[3]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_OPEN, expected_registers[4]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_OPEN, expected_registers[5]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_RAW, expected_registers[6]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_RAW + 1u, expected_registers[7]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_RAW, expected_registers[8]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_RAW + 1u, expected_registers[9]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH1_FAULT_TYPE_PRIMARY, expected_registers[10]);
  ModbusApp_SetInputRegister(MODBUS_APP_RTD_INPUT_CH2_FAULT_TYPE_PRIMARY, expected_registers[11]);

  (void)build_read_request(request, 0x04u, 3u, 12u);
  (void)build_register_reply(expected, 0x04u, expected_registers, 12u);

  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));
  return expect_normal_reply(result, expected, 29u, response);
}

static int test_write_multiple_holding_registers_updates_runtime_kb(void) {
  uint8_t request[32] = {0};
  uint8_t response[16] = {0};
  uint16_t write_values[8] = {0};
  uint8_t expected_reply[8] = {TEST_DEVICE_ADDRESS, 0x10u, 0x00u, 0x09u,
                               0x00u, 0x08u, 0u, 0u};
  uint16_t request_length;
  ModbusAppRequestResult result;
  float gain = 0.0f;
  float offset = 0.0f;

  ModbusApp_Init();
  float_to_words(1.25f, &write_values[0], &write_values[1]);
  float_to_words(-0.5f, &write_values[2], &write_values[3]);
  float_to_words(0.875f, &write_values[4], &write_values[5]);
  float_to_words(0.125f, &write_values[6], &write_values[7]);
  request_length = build_multi_register_write(request, 9u, write_values, 8u);
  (void)append_crc(expected_reply, 6u);

  result = ModbusApp_ProcessRequest(request, request_length, false,
                                    response, (uint16_t)sizeof(response));
  if (expect_normal_reply(result, expected_reply, 8u, response) != 0) {
    return 1;
  }

  RtdCalibrate_GetParams(0u, &gain, &offset);
  if (assert_true((gain > 1.249f) && (gain < 1.251f),
                  "channel 1 gain was not updated")) {
    return 1;
  }
  if (assert_true((offset > -0.501f) && (offset < -0.499f),
                  "channel 1 offset was not updated")) {
    return 1;
  }

  RtdCalibrate_GetParams(1u, &gain, &offset);
  if (assert_true((gain > 0.874f) && (gain < 0.876f),
                  "channel 2 gain was not updated")) {
    return 1;
  }
  return assert_true((offset > 0.124f) && (offset < 0.126f),
                     "channel 2 offset was not updated");
}

static int test_save_register_persists_runtime_kb_after_reinit(void) {
  uint8_t write_request[32] = {0};
  uint8_t save_request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t write_values[8] = {0};
  uint16_t request_length;
  ModbusAppRequestResult result;
  float gain = 0.0f;
  float offset = 0.0f;

  reset_nvr_sim_flash();
  NVR_Init();
  RtdCalibrate_Init();
  ModbusApp_Init();

  float_to_words(1.125f, &write_values[0], &write_values[1]);
  float_to_words(-0.25f, &write_values[2], &write_values[3]);
  float_to_words(0.9375f, &write_values[4], &write_values[5]);
  float_to_words(0.375f, &write_values[6], &write_values[7]);
  request_length = build_multi_register_write(
      write_request, MODBUS_APP_RTD_HOLDING_CH1_K, write_values, 8u);

  result = ModbusApp_ProcessRequest(write_request, request_length, false,
                                    response, (uint16_t)sizeof(response));
  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "K/B write returns reply before persistence")) {
    return 1;
  }

  memset(response, 0, sizeof(response));
  (void)build_single_register_write(save_request, MODBUS_APP_RTD_HOLDING_SAVE,
                                    1u);
  result = ModbusApp_ProcessRequest(save_request,
                                    (uint16_t)sizeof(save_request), false,
                                    response, (uint16_t)sizeof(response));
  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "SAVE=1 returns reply for persisted K/B")) {
    return 1;
  }

  NVR_Init();
  RtdCalibrate_Init();

  RtdCalibrate_GetParams(0u, &gain, &offset);
  if (assert_true((gain > 1.124f) && (gain < 1.126f),
                  "persisted channel 1 gain was not restored after re-init")) {
    return 1;
  }
  if (assert_true((offset > -0.251f) && (offset < -0.249f),
                  "persisted channel 1 offset was not restored after re-init")) {
    return 1;
  }

  RtdCalibrate_GetParams(1u, &gain, &offset);
  if (assert_true((gain > 0.937f) && (gain < 0.938f),
                  "persisted channel 2 gain was not restored after re-init")) {
    return 1;
  }
  return assert_true((offset > 0.374f) && (offset < 0.376f),
                     "persisted channel 2 offset was not restored after re-init");
}

static int test_save_register_requires_trigger_value_one(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  ModbusAppRequestResult result;

  ModbusApp_Init();
  (void)build_single_register_write(request, MODBUS_APP_RTD_HOLDING_SAVE, 0u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  return expect_exception_reply(result, 0x06u, 0x03u, response,
                                result.responseLength);
}

static int test_run_mode_register_defaults_to_measurement_mode(void) {
  uint16_t runMode;

  ModbusApp_Init();

  if (assert_true(ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_RUN_MODE,
                                               &runMode),
                  "Read run mode holding register")) {
    return 1;
  }

  return assert_true(runMode == MODBUS_APP_RTD_RUN_MODE_MEASUREMENT,
                     "Run mode defaults to measurement mode");
}

static int test_calibration_channel_register_defaults_to_ch1(void) {
  uint16_t channel;

  ModbusApp_Init();

  if (assert_true(ModbusApp_GetHoldingRegister(
                      MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL, &channel),
                  "Read calibration channel holding register")) {
    return 1;
  }

  return assert_true(channel == MODBUS_APP_RTD_CALIBRATION_CHANNEL_CH1,
                     "Calibration channel defaults to CH1");
}

static int test_fc06_write_run_mode_accepts_calibration_mode(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t runMode;
  ModbusAppRequestResult result;

  ModbusApp_Init();

  (void)build_single_register_write(
      request, MODBUS_APP_RTD_HOLDING_RUN_MODE,
      MODBUS_APP_RTD_RUN_MODE_CALIBRATION);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "FC06 write run mode returns reply")) {
    return 1;
  }
  if (assert_true(result.exceptionCode == 0u,
                  "FC06 write run mode has no exception")) {
    return 1;
  }
  if (assert_true(ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_RUN_MODE,
                                               &runMode),
                  "Read run mode after FC06 write")) {
    return 1;
  }

  return assert_true(runMode == MODBUS_APP_RTD_RUN_MODE_CALIBRATION,
                     "FC06 write run mode enters calibration mode");
}

static int test_fc06_write_run_mode_rejects_invalid_value(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t runMode;
  ModbusAppRequestResult result;

  ModbusApp_Init();

  (void)build_single_register_write(request, MODBUS_APP_RTD_HOLDING_RUN_MODE,
                                    2u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  if (expect_exception_reply(result, 0x06u, 0x03u, response,
                             result.responseLength) != 0) {
    return 1;
  }
  if (assert_true(ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_RUN_MODE,
                                               &runMode),
                  "Read run mode after invalid FC06 write")) {
    return 1;
  }

  return assert_true(runMode == MODBUS_APP_RTD_RUN_MODE_MEASUREMENT,
                     "Invalid FC06 run mode write preserves previous mode");
}

static int test_fc06_write_calibration_channel_accepts_ch2(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t channel;
  ModbusAppRequestResult result;

  ModbusApp_Init();

  (void)build_single_register_write(
      request, MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL,
      MODBUS_APP_RTD_CALIBRATION_CHANNEL_CH2);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "FC06 write calibration channel returns reply")) {
    return 1;
  }
  if (assert_true(ModbusApp_GetHoldingRegister(
                      MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL, &channel),
                  "Read calibration channel after FC06 write")) {
    return 1;
  }

  return assert_true(channel == MODBUS_APP_RTD_CALIBRATION_CHANNEL_CH2,
                     "FC06 write calibration channel selects CH2");
}

static int test_fc06_write_calibration_channel_rejects_invalid_value(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t channel;
  ModbusAppRequestResult result;

  ModbusApp_Init();

  (void)build_single_register_write(
      request, MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL, 2u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  if (expect_exception_reply(result, 0x06u, 0x03u, response,
                             result.responseLength) != 0) {
    return 1;
  }
  if (assert_true(ModbusApp_GetHoldingRegister(
                      MODBUS_APP_RTD_HOLDING_CALIBRATION_CHANNEL, &channel),
                  "Read calibration channel after invalid FC06 write")) {
    return 1;
  }

  return assert_true(channel == MODBUS_APP_RTD_CALIBRATION_CHANNEL_CH1,
                     "Invalid calibration channel write preserves CH1");
}

static int test_fc16_write_run_mode_rejects_invalid_value(void) {
  uint8_t request[16] = {0};
  uint8_t response[16] = {0};
  uint16_t writeValues[1] = {2u};
  uint16_t requestLength;
  uint16_t runMode;
  ModbusAppRequestResult result;

  ModbusApp_Init();

  requestLength = build_multi_register_write(
      request, MODBUS_APP_RTD_HOLDING_RUN_MODE, writeValues, 1u);
  result = ModbusApp_ProcessRequest(request, requestLength, false, response,
                                    (uint16_t)sizeof(response));

  if (expect_exception_reply(result, 0x10u, 0x03u, response,
                             result.responseLength) != 0) {
    return 1;
  }
  if (assert_true(ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_RUN_MODE,
                                               &runMode),
                  "Read run mode after invalid FC16 write")) {
    return 1;
  }

  return assert_true(runMode == MODBUS_APP_RTD_RUN_MODE_MEASUREMENT,
                     "Invalid FC16 run mode write preserves previous mode");
}

static int test_save_register_success_path(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  ModbusAppRequestResult result;

  /* 初始化 NVR（必须在 ModbusApp_Init 之前，确保 NVR RAM 镜像有效） */
  NVR_Init();
  ModbusApp_Init();

  /* 清空 response 缓冲区 */
  memset(response, 0, sizeof(response));

  /* 写入 SAVE=1，应该成功回包（正常回复，不是异常） */
  (void)build_single_register_write(request, MODBUS_APP_RTD_HOLDING_SAVE, 1u);

  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  /* 断言正常回复路径 */
  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "SAVE=1 returns normal reply"))
    return 1;

  /* 断言回包是 FC06 echo（功能码 0x06，不是异常响应） */
  if (assert_true((response[1] & 0x7F) == 0x06u,
                  "SAVE=1 response is FC06 (not exception)"))
    return 1;

  /* 断言回显的值正确（SAVE=1）
   * 注意：响应帧中值位于 response[4..5] (big-endian)
   */
  uint16_t echo_value = (uint16_t)((response[4] << 8) | response[5]);
  return assert_true(echo_value == 1u,
                    "SAVE=1 echo value is 1");
}

static int test_save_register_host_mode_succeeds(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  ModbusAppRequestResult result;

  ModbusApp_Init();

  /* 在 NVR_HOST_TEST 模式下，RtdCalibrate_Save() 会成功返回 1
   * 此测试验证 host 模式下走正常回复路径。
   *
   * 注意：MCU 模式下如果 NVR_Save() 失败，协议层会返回
   * SERVER_DEVICE_FAILURE (0x04) 异常码。当前测试无法覆盖 MCU 失败路径，
   * 因为固件侧的 NVR_FindLatestRecord() / NVR_Save() 仍为 stub。
   */
  (void)build_single_register_write(request, MODBUS_APP_RTD_HOLDING_SAVE, 1u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  /* 在 host 测试模式下，期望成功（返回 normal reply） */
  return assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                    "SAVE=1 succeeds in NVR_HOST_TEST mode");
}

static int test_fc06_write_slave_address_requests_pending_reconfig(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t lastAddr, lastBaud, lastParity;
  ModbusAppRequestResult result;

  NVR_Init();
  ModbusApp_Init();
  ModbusPort_ResetCommReconfigStats();

  /* FC06 写从机地址寄存器 0 */
  (void)build_single_register_write(request, MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS, 0x60u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  /* 验证正常回复 */
  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "FC06 write slave addr returns reply"))
    return 1;

  /* 验证 RequestCommReconfig 被调用 */
  if (assert_true(ModbusPort_GetCommReconfigCallCount() == 1,
                  "RequestCommReconfig called once"))
    return 1;

  /* 验证申请的参数 */
  ModbusPort_GetLastRequestedCommConfig(&lastAddr, &lastBaud, &lastParity);
  if (assert_true(lastAddr == 0x60u,
                  "Requested slave addr is 0x60"))
    return 1;

  return 0;
}

static int test_fc06_write_baudrate_requests_pending_reconfig(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t lastAddr, lastBaud, lastParity;
  ModbusAppRequestResult result;

  NVR_Init();
  ModbusApp_Init();
  ModbusPort_ResetCommReconfigStats();

  /* FC06 写波特率寄存器 1 */
  (void)build_single_register_write(request, MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE, 5u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "FC06 write baudrate returns reply"))
    return 1;

  if (assert_true(ModbusPort_GetCommReconfigCallCount() == 1,
                  "RequestCommReconfig called once for baudrate"))
    return 1;

  ModbusPort_GetLastRequestedCommConfig(&lastAddr, &lastBaud, &lastParity);
  if (assert_true(lastBaud == 5u,
                  "Requested baudrate code is 5"))
    return 1;

  return 0;
}

static int test_fc06_write_parity_requests_pending_reconfig(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t lastAddr, lastBaud, lastParity;
  ModbusAppRequestResult result;

  NVR_Init();
  ModbusApp_Init();
  ModbusPort_ResetCommReconfigStats();

  /* FC06 写校验寄存器 2 */
  (void)build_single_register_write(request, MODBUS_APP_RTD_HOLDING_PARITY_CODE, 2u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "FC06 write parity returns reply"))
    return 1;

  if (assert_true(ModbusPort_GetCommReconfigCallCount() == 1,
                  "RequestCommReconfig called once for parity"))
    return 1;

  ModbusPort_GetLastRequestedCommConfig(&lastAddr, &lastBaud, &lastParity);
  if (assert_true(lastParity == 2u,
                  "Requested parity code is 2"))
    return 1;

  return 0;
}

static int test_fc06_write_slave_address_persists_after_reinit(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t persistedAddr;
  ModbusAppRequestResult result;

  reset_nvr_sim_flash();
  NVR_Init();
  ModbusApp_Init();
  ModbusPort_ResetCommReconfigStats();

  (void)build_single_register_write(
      request, MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS, 0x60u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "FC06 write slave addr returns reply for persistence"))
    return 1;

  if (assert_true(ModbusPort_GetCommReconfigCallCount() == 1u,
                  "FC06 write slave addr requests one comm reconfig"))
    return 1;

  NVR_Init();
  ModbusApp_Init();

  if (assert_true(
          ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS,
                                       &persistedAddr),
          "Read slave addr after re-init"))
    return 1;

  return assert_true(persistedAddr == 0x60u,
                     "FC06 write slave addr persists after re-init");
}

static int test_fc06_write_comm_config_save_failure_returns_exception(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t persistedAddr;
  ModbusAppRequestResult result;

  reset_nvr_sim_flash();
  NVR_Init();
  ModbusApp_Init();
  ModbusPort_ResetCommReconfigStats();
  NVR_Sim_SetNextSaveFailure(1u);

  (void)build_single_register_write(
      request, MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS, 0x61u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "FC06 write slave addr save failure returns reply"))
    return 1;
  if (assert_true(result.exceptionCode == 0x04u,
                  "FC06 write slave addr save failure returns exception 0x04"))
    return 1;
  if (assert_true(response[1] == 0x86u,
                  "FC06 write slave addr save failure response is 0x86"))
    return 1;
  if (assert_true(ModbusPort_GetCommReconfigCallCount() == 0u,
                  "Save failure should not request comm reconfig"))
    return 1;

  NVR_Init();
  ModbusApp_Init();

  if (assert_true(
          ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS,
                                       &persistedAddr),
          "Read slave addr after failed persistence"))
    return 1;

  return assert_true(persistedAddr == NVR_DEFAULT_SLAVE_ADDR,
                     "Failed comm config save should keep persisted slave addr");
}

static int test_fc16_write_multiple_comm_regs_requests_final_values(void) {
  uint8_t request[32] = {0};
  uint8_t response[16] = {0};
  uint16_t writeValues[3] = {0x70u, 7u, 1u};
  uint16_t requestLength;
  uint16_t lastAddr, lastBaud, lastParity;
  ModbusAppRequestResult result;

  NVR_Init();
  ModbusApp_Init();
  ModbusPort_ResetCommReconfigStats();

  /* FC16 一次写 0/1/2 三个通信寄存器 */
  requestLength = build_multi_register_write(request, MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS,
                                             writeValues, 3u);

  result = ModbusApp_ProcessRequest(request, requestLength, false,
                                    response, (uint16_t)sizeof(response));

  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "FC16 write comm regs returns reply"))
    return 1;

  /* FC16 会分三次调用 WriteHoldingRegister，每次都会更新 NVR 并调用 RequestCommReconfig
   * 最终只检查最后一次申请的参数是否为整帧最后一致值 */
  if (assert_true(ModbusPort_GetCommReconfigCallCount() >= 1,
                  "RequestCommReconfig called at least once for FC16"))
    return 1;

  /* 验证最终申请的参数是整帧最后一致值 */
  ModbusPort_GetLastRequestedCommConfig(&lastAddr, &lastBaud, &lastParity);
  if (assert_true(lastAddr == 0x70u,
                  "Final requested addr is 0x70"))
    return 1;
  if (assert_true(lastBaud == 7u,
                  "Final requested baud is 7"))
    return 1;
  if (assert_true(lastParity == 1u,
                  "Final requested parity is 1"))
    return 1;

  return 0;
}

static int test_fc16_write_multiple_comm_regs_persist_after_reinit(void) {
  uint8_t request[32] = {0};
  uint8_t response[16] = {0};
  uint16_t writeValues[3] = {0x70u, 7u, 1u};
  uint16_t requestLength;
  uint16_t slaveAddr, baudCode, parityCode;
  ModbusAppRequestResult result;

  reset_nvr_sim_flash();
  NVR_Init();
  ModbusApp_Init();
  ModbusPort_ResetCommReconfigStats();

  requestLength = build_multi_register_write(
      request, MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS, writeValues, 3u);
  result = ModbusApp_ProcessRequest(request, requestLength, false, response,
                                    (uint16_t)sizeof(response));

  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "FC16 write comm regs returns reply for persistence"))
    return 1;
  if (assert_true(ModbusPort_GetCommReconfigCallCount() == 1u,
                  "FC16 write comm regs requests one final comm reconfig"))
    return 1;

  NVR_Init();
  ModbusApp_Init();

  if (assert_true(ModbusApp_GetHoldingRegister(
                      MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS, &slaveAddr),
                  "Read slave addr after FC16 re-init"))
    return 1;
  if (assert_true(ModbusApp_GetHoldingRegister(
                      MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE, &baudCode),
                  "Read baud code after FC16 re-init"))
    return 1;
  if (assert_true(ModbusApp_GetHoldingRegister(
                      MODBUS_APP_RTD_HOLDING_PARITY_CODE, &parityCode),
                  "Read parity code after FC16 re-init"))
    return 1;

  if (assert_true(slaveAddr == 0x70u,
                  "FC16 write persists slave addr after re-init"))
    return 1;
  if (assert_true(baudCode == 7u,
                  "FC16 write persists baud code after re-init"))
    return 1;
  return assert_true(parityCode == 1u,
                     "FC16 write persists parity code after re-init");
}

static int test_write_save_reg_triggers_nvr_save(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t saveRegValue;
  ModbusAppRequestResult result;

  NVR_Init();
  ModbusApp_Init();

  /* 写 SAVE=1 */
  (void)build_single_register_write(request, MODBUS_APP_RTD_HOLDING_SAVE, 1u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  /* 验证正常回复 */
  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "SAVE=1 returns reply"))
    return 1;

  /* 验证 SAVE 寄存器被回零 */
  (void)ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_SAVE, &saveRegValue);
  return assert_true(saveRegValue == 0u,
                     "SAVE register is cleared after save");
}

/* P2 修复：验证 ModbusApp_Init() 从 NVR 加载通信配置 */
static int test_init_loads_nvr_comm_config(void) {
  uint16_t slaveAddr, baudCode, parityCode;

  NVR_Init();

  /* 修改 NVR 中的通信配置为非默认值 */
  NVR_SetSlaveAddr(0x60u);
  NVR_SetBaudCode(7u);
  NVR_SetParityCode(2u);

  /* 调用 ModbusApp_Init() 应该从 NVR 加载这些值 */
  ModbusApp_Init();

  /* 验证 holding registers 中的值与 NVR 一致 */
  if (assert_true(ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS, &slaveAddr),
                  "Read slave addr from holding register"))
    return 1;
  if (assert_true(slaveAddr == 0x60u,
                  "ModbusApp_Init loads slave addr from NVR"))
    return 1;

  if (assert_true(ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_BAUDRATE_CODE, &baudCode),
                  "Read baud code from holding register"))
    return 1;
  if (assert_true(baudCode == 7u,
                  "ModbusApp_Init loads baud code from NVR"))
    return 1;

  if (assert_true(ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_PARITY_CODE, &parityCode),
                  "Read parity code from holding register"))
    return 1;
  if (assert_true(parityCode == 2u,
                  "ModbusApp_Init loads parity code from NVR"))
    return 1;

  return 0;
}

/* P3 修复：验证 SAVE 失败时不回零寄存器 */
static int test_save_failure_preserves_register(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  uint16_t saveRegValue;
  ModbusAppRequestResult result;

  NVR_Init();
  ModbusApp_Init();

  /* 注入下一次 NVR_Save 失败 */
  NVR_Sim_SetNextSaveFailure(1u);

  /* 写 SAVE=1，期望返回异常 */
  (void)build_single_register_write(request, MODBUS_APP_RTD_HOLDING_SAVE, 1u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  /* 验证返回异常（不是正常回复） */
  if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                  "SAVE=1 with NVR failure returns reply (not dropped)"))
    return 1;

  /* 验证异常码是 SERVER_DEVICE_FAILURE (0x04) */
  if (assert_true(result.exceptionCode == 0x04u,
                  "SAVE=1 with NVR failure returns exception 0x04"))
    return 1;

  /* 验证响应功能码是 FC06 | 0x80 = 0x86 */
  if (assert_true(response[1] == 0x86u,
                  "SAVE=1 with NVR failure response is FC06|0x80 (0x86)"))
    return 1;

  /* 验证 SAVE 寄存器保持为 1（未回零） */
  (void)ModbusApp_GetHoldingRegister(MODBUS_APP_RTD_HOLDING_SAVE, &saveRegValue);
  return assert_true(saveRegValue == 1u,
                     "SAVE register preserved (not cleared) when NVR save fails");
}

static int test_out_of_range_input_register_address_returns_illegal_data_address(void) {
  uint8_t request[8] = {0};
  uint8_t response[16] = {0};
  ModbusAppRequestResult result;

  ModbusApp_Init();
  (void)build_read_request(request, 0x04u, MODBUS_APP_INPUT_REGISTER_COUNT,
                           1u);
  result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                    response, (uint16_t)sizeof(response));

  return expect_exception_reply(result, 0x04u, 0x02u, response,
                                result.responseLength);
}

int main(void) {
  int failed = 0;
  failed |= test_read_input_registers_exposes_measurement_and_raw_resistance();
  failed |= test_read_unified_rtd_status_block();
  failed |= test_read_input_registers_exposes_fault_diagnostics_block();
  failed |= test_write_multiple_holding_registers_updates_runtime_kb();
  failed |= test_save_register_persists_runtime_kb_after_reinit();
  failed |= test_save_register_requires_trigger_value_one();
  failed |= test_run_mode_register_defaults_to_measurement_mode();
  failed |= test_calibration_channel_register_defaults_to_ch1();
  failed |= test_fc06_write_run_mode_accepts_calibration_mode();
  failed |= test_fc06_write_run_mode_rejects_invalid_value();
  failed |= test_fc06_write_calibration_channel_accepts_ch2();
  failed |= test_fc06_write_calibration_channel_rejects_invalid_value();
  failed |= test_fc16_write_run_mode_rejects_invalid_value();
  failed |= test_save_register_success_path();
  failed |= test_save_register_host_mode_succeeds();
  failed |= test_out_of_range_input_register_address_returns_illegal_data_address();
  /* Task 6 新增测试：通信配置暂存和申请机制 */
  failed |= test_fc06_write_slave_address_requests_pending_reconfig();
  failed |= test_fc06_write_baudrate_requests_pending_reconfig();
  failed |= test_fc06_write_parity_requests_pending_reconfig();
  failed |= test_fc06_write_slave_address_persists_after_reinit();
  failed |= test_fc06_write_comm_config_save_failure_returns_exception();
  failed |= test_fc16_write_multiple_comm_regs_requests_final_values();
  failed |= test_fc16_write_multiple_comm_regs_persist_after_reinit();
  failed |= test_write_save_reg_triggers_nvr_save();
  /* P2 修复：验证 ModbusApp_Init 从 NVR 加载通信配置 */
  failed |= test_init_loads_nvr_comm_config();
  /* P3 修复：验证 SAVE 失败时不回零寄存器 */
  failed |= test_save_failure_preserves_register();

  if (failed != 0) {
    return 1;
  }

  printf("modbus_app_test: ok\n");
  return 0;
}
