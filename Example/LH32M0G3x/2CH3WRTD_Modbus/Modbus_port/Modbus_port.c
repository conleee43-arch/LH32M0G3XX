/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "Modbus_port.h"
#include "log/log.h"
#include "modbus_app.h"
#include "modbus_rtu.h"
#include "nvr/nvr_params.h"
#include <stddef.h>
#include <stdint.h>

/* DMA 描述符需要 32 字节对齐，便于同时兼容编辑器智能感知和真实编译器。 */
#if defined(__INTELLISENSE__)
#define MODBUS_PORT_DMA_ALIGN_32
#else
#define MODBUS_PORT_DMA_ALIGN_32 __attribute__((aligned(32)))
#endif

#define MODBUS_PORT_PTR_TO_U32(ptr) ((uint32_t)(uintptr_t)(ptr))
#define MODBUS_PORT_PTR_TO_I32(ptr) ((int32_t)(intptr_t)(ptr))

/* Private define ------------------------------------------------------------*/
/* UART1、RS-485 方向引脚和 DMA 请求源的板级映射定义。 */
#define MODBUS_RTD_RS485_DIR_GPIO pGPIO0
#define MODBUS_RTD_RS485_DIR_PIN GPIO_PIN_3
#define MODBUS_RTD_RS485_RX_LEVEL GPIO_PIN_SET
#define MODBUS_RTD_RS485_TX_LEVEL GPIO_PIN_RESET
#define MODBUS_RTD_UART_PORT pGPIO1
#define MODBUS_RTD_UART_RX_PIN GPIO_PIN_0
#define MODBUS_RTD_UART_TX_PIN GPIO_PIN_1
#define MODBUS_RTD_UART_RX_AF GPIO1_0_AF_SIN1
#define MODBUS_RTD_UART_TX_AF GPIO1_1_AF_SOUT1
#define MODBUS_RTD_UART_INSTANCE pUART1
#define MODBUS_RTD_UART_RX_REQUEST_SOURCE REQUEST_SOURCE_UART1_RX
#undef TCD_COUNT  /* lh32m0g3x_lhl_config.h 已定义，消除重定义警告 */
#define TCD_COUNT 2U

/* Private declaration -------------------------------------------------------*/
/* 初始化 Modbus 串口和 RS-485 相关 GPIO。 */
static void ModbusPort_GPIO_Config(void);
/* 初始化 UART1 为 RTU 通信参数。 */
static void UART1_Config(void);
/* 配置 BTIM1 以检测帧间空闲。 */
static void BTIM1_Config(void);
/* 将 UART1_RX 请求连接到 DMA 通道。 */
static void DMAMUX_Config(void);
/* 配置 DMA 环形接收和定时器控制链。 */
static void DMA_Config(void);
/* 设置 RS-485 收发器方向控制电平。 */
static void RS485_SetDirection(GPIO_PinState direction);
/* 切换到 RS-485 接收状态。 */
static void RS485_SetReceiveMode(void);
/* 切换到 RS-485 发送状态。 */
static void RS485_SetTransmitMode(void);
/* 等待 UART 移位寄存器彻底发送完成。 */
static void RS485_WaitForTransmitComplete(void);
/* 对一帧完成接收的数据执行 RTU 判定、应用分发和日志打印。 */
static void ProcessReceivedFrame(uint16_t frameEndOffset, uint32_t wrappedCount);
/* 通过 UART1 发送一帧完整的 RTU 应答。 */
static void TransmitFrame(const uint8_t *frame, uint16_t length);
/* 打印 CRC 错误帧的接收值与期望值。 */
static void LogCrcErrorDetails(void);
/* 打印写请求生效后的对象值，便于联调观察。 */
static void LogWriteValues(const ModbusAppRequestResult *appResult);
/* 从共享事件队列中安全弹出一条帧事件。 */
static bool PopPendingFrameEvent(ModbusRtuFrameEvent *frameEvent);
/* 读取并清除帧事件队列溢出标志。 */
static bool ConsumeFrameQueueOverflowFlag(void);
/* 读取并清除 DMA 回卷计数。 */
static uint32_t ConsumeRxBufferWrapCount(void);
/* 取得当前 DMA 写指针在环形缓冲区中的偏移。 */
static uint32_t GetCurrentBufferOffset(void);
/* 将 DMA 目标地址换算为通信缓冲区偏移。 */
static uint32_t GetBufferOffset(uint32_t address);
/* 根据编码值获取实际波特率。 */
static uint32_t ModbusPort_GetBaudFromCode(uint16_t baudCode);
/* 根据编码值获取实际校验配置（固件路径使用 uint16_t）。 */
static uint16_t ModbusPort_GetParityFromCode(uint16_t parityCode);
/* 配置 UART1 为指定通信参数。 */
static void UART1_ConfigWithParams(uint32_t baudRate, uint16_t parity);
/* 配置 BTIM1 为指定波特率对应的帧间空闲检测周期。 */
static void BTIM1_ConfigWithParams(uint32_t baudRate);

/* Private variable ----------------------------------------------------------*/
/* 端口层运行时状态，包括 DMA 控制块、接收器上下文和收发缓存。 */
static volatile uint32_t s_dmaWrapCount;
static DMA_HandleTypeDef s_hDMA0;
static DMA_HandleTypeDef s_hDMA1;
static DMA_InitTypeDef s_dmaInitStructure[TCD_COUNT];
static DMA_DES_N_TypeDef s_tcdQueue[TCD_COUNT] MODBUS_PORT_DMA_ALIGN_32;
static uint32_t s_bTimerCtrlValue[TCD_COUNT];
static ModbusRtuFrameEventQueue s_frameEventQueue;
static ModbusRtuReceiver s_receiver;
static uint8_t s_commBuffer[MODBUS_PORT_MAX_COMM_SIZE];
static uint8_t s_frameBuffer[MODBUS_PORT_MAX_COMM_SIZE];
static uint8_t s_replyBuffer[MODBUS_PORT_MAX_COMM_SIZE];

#ifdef NVR_HOST_TEST
/* NVR_HOST_TEST 模式：允许 host shim 覆盖 RX 缓冲区与其基址。 */
__attribute__((weak))
uint8_t *ModbusPort_GetRxBuffer(void) {
  return s_commBuffer;
}

__attribute__((weak))
uint32_t ModbusPort_GetBufferBaseAddress(void) {
  return MODBUS_PORT_PTR_TO_U32(ModbusPort_GetRxBuffer());
}
#endif

/* Pending 通信配置状态（用于延迟生效机制） */
static uint8_t s_pendingCommConfigValid;
static uint16_t s_pendingSlaveAddr;
static uint16_t s_pendingBaudCode;
static uint16_t s_pendingParityCode;

/* 当前运行的通信配置状态 */
static uint16_t s_currentSlaveAddr;
static uint16_t s_currentBaudCode;
static uint16_t s_currentParityCode;

/* 波特率编码到实际波特率的映射表 */
/* 波特率编码表 - 必须与应用层 NVR_DEFAULT_BAUD_CODE 及上位机 debug_page.py 契约一致
 * 上位机定义: 0=1200, 1=2400, 2=4800, 3=9600, 4=14400, 5=19200, 6=38400, 7=56000, 8=57600, 9=115200 */
static const uint32_t s_baudCodeToBaud[] = {
    1200U,   /* 0 */
    2400U,   /* 1 */
    4800U,   /* 2 */
    9600U,   /* 3 - 应用层默认值 */
    14400U,  /* 4 */
    19200U,  /* 5 */
    38400U,  /* 6 */
    56000U,  /* 7 */
    57600U,  /* 8 */
    115200U  /* 9 */
};
#define BAUD_CODE_MAX (sizeof(s_baudCodeToBaud) / sizeof(s_baudCodeToBaud[0]) - 1U)

/* 校验位编码到 UART 校验配置的映射（使用 uint16_t，与固件 lh32m0g3x_uart.h 一致） */
static const uint16_t s_parityCodeToParity[] = {
    UART_Parity_None,  /* 0: 无校验 */
    UART_Parity_Odd,   /* 1: 奇校验 */
    UART_Parity_Even   /* 2: 偶校验 */
};
#define PARITY_CODE_MAX (sizeof(s_parityCodeToParity) / sizeof(s_parityCodeToParity[0]) - 1U)

#ifdef NVR_HOST_TEST
/* Host 测试统计桩 */
static uint32_t g_commReconfigCallCount;
static uint16_t g_lastRequestedAddr;
static uint16_t g_lastRequestedBaud;
static uint16_t g_lastRequestedParity;
#endif

/* 标记：最近一次 ApplyPending 已重新初始化接收器，后续 CompleteFrame 应跳过 */
static uint8_t s_reconfigJustApplied = 0U;

/* Functions -----------------------------------------------------------------*/
/* 初始化端口层全部外设资源，并建立接收状态机初始上下文。 */
void ModbusPort_Init(void) {
  uint32_t initialOffset;
  uint16_t nvSlaveAddr;
  uint16_t nvBaudCode;
  uint16_t nvParityCode;
  uint32_t nvBaudRate;
  uint16_t nvParity;

#ifndef NVR_HOST_TEST
  /* 从 NVR 读取通信参数（主程序中 NVR_Init() 已先于本函数调用） */
  nvSlaveAddr = (uint16_t)NVR_GetSlaveAddr();
  nvBaudCode = (uint16_t)NVR_GetBaudCode();
  nvParityCode = (uint16_t)NVR_GetParityCode();
  nvBaudRate = ModbusPort_GetBaudFromCode(nvBaudCode);
  nvParity = ModbusPort_GetParityFromCode(nvParityCode);

  ModbusPort_GPIO_Config();
  UART1_ConfigWithParams(nvBaudRate, nvParity);
  BTIM1_ConfigWithParams(nvBaudRate);
  DMAMUX_Config();
  DMA_Config();
#else
  /* Host 测试：读取 NVR（shim 在 ModbusPort_Init() 之前已注入参数） */
  nvSlaveAddr = (uint16_t)NVR_GetSlaveAddr();
  nvBaudCode = (uint16_t)NVR_GetBaudCode();
  nvParityCode = (uint16_t)NVR_GetParityCode();
  nvBaudRate = ModbusPort_GetBaudFromCode(nvBaudCode);
  nvParity = ModbusPort_GetParityFromCode(nvParityCode);

  ModbusPort_GPIO_Config();
  UART1_ConfigWithParams(nvBaudRate, nvParity);
  BTIM1_ConfigWithParams(nvBaudRate);
  DMAMUX_Config();
  DMA_Config();
#endif

  /* 同步当前运行配置状态 */
  s_currentSlaveAddr = (uint8_t)nvSlaveAddr;
  s_currentBaudCode = (uint8_t)nvBaudCode;
  s_currentParityCode = (uint8_t)nvParityCode;

  initialOffset = GetCurrentBufferOffset();
  s_dmaWrapCount = 0U;
  ModbusRtuFrameEventQueue_Init(&s_frameEventQueue);
  ModbusApp_Init();
  ModbusRtuReceiver_Init(&s_receiver, (uint8_t)nvSlaveAddr,
                         MODBUS_PORT_MAX_COMM_SIZE, (uint16_t)initialOffset);
}

/* 在主循环中消费待处理帧、处理溢出并跟踪接收状态转换。 */
void ModbusPort_Poll(void) {
  ModbusRtuFrameEvent frameEvent;
  uint32_t wrappedCount;
  uint16_t currentOffset;
  ModbusRtuRxState previousState;

  while (PopPendingFrameEvent(&frameEvent)) {
    ProcessReceivedFrame(frameEvent.frameEndOffset, frameEvent.wrapCount);
  }

  if (ConsumeFrameQueueOverflowFlag()) {
    currentOffset = (uint16_t)GetCurrentBufferOffset();
    ModbusRtuReceiver_CompleteFrame(&s_receiver, currentOffset);
    Log_Printf("RTU rx: frame queue overflow, receiver resynced\r\n");
  }

  wrappedCount = ConsumeRxBufferWrapCount();
  currentOffset = (uint16_t)GetCurrentBufferOffset();
  previousState = s_receiver.state;
  ModbusRtuReceiver_ObserveWriteOffsetWithWraps(&s_receiver, currentOffset,
                                                wrappedCount);
  if ((previousState == MODBUS_RTU_RX_STATE_IDLE) &&
      (s_receiver.state == MODBUS_RTU_RX_STATE_RECEIVING)) {
    Log_Printf("RTU rx: state=RECEIVING\r\n");
  }
}

/* 由 DMA 主循环回卷中断累计一次环形缓冲区回卷。 */
void ModbusPort_OnRxBufferWrapped(void) { s_dmaWrapCount++; }

/* 由空闲帧中断上报一帧结束边界，并放入待处理队列。 */
void ModbusPort_OnIdleFrameDetected(void) {
  uint16_t frameEndOffset = (uint16_t)GetCurrentBufferOffset();
  uint32_t frameWrapCount = s_dmaWrapCount;

  s_dmaWrapCount = 0U;
  (void)ModbusRtuFrameEventQueue_Push(&s_frameEventQueue, frameEndOffset,
                                      frameWrapCount);
}

/* 请求通信配置变更（仅登记 pending，由 Apply 在安全点生效） */
void ModbusPort_RequestCommReconfig(uint16_t addr, uint16_t baudCode, uint16_t parityCode) {
  s_pendingCommConfigValid = 1U;
  s_pendingSlaveAddr = addr;
  s_pendingBaudCode = baudCode;
  s_pendingParityCode = parityCode;

#ifdef NVR_HOST_TEST
  g_commReconfigCallCount++;
  g_lastRequestedAddr = addr;
  g_lastRequestedBaud = baudCode;
  g_lastRequestedParity = parityCode;
#endif
}

/* 在安全点应用待生效的通信配置 */
void ModbusPort_ApplyPendingCommConfigIfNeeded(void) {
  if (!s_pendingCommConfigValid) {
    return;
  }

  /* 计算实际的波特率和校验配置 */
  uint32_t newBaudRate = ModbusPort_GetBaudFromCode(s_pendingBaudCode);
  uint16_t newParity = ModbusPort_GetParityFromCode(s_pendingParityCode);

  /* 暂停 BTIM1 定时器（停止空闲帧检测） */
  LHL_BTIM_Stop(BTIMER_1);

  /* 等待当前字符发送完成 */
  RS485_WaitForTransmitComplete();

  /* 重新配置 UART1 */
  UART1_ConfigWithParams(newBaudRate, newParity);

  /* 重新配置 BTIM1（使用新波特率计算帧间空闲周期） */
  BTIM1_ConfigWithParams(newBaudRate);

  /* 同步 DMA 缓冲区状态（重新初始化接收器） */
  uint32_t currentOffset = GetCurrentBufferOffset();
  ModbusRtuReceiver_Init(&s_receiver, s_pendingSlaveAddr,
                         MODBUS_PORT_MAX_COMM_SIZE, (uint16_t)currentOffset);

  /* 更新当前运行配置状态 */
  s_currentSlaveAddr = s_pendingSlaveAddr;
  s_currentBaudCode = s_pendingBaudCode;
  s_currentParityCode = s_pendingParityCode;

  /* 清除 pending 标记并标记已重配置，避免后续 CompleteFrame 覆盖新状态 */
  s_pendingCommConfigValid = 0U;
  s_reconfigJustApplied = 1U;
}

#ifdef NVR_HOST_TEST
/* Host 测试辅助函数：获取通信重配置调用次数 */
uint32_t ModbusPort_GetCommReconfigCallCount(void) {
  return g_commReconfigCallCount;
}

/* Host 测试辅助函数：获取最后一次申请的通信参数 */
void ModbusPort_GetLastRequestedCommConfig(uint16_t *addr, uint16_t *baud, uint16_t *parity) {
  if (addr) *addr = g_lastRequestedAddr;
  if (baud) *baud = g_lastRequestedBaud;
  if (parity) *parity = g_lastRequestedParity;
}

/* Host 测试辅助函数：重置统计桩 */
void ModbusPort_ResetCommReconfigStats(void) {
  g_commReconfigCallCount = 0U;
  g_lastRequestedAddr = 0U;
  g_lastRequestedBaud = 0U;
  g_lastRequestedParity = 0U;
}

/* Host 测试辅助函数：获取当前生效的通信参数 */
void ModbusPort_GetCurrentCommConfig(uint8_t *slaveAddr, uint8_t *baudCode, uint8_t *parityCode) {
  if (slaveAddr)   *slaveAddr   = (uint8_t)s_currentSlaveAddr;
  if (baudCode)    *baudCode    = (uint8_t)s_currentBaudCode;
  if (parityCode) *parityCode  = (uint8_t)s_currentParityCode;
}
#endif

/* 内部辅助函数：根据编码值获取实际波特率，范围外时返回默认 9600 */
static uint32_t ModbusPort_GetBaudFromCode(uint16_t baudCode) {
  if (baudCode > BAUD_CODE_MAX) {
    return 9600U;
  }
  return s_baudCodeToBaud[baudCode];
}

/* 内部辅助函数：根据编码值获取实际校验配置，范围外时返回 None */
static uint16_t ModbusPort_GetParityFromCode(uint16_t parityCode) {
  if (parityCode > PARITY_CODE_MAX) {
    return UART_Parity_None;
  }
  return s_parityCodeToParity[parityCode];
}

/* 内部辅助函数：根据当前波特率计算 3.5 字符时间的 BTIM 周期值 */
static uint16_t ModbusPort_CalcIdleFrameValue(uint32_t baudRate) {
  return (uint16_t)(((uint32_t)LHL_RCC_GetHCLKFreq() *
                     MODBUS_PORT_IDLE_FRAME_BITS / baudRate) -
                    1U);
}

/* 配置 UART1 收发引脚以及 RS-485 方向控制引脚。 */
static void ModbusPort_GPIO_Config(void) {
  GPIO_InitTypeDef GPIO_InitStructure;

  GPIO_InitStructure.Pin = MODBUS_RTD_UART_RX_PIN;
  GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
  GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
  GPIO_InitStructure.Pull = GPIO_NOPULL;
  GPIO_InitStructure.SchmittTrigger = ENABLE;
  GPIO_InitStructure.Alternate = MODBUS_RTD_UART_RX_AF;
  LHL_GPIO_Init(MODBUS_RTD_UART_PORT, &GPIO_InitStructure);

  GPIO_InitStructure.Pin = MODBUS_RTD_UART_TX_PIN;
  GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
  GPIO_InitStructure.Pull = GPIO_NOPULL;
  GPIO_InitStructure.SchmittTrigger = DISABLE;
  GPIO_InitStructure.Alternate = MODBUS_RTD_UART_TX_AF;
  LHL_GPIO_Init(MODBUS_RTD_UART_PORT, &GPIO_InitStructure);

  GPIO_InitStructure.Pin = MODBUS_RTD_RS485_DIR_PIN;
  GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
  GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
  GPIO_InitStructure.Pull = GPIO_NOPULL;
  GPIO_InitStructure.SchmittTrigger = DISABLE;
  GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;
  LHL_GPIO_Init(MODBUS_RTD_RS485_DIR_GPIO, &GPIO_InitStructure);

  RS485_SetReceiveMode();
}

/* 内部辅助函数：配置 UART1 为指定通信参数。 */
static void UART1_ConfigWithParams(uint32_t baudRate, uint16_t parity) {
  UART_InitTypeDef UART_InitStructure;

  UART_InitStructure.UART_BaudRate = baudRate;
  UART_InitStructure.UART_WordLength = UART_WordLength_8b;
  UART_InitStructure.UART_StopBits = UART_StopBits_1;
  UART_InitStructure.UART_Parity = parity;
  if (LHL_UART_Init(MODBUS_RTD_UART_INSTANCE, &UART_InitStructure) != LHL_OK) {
    while (1) {
    }
  }
}

/* 内部辅助函数：配置 BTIM1 为指定波特率对应的帧间空闲检测周期。 */
static void BTIM1_ConfigWithParams(uint32_t baudRate) {
  BTIM_Base_InitTypeDef BTIM_InitStructure;
  uint16_t IdleFrameValue;

  BTIM_InitStructure.MDIS = ENABLE;
  BTIM_InitStructure.FreezingMode = DISABLE;
  BTIM_InitStructure.ChainedMode = DISABLE;
  LHL_BTIM_Base_Init(pBTIM, &BTIM_InitStructure);

  IdleFrameValue = ModbusPort_CalcIdleFrameValue(baudRate);
  LHL_BTIM_SetPeriod(BTIMER_1, IdleFrameValue);

  s_bTimerCtrlValue[0] = 0U;
  s_bTimerCtrlValue[1] = BTIM_TCTRL_TEN_Msk | BTIM_TCTRL_TIE_Msk;

  LHL_BTIM_ITConfig(BTIMER_1, ENABLE);
  NVIC_EnableIRQ(TIM6_IRQn);
}

/* 将 UART1 配置为 Modbus RTU 所需的默认参数（9600-8N1）。 */
static void UART1_Config(void) {
  UART1_ConfigWithParams(MODBUS_PORT_BAUD_RATE, UART_Parity_None);
}

/* 设置 BTIM1 周期，使用 3.5 字符时间检测一帧结束。 */
static void BTIM1_Config(void) {
  BTIM1_ConfigWithParams(MODBUS_PORT_BAUD_RATE);
}

/* 将 UART1 接收请求接入 DMA 通道 0。 */
static void DMAMUX_Config(void) {
  DMAMUX_InitTypeDef DMAMUX_InitStructure;

  DMAMUX_InitStructure.DMA_Channel = DMA_CHANNEL_0;
  DMAMUX_InitStructure.Request_Source = MODBUS_RTD_UART_RX_REQUEST_SOURCE;
  DMAMUX_InitStructure.Periodic_Trigger = DISABLE;
  DMAMUX_InitStructure.Cmd = ENABLE;
  LHL_DMAMUX_Init(&DMAMUX_InitStructure);
}

/* 配置 DMA0 环形接收以及 DMA1 对定时器控制寄存器的散列链传输。 */
static void DMA_Config(void) {
  s_hDMA0.Channel = DMA_CHANNEL_0;
  s_hDMA0.Request = DMA_HARDWARE_REQUEST;
  s_hDMA0.Mode = DMA_CHAINING_MODE;
  s_hDMA0.Init.Direction = DMA_PERIPH_TO_MEMORY;
  s_hDMA0.Init.Src_Address =
      MODBUS_PORT_PTR_TO_U32(&MODBUS_RTD_UART_INSTANCE->RBR_THR_DLL);
#ifdef NVR_HOST_TEST
  s_hDMA0.Init.Dest_Address = ModbusPort_GetBufferBaseAddress();
#else
  s_hDMA0.Init.Dest_Address = MODBUS_PORT_PTR_TO_U32(s_commBuffer);
#endif
  s_hDMA0.Init.Data_Width = DMA_DATA_WIDTH_1B;
  s_hDMA0.Init.Data_Size = 1U;
  s_hDMA0.Init.Repetition = MODBUS_PORT_MAX_COMM_SIZE;
  s_hDMA0.Init.Trans_Mode = DMA_CYCLIC_TRANSMISSION;
  s_hDMA0.Init.Chaining = TO_DMA_CHANNEL_1;
  if (LHL_DMA_Init(&s_hDMA0) != LHL_OK) {
    while (1) {
    }
  }
  LHL_DMA_ITConfig(&s_hDMA0, DMA_IT_MAJOR, ENABLE);
  NVIC_EnableIRQ(DMA1_CH0_IRQn);

  s_hDMA1.Channel = DMA_CHANNEL_1;
  s_hDMA1.Request = DMA_HARDWARE_REQUEST;
  s_hDMA1.Mode = DMA_SCATTER_GATHER_MODE;
  s_hDMA1.TCD_Count = TCD_COUNT;
  s_hDMA1.TCD_List = s_tcdQueue;
  s_hDMA1.TCD_Init = s_dmaInitStructure;

  s_dmaInitStructure[0].Direction = DMA_MEMORY_TO_PERIPH;
  s_dmaInitStructure[0].Src_Address = MODBUS_PORT_PTR_TO_U32(&s_bTimerCtrlValue[0]);
  s_dmaInitStructure[0].Dest_Address =
      MODBUS_PORT_PTR_TO_U32(&pBTIM->TCTRL_1);
  s_dmaInitStructure[0].Data_Width = DMA_DATA_WIDTH_4B;
  s_dmaInitStructure[0].Data_Size = 1U;
  s_dmaInitStructure[0].Repetition = 1U;
  s_dmaInitStructure[0].Trans_Mode = DMA_CYCLIC_TRANSMISSION;
  s_dmaInitStructure[0].TCD_Address = MODBUS_PORT_PTR_TO_I32(&s_tcdQueue[1]);
  s_dmaInitStructure[0].Auto_Start = DISABLE;
  s_dmaInitStructure[0].INT_Major = DISABLE;
  s_dmaInitStructure[0].INT_Half = DISABLE;
  s_dmaInitStructure[0].Chaining = TO_DMA_CHANNEL_NONE;

  s_dmaInitStructure[1].Direction = DMA_MEMORY_TO_PERIPH;
  s_dmaInitStructure[1].Src_Address = MODBUS_PORT_PTR_TO_U32(&s_bTimerCtrlValue[1]);
  s_dmaInitStructure[1].Dest_Address =
      MODBUS_PORT_PTR_TO_U32(&pBTIM->TCTRL_1);
  s_dmaInitStructure[1].Data_Width = DMA_DATA_WIDTH_4B;
  s_dmaInitStructure[1].Data_Size = 1U;
  s_dmaInitStructure[1].Repetition = 1U;
  s_dmaInitStructure[1].Trans_Mode = DMA_CYCLIC_TRANSMISSION;
  s_dmaInitStructure[1].TCD_Address = MODBUS_PORT_PTR_TO_I32(&s_tcdQueue[0]);
  s_dmaInitStructure[1].Auto_Start = ENABLE;
  s_dmaInitStructure[1].INT_Major = DISABLE;
  s_dmaInitStructure[1].INT_Half = DISABLE;
  s_dmaInitStructure[1].Chaining = TO_DMA_CHANNEL_NONE;
  if (LHL_DMA_Init(&s_hDMA1) != LHL_OK) {
    while (1) {
    }
  }

  LHL_DMA_Start(&s_hDMA0);
}

/* 按目标电平驱动 RS-485 方向脚。 */
static void RS485_SetDirection(GPIO_PinState direction) {
  LHL_GPIO_WritePin(MODBUS_RTD_RS485_DIR_GPIO, MODBUS_RTD_RS485_DIR_PIN,
                    direction);
}

/* 进入接收模式，允许总线接收主站请求。 */
static void RS485_SetReceiveMode(void) {
  RS485_SetDirection(MODBUS_RTD_RS485_RX_LEVEL);
}

/* 进入发送模式，准备输出从站应答帧。 */
static void RS485_SetTransmitMode(void) {
  RS485_SetDirection(MODBUS_RTD_RS485_TX_LEVEL);
}

/* 等待 UART1 发送移位寄存器清空，避免 RS-485 过早切回接收。 */
static void RS485_WaitForTransmitComplete(void) {
  uint16_t timeout = 0xFFFFU;

  while ((RESET == LHL_UART_GetFlag(MODBUS_RTD_UART_INSTANCE, UART_FLAG_TEMT)) &&
         (timeout-- != 0U)) {
  }
}

/* 将一帧数据从端口层交给 RTU 和应用层，并输出对应日志。 */
static void ProcessReceivedFrame(uint16_t frameEndOffset, uint32_t wrappedCount) {
  ModbusAppRequestResult appResult;
  ModbusRtuFrameStatus status;
  const uint8_t *rxBuffer;

#ifdef NVR_HOST_TEST
  rxBuffer = ModbusPort_GetRxBuffer();
#else
  rxBuffer = s_commBuffer;
#endif

  ModbusRtuReceiver_ObserveWriteOffsetWithWraps(&s_receiver, frameEndOffset,
                                                wrappedCount);
  status = ModbusRtuReceiver_OnFrameTimeout(&s_receiver, frameEndOffset,
                                            rxBuffer, s_frameBuffer,
                                            MODBUS_PORT_MAX_COMM_SIZE);
  if (status == MODBUS_RTU_FRAME_STATUS_NONE) {
    return;
  }

  Log_Printf(
      "RTU rx: state=FRAME_READY len=%u addr=0x%02X func=0x%02X "
      "func_code=%u baud=%lu status=%s\r\n",
      (unsigned int)s_receiver.frameLength, (unsigned int)s_receiver.frameAddress,
      (unsigned int)s_receiver.frameFunction,
      (unsigned int)s_receiver.frameFunction,
      (unsigned long)ModbusPort_GetBaudFromCode(s_currentBaudCode),
      ModbusRtu_FrameStatusToString(status));

  ModbusApp_UpdateTransportStatus(status, s_receiver.frameFunction,
                                  s_receiver.frameLength);

  if ((status == MODBUS_RTU_FRAME_STATUS_OK) ||
      (status == MODBUS_RTU_FRAME_STATUS_BROADCAST)) {
    appResult = ModbusApp_ProcessRequest(
        s_frameBuffer, s_receiver.frameLength,
        status == MODBUS_RTU_FRAME_STATUS_BROADCAST, s_replyBuffer,
        MODBUS_PORT_MAX_COMM_SIZE);

    if (appResult.action == MODBUS_APP_ACTION_REPLY) {
      TransmitFrame(s_replyBuffer, appResult.responseLength);
      ModbusPort_ApplyPendingCommConfigIfNeeded();
      if (appResult.exceptionCode != 0U) {
        Log_Printf(
            "RTU app: exception func=0x%02X func_code=%u baud=%lu "
            "code=0x%02X reply=%u bytes\r\n",
            (unsigned int)appResult.functionCode,
            (unsigned int)appResult.functionCode,
            (unsigned long)ModbusPort_GetBaudFromCode(s_currentBaudCode),
            (unsigned int)appResult.exceptionCode,
            (unsigned int)appResult.responseLength);
      } else {
        Log_Printf("RTU app: replied func=0x%02X func_code=%u baud=%lu "
                   "len=%u bytes\r\n",
                   (unsigned int)appResult.functionCode,
                   (unsigned int)appResult.functionCode,
                   (unsigned long)ModbusPort_GetBaudFromCode(s_currentBaudCode),
                   (unsigned int)appResult.responseLength);
        LogWriteValues(&appResult);
      }
    } else if (status == MODBUS_RTU_FRAME_STATUS_BROADCAST) {
      /* 广播无回包，处理完成后立即生效 */
      ModbusPort_ApplyPendingCommConfigIfNeeded();
    }
    /* 异常/丢帧: 不生效，保持当前通信参数不变 */ else if (appResult.action == MODBUS_APP_ACTION_BROADCAST_APPLIED) {
      Log_Printf("RTU app: broadcast write applied without reply\r\n");
      LogWriteValues(&appResult);
    } else if (appResult.action == MODBUS_APP_ACTION_BROADCAST_IGNORED) {
      Log_Printf("RTU app: broadcast request ignored\r\n");
    } else {
      Log_Printf("RTU app: no response generated\r\n");
    }
  } else {
    if (status == MODBUS_RTU_FRAME_STATUS_CRC_ERROR) {
      LogCrcErrorDetails();
    }
    Log_Printf("RTU rx: frame dropped\r\n");
  }

  /* 仅当本帧未触发通信重配时完成帧接收，否则已完成重配的接收器状态已被保留 */
  if (!s_reconfigJustApplied) {
    ModbusRtuReceiver_CompleteFrame(&s_receiver, frameEndOffset);
    Log_Printf("RTU rx: state=IDLE\r\n");
  } else {
    s_reconfigJustApplied = 0U;
    Log_Printf("RTU rx: comm reconfig applied, receiver resynced\r\n");
  }
}

/* 逐字节发送应答帧，并在完成后恢复 RS-485 接收模式。 */
static void TransmitFrame(const uint8_t *frame, uint16_t length) {
  uint16_t index;

  RS485_SetTransmitMode();
  for (index = 0U; index < length; index++) {
    LHL_UART_SendData(MODBUS_RTD_UART_INSTANCE, frame[index]);
  }
  RS485_WaitForTransmitComplete();
  RS485_SetReceiveMode();
}

/* 解析并打印最近一帧 CRC 错误的接收值和理论值。 */
static void LogCrcErrorDetails(void) {
  uint16_t expectedCrc;
  uint16_t receivedCrc;

  if (s_receiver.frameLength < MODBUS_RTU_MIN_FRAME_SIZE) {
    return;
  }

  receivedCrc =
      (uint16_t)((uint16_t)s_frameBuffer[s_receiver.frameLength - 2U] |
                 ((uint16_t)s_frameBuffer[s_receiver.frameLength - 1U] << 8));
  expectedCrc = ModbusRtu_CalculateCrc16(
      s_frameBuffer, (uint16_t)(s_receiver.frameLength - 2U));
  Log_Printf(
      "RTU rx: crc recv=0x%04X expect=0x%04X expectBytes=%02X %02X\r\n",
      (unsigned int)receivedCrc, (unsigned int)expectedCrc,
      (unsigned int)(expectedCrc & 0x00FFU),
      (unsigned int)((expectedCrc >> 8) & 0x00FFU));
}

/* 根据写入元数据读取回写后的对象值并打印，便于确认应用层修改结果。 */
static void LogWriteValues(const ModbusAppRequestResult *appResult) {
  uint16_t address;

  if ((appResult == NULL) || !appResult->writeApplied ||
      (appResult->writeQuantity == 0U)) {
    return;
  }

  for (address = 0U; address < appResult->writeQuantity; address++) {
    uint16_t currentAddress =
        (uint16_t)(appResult->writeStartAddress + address);

    if (appResult->writeObject == MODBUS_APP_WRITE_OBJECT_COIL) {
      bool coilValue;

      if (ModbusApp_GetCoil(currentAddress, &coilValue)) {
        Log_Printf("RTU app: coil[%u]=%u\r\n", (unsigned int)currentAddress,
                   coilValue ? 1U : 0U);
      }
    } else if (appResult->writeObject ==
               MODBUS_APP_WRITE_OBJECT_HOLDING_REGISTER) {
      uint16_t registerValue;

      if (ModbusApp_GetHoldingRegister(currentAddress, &registerValue)) {
        Log_Printf("RTU app: hold[%u]=0x%04X (%u)\r\n",
                   (unsigned int)currentAddress,
                   (unsigned int)registerValue,
                   (unsigned int)registerValue);
      }
    }
  }
}

/* 在临界区内从共享事件队列弹出一条帧事件。 */
static bool PopPendingFrameEvent(ModbusRtuFrameEvent *frameEvent) {
  bool hasEvent;

  __disable_irq();
  hasEvent = ModbusRtuFrameEventQueue_Pop(&s_frameEventQueue, frameEvent);
  __enable_irq();

  return hasEvent;
}

/* 在临界区内读取并清除事件队列溢出标志。 */
static bool ConsumeFrameQueueOverflowFlag(void) {
  bool hasOverflow;

  __disable_irq();
  hasOverflow = ModbusRtuFrameEventQueue_HasOverflowed(&s_frameEventQueue);
  ModbusRtuFrameEventQueue_ClearOverflow(&s_frameEventQueue);
  __enable_irq();

  return hasOverflow;
}

/* 在临界区内读取并清除 DMA 回卷累计次数。 */
static uint32_t ConsumeRxBufferWrapCount(void) {
  uint32_t wrappedCount;

  __disable_irq();
  wrappedCount = s_dmaWrapCount;
  s_dmaWrapCount = 0U;
  __enable_irq();

  return wrappedCount;
}

/* 获取 DMA 当前写地址对应的通信缓冲区偏移。 */
static uint32_t GetCurrentBufferOffset(void) {
  return GetBufferOffset(LHL_DMA_GetDestAddress(DMA_CHANNEL_0));
}

/* 将绝对地址映射到接收环形缓冲区的相对偏移，异常地址返回 0。 */
static uint32_t GetBufferOffset(uint32_t address) {
  uint32_t bufferStart;
  uint32_t bufferEnd;

#ifdef NVR_HOST_TEST
  bufferStart = ModbusPort_GetBufferBaseAddress();
#else
  bufferStart = MODBUS_PORT_PTR_TO_U32(s_commBuffer);
#endif
  bufferEnd = bufferStart + MODBUS_PORT_MAX_COMM_SIZE;

  if (address < bufferStart) {
    return 0U;
  }

  if (address >= bufferEnd) {
    return 0U;
  }

  return address - bufferStart;
}

/*********************************End of File**********************************/
