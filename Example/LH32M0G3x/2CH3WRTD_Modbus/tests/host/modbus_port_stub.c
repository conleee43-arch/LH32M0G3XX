/******************************************************************************
 * modbus_port_stub.c - Modbus_port stub for PC host testing
 *
 * This file provides stub implementations for host testing without
 * requiring actual hardware peripherals.
 ******************************************************************************/

#include "Modbus_port.h"
#include "modbus_app.h"
#include "modbus_rtu.h"

#ifdef NVR_HOST_TEST
#include <stdint.h>
#include <stdio.h>
#include <string.h>

/* Host 测试统计桩 */
static uint32_t g_commReconfigCallCount = 0U;
static uint16_t g_lastRequestedAddr = 0U;
static uint16_t g_lastRequestedBaud = 0U;
static uint16_t g_lastRequestedParity = 0U;

/* Private variable ----------------------------------------------------------*/
/* 端口层运行时状态 */
static volatile uint32_t s_dmaWrapCount = 0U;
static ModbusRtuFrameEventQueue s_frameEventQueue;
static ModbusRtuReceiver s_receiver;
static uint8_t s_commBuffer[MODBUS_PORT_MAX_COMM_SIZE];
static uint8_t s_frameBuffer[MODBUS_PORT_MAX_COMM_SIZE];
static uint8_t s_replyBuffer[MODBUS_PORT_MAX_COMM_SIZE];

/* 私有函数前向声明 */
static bool PopPendingFrameEvent(ModbusRtuFrameEvent *frameEvent);

/* Functions -----------------------------------------------------------------*/
void ModbusPort_Init(void) {
    s_dmaWrapCount = 0U;
    ModbusRtuFrameEventQueue_Init(&s_frameEventQueue);
    ModbusApp_Init();
    ModbusRtuReceiver_Init(&s_receiver, MODBUS_PORT_DEVICE_ADDRESS,
                           MODBUS_PORT_MAX_COMM_SIZE, 0U);
}

void ModbusPort_Poll(void) {
    ModbusRtuFrameEvent frameEvent;
    while (PopPendingFrameEvent(&frameEvent)) {
        /* 在 host 测试模式下不做实际处理 */
    }
}

void ModbusPort_OnRxBufferWrapped(void) {
    s_dmaWrapCount++;
}

void ModbusPort_OnIdleFrameDetected(void) {
    /* stub */
}

void ModbusPort_RequestCommReconfig(uint16_t addr, uint16_t baudCode, uint16_t parityCode) {
    g_commReconfigCallCount++;
    g_lastRequestedAddr = addr;
    g_lastRequestedBaud = baudCode;
    g_lastRequestedParity = parityCode;
}

void ModbusPort_ApplyPendingCommConfigIfNeeded(void) {
    /* TODO: Task 7 将实现真实的 UART/BTIM1 重配置 */
}

uint32_t ModbusPort_GetCommReconfigCallCount(void) {
    return g_commReconfigCallCount;
}

void ModbusPort_GetLastRequestedCommConfig(uint16_t *addr, uint16_t *baud, uint16_t *parity) {
    if (addr) *addr = g_lastRequestedAddr;
    if (baud) *baud = g_lastRequestedBaud;
    if (parity) *parity = g_lastRequestedParity;
}

void ModbusPort_ResetCommReconfigStats(void) {
    g_commReconfigCallCount = 0U;
    g_lastRequestedAddr = 0U;
    g_lastRequestedBaud = 0U;
    g_lastRequestedParity = 0U;
}

/* 私有函数桩 */
static bool PopPendingFrameEvent(ModbusRtuFrameEvent *frameEvent) {
    (void)frameEvent;
    return false;
}

uint32_t GetCurrentBufferOffset(void) {
    return 0U;
}

#endif /* NVR_HOST_TEST */

/*********************************End of File**********************************/
