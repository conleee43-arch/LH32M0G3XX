/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __MODBUS_RTD_MODBUS_RTU_H
#define __MODBUS_RTD_MODBUS_RTU_H

#ifdef __cplusplus
extern "C" {
#endif

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief Modbus RTU 接收与帧处理基础接口。
 *
 * 该模块负责两类基础能力：
 * 1. 维护从 DMA 环形缓冲区中截取 RTU 帧的接收状态机。
 * 2. 提供帧事件队列、CRC16 计算和帧状态字符串转换等通用能力。
 */

/* Public define -------------------------------------------------------------*/
/* Modbus 广播地址固定为 0。 */
#define MODBUS_RTU_BROADCAST_ADDRESS 0U
/* 地址、功能码和 CRC 至少组成 4 字节的最小 RTU 帧。 */
#define MODBUS_RTU_MIN_FRAME_SIZE 4U
/* 中断到轮询上下文之间最多缓存 4 个待处理帧事件。 */
#define MODBUS_RTU_FRAME_EVENT_QUEUE_CAPACITY 4U

/**
 * @brief RTU 接收状态机的运行状态。
 */
typedef enum {
  MODBUS_RTU_RX_STATE_IDLE = 0,
  MODBUS_RTU_RX_STATE_RECEIVING,
  MODBUS_RTU_RX_STATE_FRAME_READY,
} ModbusRtuRxState;

/**
 * @brief 一帧数据在超时截帧后的判定结果。
 */
typedef enum {
  MODBUS_RTU_FRAME_STATUS_NONE = 0,
  MODBUS_RTU_FRAME_STATUS_OK,
  MODBUS_RTU_FRAME_STATUS_BROADCAST,
  MODBUS_RTU_FRAME_STATUS_CRC_ERROR,
  MODBUS_RTU_FRAME_STATUS_ADDRESS_MISMATCH,
  MODBUS_RTU_FRAME_STATUS_FRAME_TOO_SHORT,
  MODBUS_RTU_FRAME_STATUS_BUFFER_OVERFLOW,
} ModbusRtuFrameStatus;

/**
 * @brief RTU 接收器运行时上下文。
 */
typedef struct {
  ModbusRtuRxState state;          /* 当前接收状态机所处状态。 */
  ModbusRtuFrameStatus lastStatus; /* 最近一次超时判定结果。 */
  uint16_t ringBufferSize;         /* DMA 环形缓冲区总长度。 */
  uint16_t frameStartOffset;       /* 当前帧在环形缓冲区中的起始偏移。 */
  uint16_t lastObservedOffset;     /* 最近一次观测到的 DMA 写偏移。 */
  uint16_t frameLength;            /* 当前帧累计长度。 */
  uint8_t deviceAddress;           /* 本机从站地址。 */
  uint8_t frameAddress;            /* 最近一帧的目标地址。 */
  uint8_t frameFunction;           /* 最近一帧的功能码。 */
  bool overflowed;                 /* 当前帧是否发生过缓冲区溢出。 */
} ModbusRtuReceiver;

/**
 * @brief 记录一次帧结束事件的边界信息。
 */
typedef struct {
  uint16_t frameEndOffset; /* 帧结束时 DMA 写指针偏移。 */
  uint32_t wrapCount;      /* 该帧期间环形缓冲区发生的回卷次数。 */
} ModbusRtuFrameEvent;

/**
 * @brief 供中断与主循环共享的帧事件 FIFO。
 */
typedef struct {
  ModbusRtuFrameEvent events[MODBUS_RTU_FRAME_EVENT_QUEUE_CAPACITY];
  uint8_t readIndex;  /* 下一次弹出的位置。 */
  uint8_t writeIndex; /* 下一次写入的位置。 */
  uint8_t count;      /* 当前缓存的事件个数。 */
  bool overflowed;    /* 是否发生过入队溢出。 */
} ModbusRtuFrameEventQueue;

/**
 * @brief 初始化帧事件队列。
 *
 * @param queue 待初始化的队列对象。
 */
void ModbusRtuFrameEventQueue_Init(ModbusRtuFrameEventQueue *queue);

/**
 * @brief 向队列压入一次帧结束事件。
 *
 * @param queue 目标队列。
 * @param frameEndOffset 该帧结束时的写偏移。
 * @param wrapCount 该帧期间发生的环形缓冲区回卷次数。
 * @return true 压入成功。
 * @return false 队列为空指针或容量已满。
 */
bool ModbusRtuFrameEventQueue_Push(ModbusRtuFrameEventQueue *queue,
                                   uint16_t frameEndOffset,
                                   uint32_t wrapCount);

/**
 * @brief 从队列弹出一条帧事件。
 *
 * @param queue 源队列。
 * @param event 输出的事件对象。
 * @return true 成功弹出一条事件。
 * @return false 队列为空或参数无效。
 */
bool ModbusRtuFrameEventQueue_Pop(ModbusRtuFrameEventQueue *queue,
                                  ModbusRtuFrameEvent *event);

/**
 * @brief 查询队列是否发生过溢出。
 *
 * @param queue 待查询的队列。
 * @return true 曾发生过入队失败。
 * @return false 未发生过入队溢出或参数无效。
 */
bool ModbusRtuFrameEventQueue_HasOverflowed(
    const ModbusRtuFrameEventQueue *queue);

/**
 * @brief 清除队列溢出标志。
 *
 * @param queue 目标队列。
 */
void ModbusRtuFrameEventQueue_ClearOverflow(ModbusRtuFrameEventQueue *queue);

/**
 * @brief 初始化 RTU 接收器上下文。
 *
 * @param receiver 待初始化的接收器对象。
 * @param deviceAddress 本机从站地址。
 * @param ringBufferSize DMA 环形缓冲区大小。
 * @param initialWriteOffset 初始化时刻的 DMA 写偏移。
 */
void ModbusRtuReceiver_Init(ModbusRtuReceiver *receiver, uint8_t deviceAddress,
                            uint16_t ringBufferSize,
                            uint16_t initialWriteOffset);

/**
 * @brief 记录一次新的 DMA 写偏移。
 *
 * @param receiver 接收器对象。
 * @param writeOffset 当前 DMA 写偏移。
 */
void ModbusRtuReceiver_ObserveWriteOffset(ModbusRtuReceiver *receiver,
                                          uint16_t writeOffset);

/**
 * @brief 记录 DMA 写偏移并显式带入回卷次数。
 *
 * @param receiver 接收器对象。
 * @param writeOffset 当前 DMA 写偏移。
 * @param wrapCount 自上次观测以来发生的回卷次数。
 */
void ModbusRtuReceiver_ObserveWriteOffsetWithWraps(
  ModbusRtuReceiver *receiver, uint16_t writeOffset, uint32_t wrapCount);

/**
 * @brief 在空闲超时到来时判定当前帧状态并线性化拷贝数据。
 *
 * @param receiver 接收器对象。
 * @param writeOffset 超时发生时的 DMA 写偏移。
 * @param ringBuffer DMA 环形缓冲区首地址。
 * @param frameBuffer 输出的线性帧缓冲区。
 * @param frameBufferSize 线性帧缓冲区容量。
 * @return ModbusRtuFrameStatus 当前帧的最终判定结果。
 */
ModbusRtuFrameStatus ModbusRtuReceiver_OnFrameTimeout(
    ModbusRtuReceiver *receiver, uint16_t writeOffset,
    const uint8_t *ringBuffer, uint8_t *frameBuffer, uint16_t frameBufferSize);

/**
 * @brief 完成一帧处理后复位接收器状态。
 *
 * @param receiver 接收器对象。
 * @param writeOffset 当前 DMA 写偏移，将作为下一帧起点。
 */
void ModbusRtuReceiver_CompleteFrame(ModbusRtuReceiver *receiver,
                                     uint16_t writeOffset);

/**
 * @brief 计算一段数据的 Modbus CRC16。
 *
 * @param data 输入数据首地址。
 * @param length 数据长度，单位为字节。
 * @return uint16_t 计算得到的 CRC16 值。
 */
uint16_t ModbusRtu_CalculateCrc16(const uint8_t *data, uint16_t length);

/**
 * @brief 校验一帧 RTU 数据的 CRC 是否正确。
 *
 * @param frame 待校验的完整帧。
 * @param length 帧总长度，包含 CRC 两字节。
 * @return true CRC 校验通过。
 * @return false 参数无效或 CRC 校验失败。
 */
bool ModbusRtu_FrameHasValidCrc(const uint8_t *frame, uint16_t length);

/**
 * @brief 将帧状态枚举转换成可打印字符串。
 *
 * @param status 待转换的帧状态。
 * @return const char* 对应的静态字符串常量。
 */
const char *ModbusRtu_FrameStatusToString(ModbusRtuFrameStatus status);

#ifdef __cplusplus
}
#endif

#endif

/*********************************End of File**********************************/