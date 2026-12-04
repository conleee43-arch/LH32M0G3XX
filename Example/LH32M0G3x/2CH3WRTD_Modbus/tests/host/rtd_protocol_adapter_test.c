/******************************************************************************
 * rtd_protocol_adapter_test.c - Host tests for RTD to Modbus register sync
 ******************************************************************************/

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "modbus_app.h"
#include "modbus_rtu.h"
#include "rtd_measurement.h"
#include "rtd_protocol_adapter.h"
#include "rtd_utils.h"

#define TEST_DEVICE_ADDRESS 0x50u

static RtdMeasurementResult_t s_results[RTD_MEASUREMENT_CHANNEL_COUNT];

RtdMeasurementResult_t* RtdMeasurement_GetResults(void)
{
    return s_results;
}

static int assert_true(int condition, const char* message)
{
    if (!condition)
    {
        fprintf(stderr, "%s\n", message);
        return 1;
    }
    return 0;
}

static void write_u16_be(uint8_t* buffer, uint16_t value)
{
    buffer[0] = (uint8_t)(value >> 8);
    buffer[1] = (uint8_t)(value & 0x00FFu);
}

static uint16_t append_crc(uint8_t* frame, uint16_t payload_length)
{
    uint16_t crc_value = ModbusRtu_CalculateCrc16(frame, payload_length);
    frame[payload_length] = (uint8_t)(crc_value & 0x00FFu);
    frame[payload_length + 1u] = (uint8_t)(crc_value >> 8);
    return (uint16_t)(payload_length + 2u);
}

static uint16_t build_read_request(uint8_t* frame, uint8_t function_code,
                                   uint16_t start_address, uint16_t quantity)
{
    frame[0] = TEST_DEVICE_ADDRESS;
    frame[1] = function_code;
    write_u16_be(&frame[2], start_address);
    write_u16_be(&frame[4], quantity);
    return append_crc(frame, 6u);
}

static uint16_t build_single_register_write(uint8_t* frame, uint16_t address,
                                            uint16_t value)
{
    frame[0] = TEST_DEVICE_ADDRESS;
    frame[1] = 0x06u;
    write_u16_be(&frame[2], address);
    write_u16_be(&frame[4], value);
    return append_crc(frame, 6u);
}

static int write_holding_register(uint16_t address, uint16_t value)
{
    uint8_t request[8] = {0};
    uint8_t response[16] = {0};
    ModbusAppRequestResult result;

    (void)build_single_register_write(request, address, value);
    result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                      response, (uint16_t)sizeof(response));

    if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                    "FC06 write returns reply"))
    {
        return 1;
    }
    return assert_true(result.exceptionCode == 0u,
                       "FC06 write has no exception");
}

static int read_input_float(uint16_t start_address, float* value)
{
    uint8_t request[8] = {0};
    uint8_t response[16] = {0};
    ModbusAppRequestResult result;
    uint16_t first_word;
    uint16_t second_word;

    (void)build_read_request(request, 0x04u, start_address, 2u);
    result = ModbusApp_ProcessRequest(request, (uint16_t)sizeof(request), false,
                                      response, (uint16_t)sizeof(response));

    if (assert_true(result.action == MODBUS_APP_ACTION_REPLY,
                    "FC04 read returns reply"))
    {
        return 1;
    }
    if (assert_true(result.exceptionCode == 0u,
                    "FC04 read has no exception"))
    {
        return 1;
    }

    first_word = (uint16_t)(((uint16_t)response[3] << 8) | response[4]);
    second_word = (uint16_t)(((uint16_t)response[5] << 8) | response[6]);
    *value = RtdUtils_RegisterWordsToFloat(first_word, second_word);
    return 0;
}

static int assert_float_near(float actual, float expected, float tolerance,
                             const char* message)
{
    float delta = actual - expected;
    if (delta < 0.0f)
    {
        delta = -delta;
    }
    return assert_true(delta <= tolerance, message);
}

static void prepare_measurements(void)
{
    memset(s_results, 0, sizeof(s_results));

    s_results[0].fault_type = RTD_MEASUREMENT_FAULT_NONE;
    s_results[0].raw_resistance_ohms = 101.25f;
    s_results[0].resistance_ohms = 123.50f;
    s_results[0].temperature_celsius = 12.0f;

    s_results[1].fault_type = RTD_MEASUREMENT_FAULT_NONE;
    s_results[1].raw_resistance_ohms = 201.75f;
    s_results[1].resistance_ohms = 234.50f;
    s_results[1].temperature_celsius = 24.0f;
}

static int test_measurement_mode_syncs_calibrated_resistance(void)
{
    float ch1_value = 0.0f;
    float ch2_value = 0.0f;

    ModbusApp_Init();
    prepare_measurements();

    RtdProtocolAdapter_SyncToModbus();

    if (read_input_float(MODBUS_APP_RTD_INPUT_CH1_RAW, &ch1_value) != 0)
    {
        return 1;
    }
    if (read_input_float(MODBUS_APP_RTD_INPUT_CH2_RAW, &ch2_value) != 0)
    {
        return 1;
    }

    if (assert_float_near(ch1_value, 123.50f, 0.001f,
                          "measurement mode exposes CH1 calibrated resistance"))
    {
        return 1;
    }
    return assert_float_near(ch2_value, 234.50f, 0.001f,
                             "measurement mode exposes CH2 calibrated resistance");
}

static int test_calibration_mode_syncs_raw_resistance(void)
{
    float ch1_value = 0.0f;
    float ch2_value = 0.0f;

    ModbusApp_Init();
    prepare_measurements();

    if (write_holding_register(MODBUS_APP_RTD_HOLDING_RUN_MODE,
                               MODBUS_APP_RTD_RUN_MODE_CALIBRATION) != 0)
    {
        return 1;
    }

    RtdProtocolAdapter_SyncToModbus();

    if (read_input_float(MODBUS_APP_RTD_INPUT_CH1_RAW, &ch1_value) != 0)
    {
        return 1;
    }
    if (read_input_float(MODBUS_APP_RTD_INPUT_CH2_RAW, &ch2_value) != 0)
    {
        return 1;
    }

    if (assert_float_near(ch1_value, 101.25f, 0.001f,
                          "calibration mode exposes CH1 raw resistance"))
    {
        return 1;
    }
    return assert_float_near(ch2_value, 201.75f, 0.001f,
                             "calibration mode exposes CH2 raw resistance");
}

int main(void)
{
    int failed = 0;

    failed |= test_measurement_mode_syncs_calibrated_resistance();
    failed |= test_calibration_mode_syncs_raw_resistance();

    if (failed != 0)
    {
        return 1;
    }

    printf("rtd_protocol_adapter_test: ok\n");
    return 0;
}
