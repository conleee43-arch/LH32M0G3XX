/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __MODBUS_RTD_MODBUS_PORT_H
#define __MODBUS_RTD_MODBUS_PORT_H

#ifdef __cplusplus
extern "C" {
#endif

#include "lh32m0xx_lhl.h"

/**
 * @brief Modbus RTU 端口层接口。
 *
 * 该模块负责串口、DMA、空闲帧定时器和 RS-485 方向控制，向上为应用层
 * 提供完整帧的轮询处理入口，向下对接具体芯片外设。
 */

/* Public define -------------------------------------------------------------*/
/* 通信缓冲区同时作为 DMA 环形接收区和帧线性化缓存的容量基准。 */
#define MODBUS_PORT_MAX_COMM_SIZE 256U
/* 115200-8N1 下使用约 3.5 个字符时间判定 RTU 帧间空闲。 */
#define MODBUS_PORT_IDLE_FRAME_BITS 35U
/* 示例固定工作在 115200 波特率。 */
#define MODBUS_PORT_BAUD_RATE 9600U
/* 默认从站地址。 */
#define MODBUS_PORT_DEVICE_ADDRESS 0x50U

/**
 * @brief 初始化 Modbus 端口层涉及的 GPIO、UART、DMA 和定时器。
 */
void ModbusPort_Init(void);

/**
 * @brief 在主循环中轮询处理待完成的接收帧和状态事件。
 */
void ModbusPort_Poll(void);

/**
 * @brief 由 DMA 回卷中断通知接收缓冲区发生一次回卷。
 */
void ModbusPort_OnRxBufferWrapped(void);

/**
 * @brief 由应用层请求通信参数变更。
 * @param addr 从机地址
 * @param baudCode 波特率编码
 * @param parityCode 校验编码
 * @note 仅做请求登记，由 Apply 函数在安全点实际生效
 */
void ModbusPort_RequestCommReconfig(uint16_t addr, uint16_t baudCode, uint16_t parityCode);

/**
 * @brief 在安全点应用待生效的通信配置
 * @note 由 ModbusApp 在帧处理完成后调用
 */
void ModbusPort_ApplyPendingCommConfigIfNeeded(void);

#ifdef NVR_HOST_TEST
/* Host 测试辅助接口：获取通信重配置统计 */
uint32_t ModbusPort_GetCommReconfigCallCount(void);
void ModbusPort_GetLastRequestedCommConfig(uint16_t *addr, uint16_t *baud, uint16_t *parity);
void ModbusPort_ResetCommReconfigStats(void);

/* Host 测试辅助接口：获取当前生效的通信参数（用于验证 NVR 初始化路径） */
void ModbusPort_GetCurrentCommConfig(uint8_t *slaveAddr, uint8_t *baudCode, uint8_t *parityCode);

/* Host 测试辅助接口：获取通信缓冲区基址（shim 可注入） */
uint32_t ModbusPort_GetBufferBaseAddress(void);
#endif

/**
 * @brief 由空闲帧定时器中断通知当前帧结束。
 */
void ModbusPort_OnIdleFrameDetected(void);

#ifdef __cplusplus
}
#endif

#endif

/*********************************End of File**********************************/