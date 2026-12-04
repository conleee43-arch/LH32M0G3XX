/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __RTD_UTILS_H
#define __RTD_UTILS_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>

/* Public function prototypes --------------------------------------------------*/
/**
 * @brief 将浮点数写入到一对Modbus输入寄存器中（小端字节序）
 * @param start_address 起始寄存器地址
 * @param value 要写入的浮点数值
 */
void RtdUtils_FloatToInputRegisters(uint16_t start_address, float value);

/**
 * @brief 将浮点数编码成两个 Modbus 16 位寄存器字。
 * @param value 要编码的浮点数
 * @param[out] first_word 第一个寄存器字
 * @param[out] second_word 第二个寄存器字
 */
void RtdUtils_FloatToRegisterWords(float value,
                                   uint16_t* first_word,
                                   uint16_t* second_word);

/**
 * @brief 将两个 Modbus 16 位寄存器字解码为浮点数。
 * @param first_word 第一个寄存器字
 * @param second_word 第二个寄存器字
 * @return 解码后的浮点数
 */
float RtdUtils_RegisterWordsToFloat(uint16_t first_word, uint16_t second_word);

/**
 * @brief 将整数值写入到一对Modbus输入寄存器中
 * @param start_address 起始寄存器地址
 * @param value 要写入的整数值
 */
void RtdUtils_Int32ToInputRegisters(uint16_t start_address, int32_t value);

/**
 * @brief 从一对Modbus输入寄存器中读取浮点数值
 * @param start_address 起始寄存器地址
 * @return 解析出的浮点数
 */
float RtdUtils_InputRegistersToFloat(uint16_t start_address);

/**
 * @brief 从一对Modbus输入寄存器中读取整数值
 * @param start_address 起始寄存器地址
 * @return 解析出的整数
 */
int32_t RtdUtils_InputRegistersToInt32(uint16_t start_address);

#ifdef __cplusplus
}
#endif

#endif /* __RTD_UTILS_H */

/*********************************End of File**********************************/
