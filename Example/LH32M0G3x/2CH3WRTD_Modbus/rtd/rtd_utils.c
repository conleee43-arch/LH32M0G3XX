/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "rtd_utils.h"
#include "modbus_app.h"
#include <string.h>

/* Functions -----------------------------------------------------------------*/
void RtdUtils_FloatToRegisterWords(float value,
                                   uint16_t* first_word,
                                   uint16_t* second_word)
{
    uint8_t raw[sizeof(float)];

    memcpy(raw, &value, sizeof(raw));

    if (first_word != NULL)
    {
        *first_word = (uint16_t)(((uint16_t)raw[0] << 8) | raw[1]);
    }

    if (second_word != NULL)
    {
        *second_word = (uint16_t)(((uint16_t)raw[2] << 8) | raw[3]);
    }
}

float RtdUtils_RegisterWordsToFloat(uint16_t first_word, uint16_t second_word)
{
    float value = 0.0f;
    uint8_t raw[sizeof(float)];

    raw[0] = (uint8_t)(first_word >> 8);
    raw[1] = (uint8_t)(first_word & 0x00FFU);
    raw[2] = (uint8_t)(second_word >> 8);
    raw[3] = (uint8_t)(second_word & 0x00FFU);

    memcpy(&value, raw, sizeof(raw));
    return value;
}

void RtdUtils_FloatToInputRegisters(uint16_t start_address, float value)
{
    uint16_t first_word;
    uint16_t second_word;

    RtdUtils_FloatToRegisterWords(value, &first_word, &second_word);
    ModbusApp_SetInputRegister(start_address, first_word);
    ModbusApp_SetInputRegister(start_address + 1, second_word);
}

void RtdUtils_Int32ToInputRegisters(uint16_t start_address, int32_t value)
{
    uint8_t raw[sizeof(int32_t)];
    uint16_t register_value;

    memcpy(raw, &value, sizeof(raw));

    // 小端字节序：地址较低的寄存器存储整数的低字节部分
    register_value = (uint16_t)(((uint16_t)raw[0] << 8) | raw[1]);
    ModbusApp_SetInputRegister(start_address, register_value);

    register_value = (uint16_t)(((uint16_t)raw[2] << 8) | raw[3]);
    ModbusApp_SetInputRegister(start_address + 1, register_value);
}

float RtdUtils_InputRegistersToFloat(uint16_t start_address)
{
    float value = 0.0f;
    uint8_t raw[sizeof(float)];
    uint16_t reg_low, reg_high;

    // 从输入寄存器获取两个16位值
    ModbusApp_GetHoldingRegister(start_address, &reg_low);
    ModbusApp_GetHoldingRegister(start_address + 1, &reg_high);

    // 组装回字节数组（小端字节序）
    raw[0] = (uint8_t)(reg_low >> 8);
    raw[1] = (uint8_t)(reg_low & 0x00FFU);
    raw[2] = (uint8_t)(reg_high >> 8);
    raw[3] = (uint8_t)(reg_high & 0x00FFU);

    memcpy(&value, raw, sizeof(raw));
    return value;
}

int32_t RtdUtils_InputRegistersToInt32(uint16_t start_address)
{
    int32_t value = 0;
    uint8_t raw[sizeof(int32_t)];
    uint16_t reg_low, reg_high;

    // 从输入寄存器获取两个16位值
    ModbusApp_GetHoldingRegister(start_address, &reg_low);
    ModbusApp_GetHoldingRegister(start_address + 1, &reg_high);

    // 组装回字节数组（小端字节序）
    raw[0] = (uint8_t)(reg_low >> 8);
    raw[1] = (uint8_t)(reg_low & 0x00FFU);
    raw[2] = (uint8_t)(reg_high >> 8);
    raw[3] = (uint8_t)(reg_high & 0x00FFU);

    memcpy(&value, raw, sizeof(raw));
    return value;
}

/*********************************End of File**********************************/
