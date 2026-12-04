/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "modbus_rtu.h"

#include <stddef.h>

/* Private define ------------------------------------------------------------*/
/* Modbus RTU CRC16 使用 0xFFFF 初值和 0xA001 多项式。 */
#define MODBUS_RTU_CRC16_INITIAL 0xFFFFU
#define MODBUS_RTU_CRC16_POLYNOMIAL 0xA001U

/* Private declaration -------------------------------------------------------*/
/* 计算环形缓冲区从起点前进到终点所跨越的字节数。 */
static uint16_t ModbusRtu_GetDelta(uint16_t startOffset, uint16_t endOffset,
                                   uint16_t ringBufferSize);
/* 将环形缓冲区中的一帧数据线性拷贝到连续缓冲区中。 */
static void ModbusRtu_CopyFromRing(const uint8_t *ringBuffer,
                                   uint16_t ringBufferSize,
                                   uint16_t startOffset, uint8_t *frameBuffer,
                                   uint16_t frameLength);

/* Functions -----------------------------------------------------------------*/
/* 初始化帧事件队列为清空状态。 */
void ModbusRtuFrameEventQueue_Init(ModbusRtuFrameEventQueue *queue) {
  if (queue == NULL) {
    return;
  }

  queue->readIndex = 0U;
  queue->writeIndex = 0U;
  queue->count = 0U;
  queue->overflowed = false;
}

/* 向队列追加一条待处理的帧结束事件。 */
bool ModbusRtuFrameEventQueue_Push(ModbusRtuFrameEventQueue *queue,
                                   uint16_t frameEndOffset,
                                   uint32_t wrapCount) {
  if (queue == NULL) {
    return false;
  }

  if (queue->count >= MODBUS_RTU_FRAME_EVENT_QUEUE_CAPACITY) {
    queue->overflowed = true;
    return false;
  }

  queue->events[queue->writeIndex].frameEndOffset = frameEndOffset;
  queue->events[queue->writeIndex].wrapCount = wrapCount;
  queue->writeIndex = (uint8_t)((queue->writeIndex + 1U) %
                                MODBUS_RTU_FRAME_EVENT_QUEUE_CAPACITY);
  queue->count++;
  return true;
}

/* 以 FIFO 顺序弹出一条帧事件。 */
bool ModbusRtuFrameEventQueue_Pop(ModbusRtuFrameEventQueue *queue,
                                  ModbusRtuFrameEvent *event) {
  if ((queue == NULL) || (event == NULL) || (queue->count == 0U)) {
    return false;
  }

  *event = queue->events[queue->readIndex];
  queue->readIndex = (uint8_t)((queue->readIndex + 1U) %
                               MODBUS_RTU_FRAME_EVENT_QUEUE_CAPACITY);
  queue->count--;
  return true;
}

/* 查询队列是否发生过容量溢出。 */
bool ModbusRtuFrameEventQueue_HasOverflowed(
    const ModbusRtuFrameEventQueue *queue) {
  if (queue == NULL) {
    return false;
  }

  return queue->overflowed;
}

/* 清除队列的溢出标记，便于主循环上报后重新统计。 */
void ModbusRtuFrameEventQueue_ClearOverflow(ModbusRtuFrameEventQueue *queue) {
  if (queue == NULL) {
    return;
  }

  queue->overflowed = false;
}

/* 初始化接收器的地址、缓冲区边界和状态机上下文。 */
void ModbusRtuReceiver_Init(ModbusRtuReceiver *receiver, uint8_t deviceAddress,
                            uint16_t ringBufferSize,
                            uint16_t initialWriteOffset) {
  if (receiver == NULL) {
    return;
  }

  if (ringBufferSize == 0U) {
    ringBufferSize = 1U;
  }

  if (initialWriteOffset >= ringBufferSize) {
    initialWriteOffset = (uint16_t)(initialWriteOffset % ringBufferSize);
  }

  receiver->state = MODBUS_RTU_RX_STATE_IDLE;
  receiver->lastStatus = MODBUS_RTU_FRAME_STATUS_NONE;
  receiver->ringBufferSize = ringBufferSize;
  receiver->frameStartOffset = initialWriteOffset;
  receiver->lastObservedOffset = initialWriteOffset;
  receiver->frameLength = 0U;
  receiver->deviceAddress = deviceAddress;
  receiver->frameAddress = 0U;
  receiver->frameFunction = 0U;
  receiver->overflowed = false;
}

/* 在未显式统计回卷次数时，按单次偏移变化更新接收状态。 */
void ModbusRtuReceiver_ObserveWriteOffset(ModbusRtuReceiver *receiver,
                                          uint16_t writeOffset) {
  ModbusRtuReceiver_ObserveWriteOffsetWithWraps(receiver, writeOffset, 0U);
}

/* 综合写偏移和回卷次数，累计当前帧长度并维护接收状态机。 */
void ModbusRtuReceiver_ObserveWriteOffsetWithWraps(
    ModbusRtuReceiver *receiver, uint16_t writeOffset, uint32_t wrapCount) {
  uint32_t delta;
  uint32_t nextFrameLength;

  if ((receiver == NULL) || (receiver->ringBufferSize == 0U)) {
    return;
  }

  if (writeOffset >= receiver->ringBufferSize) {
    writeOffset = (uint16_t)(writeOffset % receiver->ringBufferSize);
  }

  if ((receiver->state == MODBUS_RTU_RX_STATE_FRAME_READY) ||
      ((writeOffset == receiver->lastObservedOffset) && (wrapCount == 0U))) {
    return;
  }

  delta = (wrapCount * receiver->ringBufferSize) +
          ModbusRtu_GetDelta(receiver->lastObservedOffset, writeOffset,
                             receiver->ringBufferSize);
  if (delta == 0U) {
    return;
  }

  if (receiver->state == MODBUS_RTU_RX_STATE_IDLE) {
    receiver->state = MODBUS_RTU_RX_STATE_RECEIVING;
    receiver->frameStartOffset = receiver->lastObservedOffset;
    receiver->frameLength = 0U;
    receiver->overflowed = false;
  }

  nextFrameLength = (uint32_t)receiver->frameLength + delta;
  if (nextFrameLength > receiver->ringBufferSize) {
    receiver->frameLength = receiver->ringBufferSize;
    receiver->overflowed = true;
  } else {
    receiver->frameLength = (uint16_t)nextFrameLength;
  }

  receiver->lastObservedOffset = writeOffset;
}

/* 在 3.5 字符空闲超时后判定当前帧是否合法并完成线性化拷贝。 */
ModbusRtuFrameStatus ModbusRtuReceiver_OnFrameTimeout(
    ModbusRtuReceiver *receiver, uint16_t writeOffset,
    const uint8_t *ringBuffer, uint8_t *frameBuffer, uint16_t frameBufferSize) {
  ModbusRtuFrameStatus status;

  if ((receiver == NULL) || (receiver->ringBufferSize == 0U)) {
    return MODBUS_RTU_FRAME_STATUS_NONE;
  }

  if (writeOffset >= receiver->ringBufferSize) {
    writeOffset = (uint16_t)(writeOffset % receiver->ringBufferSize);
  }

  receiver->lastObservedOffset = writeOffset;
  receiver->frameAddress = 0U;
  receiver->frameFunction = 0U;

  if (receiver->state != MODBUS_RTU_RX_STATE_RECEIVING) {
    receiver->lastStatus = MODBUS_RTU_FRAME_STATUS_NONE;
    return MODBUS_RTU_FRAME_STATUS_NONE;
  }

  receiver->state = MODBUS_RTU_RX_STATE_FRAME_READY;
  if ((receiver->frameLength == 0U) || (ringBuffer == NULL) ||
      (frameBuffer == NULL) || (frameBufferSize < receiver->frameLength) ||
      receiver->overflowed) {
    status = MODBUS_RTU_FRAME_STATUS_BUFFER_OVERFLOW;
  } else {
    ModbusRtu_CopyFromRing(ringBuffer, receiver->ringBufferSize,
                           receiver->frameStartOffset, frameBuffer,
                           receiver->frameLength);
    receiver->frameAddress = frameBuffer[0];
    if (receiver->frameLength > 1U) {
      receiver->frameFunction = frameBuffer[1];
    }

    if (receiver->frameLength < MODBUS_RTU_MIN_FRAME_SIZE) {
      status = MODBUS_RTU_FRAME_STATUS_FRAME_TOO_SHORT;
    } else if (!ModbusRtu_FrameHasValidCrc(frameBuffer, receiver->frameLength)) {
      status = MODBUS_RTU_FRAME_STATUS_CRC_ERROR;
    } else if (receiver->frameAddress == receiver->deviceAddress) {
      status = MODBUS_RTU_FRAME_STATUS_OK;
    } else if (receiver->frameAddress == MODBUS_RTU_BROADCAST_ADDRESS) {
      status = MODBUS_RTU_FRAME_STATUS_BROADCAST;
    } else {
      status = MODBUS_RTU_FRAME_STATUS_ADDRESS_MISMATCH;
    }
  }

  receiver->lastStatus = status;
  return status;
}

/* 完成一帧处理后回到 IDLE，下一帧从当前写偏移重新开始统计。 */
void ModbusRtuReceiver_CompleteFrame(ModbusRtuReceiver *receiver,
                                     uint16_t writeOffset) {
  if ((receiver == NULL) || (receiver->ringBufferSize == 0U)) {
    return;
  }

  if (writeOffset >= receiver->ringBufferSize) {
    writeOffset = (uint16_t)(writeOffset % receiver->ringBufferSize);
  }

  receiver->state = MODBUS_RTU_RX_STATE_IDLE;
  receiver->lastStatus = MODBUS_RTU_FRAME_STATUS_NONE;
  receiver->frameStartOffset = writeOffset;
  receiver->lastObservedOffset = writeOffset;
  receiver->frameLength = 0U;
  receiver->frameAddress = 0U;
  receiver->frameFunction = 0U;
  receiver->overflowed = false;
}

/* 按 Modbus 规范逐字节、逐位计算 CRC16。 */
uint16_t ModbusRtu_CalculateCrc16(const uint8_t *data, uint16_t length) {
  uint16_t crcValue = MODBUS_RTU_CRC16_INITIAL;
  uint16_t index;
  uint8_t bitIndex;

  if (data == NULL) {
    return 0U;
  }

  for (index = 0U; index < length; index++) {
    crcValue ^= data[index];
    for (bitIndex = 0U; bitIndex < 8U; bitIndex++) {
      if ((crcValue & 0x0001U) != 0U) {
        crcValue = (uint16_t)((crcValue >> 1) ^ MODBUS_RTU_CRC16_POLYNOMIAL);
      } else {
        crcValue >>= 1;
      }
    }
  }

  return crcValue;
}

/* 通过整帧 CRC 余数是否为 0 判定帧校验结果。 */
bool ModbusRtu_FrameHasValidCrc(const uint8_t *frame, uint16_t length) {
  if ((frame == NULL) || (length < MODBUS_RTU_MIN_FRAME_SIZE)) {
    return false;
  }

  return ModbusRtu_CalculateCrc16(frame, length) == 0U;
}

/* 将帧状态枚举转换为日志输出使用的静态字符串。 */
const char *ModbusRtu_FrameStatusToString(ModbusRtuFrameStatus status) {
  switch (status) {
  case MODBUS_RTU_FRAME_STATUS_OK:
    return "ok";
  case MODBUS_RTU_FRAME_STATUS_BROADCAST:
    return "broadcast";
  case MODBUS_RTU_FRAME_STATUS_CRC_ERROR:
    return "crc_error";
  case MODBUS_RTU_FRAME_STATUS_ADDRESS_MISMATCH:
    return "address_mismatch";
  case MODBUS_RTU_FRAME_STATUS_FRAME_TOO_SHORT:
    return "frame_too_short";
  case MODBUS_RTU_FRAME_STATUS_BUFFER_OVERFLOW:
    return "buffer_overflow";
  case MODBUS_RTU_FRAME_STATUS_NONE:
  default:
    return "none";
  }
}

/* 计算环形缓冲区内从 startOffset 到 endOffset 的前进距离。 */
static uint16_t ModbusRtu_GetDelta(uint16_t startOffset, uint16_t endOffset,
                                   uint16_t ringBufferSize) {
  if (endOffset >= startOffset) {
    return (uint16_t)(endOffset - startOffset);
  }

  return (uint16_t)(ringBufferSize - startOffset + endOffset);
}

/* 将可能跨越缓冲区尾部的一帧数据按顺序复制到线性缓存中。 */
static void ModbusRtu_CopyFromRing(const uint8_t *ringBuffer,
                                   uint16_t ringBufferSize,
                                   uint16_t startOffset, uint8_t *frameBuffer,
                                   uint16_t frameLength) {
  uint16_t index;
  uint16_t currentOffset = startOffset;

  for (index = 0U; index < frameLength; index++) {
    frameBuffer[index] = ringBuffer[currentOffset];
    currentOffset++;
    if (currentOffset >= ringBufferSize) {
      currentOffset = 0U;
    }
  }
}

/*********************************End of File**********************************/