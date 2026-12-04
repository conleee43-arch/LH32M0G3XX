/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __RTD_PROTOCOL_ADAPTER_H
#define __RTD_PROTOCOL_ADAPTER_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdint.h>
#include <stdbool.h>
#include "rtd_protocol.h"
#include "rtd_measurement.h"

/* Public function prototypes --------------------------------------------------*/
/**
 * @brief 将RTD测量结果同步到Modbus寄存器
 * 
 * 该函数将RTD测量结果写入对应的Modbus输入寄存器和离散输入：
 * - CH1温度：地址3-4 (float)
 * - CH2温度：地址5-6 (float)
 * - CH1断线状态：地址7 (discrete input, 0=正常, 1=断线)
 * - CH2断线状态：地址8 (discrete input, 0=正常, 1=断线)
 */
void RtdProtocolAdapter_SyncToModbus(void);

/**
 * @brief 将RTD测量结果更新到协议层快照
 * @param[out] snapshot 协议层快照
 * @param[in] measurements RTD测量结果
 */
void RtdProtocolAdapter_UpdateSnapshot(RtdProtocolSnapshot* snapshot,
                                      const RtdMeasurementResult_t* measurements);

/**
 * @brief 执行协议层命令
 * @param command 要执行的命令
 * @retval 1 成功, 0 失败
 */
uint8_t RtdProtocolAdapter_ExecuteCommand(RtdProtocolCommand command);

#ifdef __cplusplus
}
#endif

#endif /* __RTD_PROTOCOL_ADAPTER_H */

/*********************************End of File**********************************/