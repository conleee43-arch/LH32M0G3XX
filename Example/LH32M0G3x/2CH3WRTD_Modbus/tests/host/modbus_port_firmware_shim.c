/******************************************************************************
 * modbus_port_firmware_shim.c - Host shim for Modbus_port.c firmware APIs
 *
 * 在 NVR_HOST_TEST 模式下，替换固件外设调用为 host 端的桩实现，
 * 使真实 Modbus_port.c 不经修改即可在 PC 上编译通过。
 *
 * 所有固件类型定义均来自项目已有的 lh32m0g3x_lhl_config.h，
 * 本文件仅提供 host 端的桩实现和 extern 变量定义。
 ******************************************************************************/
#if defined(NVR_HOST_TEST)

#include "Modbus_port.h"
#include "modbus_app.h"
#include "modbus_rtu.h"
#include "nvr/nvr_params.h"

#include <stdarg.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/*==============================================================================
 * extern 全局变量定义（lh32m0g3x_lhl_config.h 中已声明）
 *============================================================================*/
UART_TypeDef* const pUART1 = NULL;
BTIM_TypeDef* const pBTIM = NULL;
DMAMUX_TypeDef* const pDMAMUX = NULL;
DMA_Channel_TypeDef* const DMA1_Channel0 = NULL;
DMA_Channel_TypeDef* const DMA1_Channel1 = NULL;
RCC_TypeDef* const pRCC = NULL;

/*==============================================================================
 * NVR stub
 * 注: NVR_GetSlaveAddr/GetBaudCode/GetParityCode/SetCommParams
 * 由 nvr_params.c 在 NVR_HOST_TEST 模式下提供，勿在此处重复定义。
 *============================================================================*/

/*==============================================================================
 * 日志桩
 *============================================================================*/
static int AssertTrue(bool condition, const char *message) {
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        return 1;
    }
    return 0;
}

static void WriteU16Be(uint8_t *buffer, uint16_t value) {
    buffer[0] = (uint8_t)(value >> 8);
    buffer[1] = (uint8_t)(value & 0x00FFu);
}

static uint16_t AppendCrc(uint8_t *frame, uint16_t payloadLength) {
    uint16_t crcValue = ModbusRtu_CalculateCrc16(frame, payloadLength);
    frame[payloadLength] = (uint8_t)(crcValue & 0x00FFu);
    frame[payloadLength + 1u] = (uint8_t)(crcValue >> 8);
    return (uint16_t)(payloadLength + 2u);
}

static uint16_t BuildSingleRegisterWrite(uint8_t *frame, uint8_t slaveAddr,
                                         uint16_t address, uint16_t value) {
    frame[0] = slaveAddr;
    frame[1] = 0x06u;
    WriteU16Be(&frame[2], address);
    WriteU16Be(&frame[4], value);
    return AppendCrc(frame, 6u);
}

static uint16_t BuildReadHoldingRegisters(uint8_t *frame, uint8_t slaveAddr,
                                          uint16_t startAddress,
                                          uint16_t quantity) {
    frame[0] = slaveAddr;
    frame[1] = 0x03u;
    WriteU16Be(&frame[2], startAddress);
    WriteU16Be(&frame[4], quantity);
    return AppendCrc(frame, 6u);
}

static uint16_t CalcExpectedIdlePeriod(uint32_t baudRate) {
    return (uint16_t)(((48000000u * MODBUS_PORT_IDLE_FRAME_BITS) / baudRate) -
                      1u);
}

static char s_log_capture[4096];

static void ResetCapturedLog(void) {
    s_log_capture[0] = '\0';
}

static bool CapturedLogContains(const char *needle) {
    return strstr(s_log_capture, needle) != NULL;
}

int Log_Printf(const char *format, ...) {
    va_list args;
    va_list print_args;

    va_start(args, format);
    va_copy(print_args, args);
    int ret = vprintf(format, print_args);
    va_end(print_args);
    if (ret > 0) {
        size_t used = strlen(s_log_capture);
        if (used < sizeof(s_log_capture)) {
            (void)vsnprintf(&s_log_capture[used],
                            sizeof(s_log_capture) - used, format, args);
        }
    }
    va_end(args);
    return ret;
}

/*==============================================================================
 * LHL GPIO stub
 *============================================================================*/
void LHL_GPIO_Init(void *GPIOx, GPIO_InitTypeDef *GPIO_InitStruct) {
    (void)GPIOx; (void)GPIO_InitStruct;
}
void LHL_GPIO_WritePin(void *GPIOx, GPIO_Pin_TypeDef Pin, GPIO_PinState PinState) {
    (void)GPIOx; (void)Pin; (void)PinState;
}

/*==============================================================================
 * LHL UART stub
 *============================================================================*/
static uint32_t s_uart_init_call_count;
static uint32_t s_last_uart_baud_rate;
static uint16_t s_last_uart_parity;

LHL_StatusTypeDef LHL_UART_Init(void *UARTx, UART_InitTypeDef *UART_InitStruct) {
    (void)UARTx;
    s_uart_init_call_count++;
    s_last_uart_baud_rate = UART_InitStruct->UART_BaudRate;
    s_last_uart_parity = UART_InitStruct->UART_Parity;
    return LHL_OK;
}
void LHL_UART_SendData(void *UARTx, uint8_t Data) {
    (void)UARTx; (void)Data;
}
FlagStatus LHL_UART_GetFlag(void *UARTx, UART_Flag_TypeDef UART_FLAG) {
    (void)UARTx; (void)UART_FLAG;
    return SET;
}

/*==============================================================================
 * LHL BTIM stub
 *============================================================================*/
static uint32_t s_btim_set_period_call_count;
static uint16_t s_last_btim_period;
static uint32_t s_dma_dest_address;

void LHL_BTIM_Base_Init(void *BTIMx, BTIM_Base_InitTypeDef *BTIM_InitStruct) {
    (void)BTIMx; (void)BTIM_InitStruct;
}
void LHL_BTIM_Start(BTIM_TypeDef2 BTIMER_x, uint16_t TIMER0_Period, uint16_t TIMER1_Period) {
    (void)BTIMER_x; (void)TIMER0_Period; (void)TIMER1_Period;
}
void LHL_BTIM_Stop(BTIM_TypeDef2 BTIMER_x) {
    (void)BTIMER_x;
}
void LHL_BTIM_ITConfig(BTIM_TypeDef2 timer, FunctionalState NewState) {
    (void)timer; (void)NewState;
}
FlagStatus LHL_BTIM_GetPending(BTIM_TypeDef2 BTIMER_x) {
    (void)BTIMER_x;
    return RESET;
}
void LHL_BTIM_ClearPending(BTIM_TypeDef2 BTIMER_x) {
    (void)BTIMER_x;
}
uint32_t LHL_BTIM_GetCycle(void) { return 0U; }
void LHL_BTIM_SetPeriod(BTIM_TypeDef2 timer, uint16_t Period) {
    (void)timer;
    s_btim_set_period_call_count++;
    s_last_btim_period = Period;
}
uint32_t LHL_BTIM_GetClkFreq(void) { return 48000000U; }
uint32_t LHL_RCC_GetHCLKFreq(void) { return 48000000U; } /* 48 MHz */

/*==============================================================================
 * LHL DMA stub
 * 注意: Modbus_port.c 中的 s_commBuffer 是 static，外界无法访问。
 * host 端自包含缓冲区，仅供 shim 内部使用。
 *
 * P2 fix: 提供强定义 ModbusPort_GetBufferBaseAddress() 覆盖 Modbus_port.c
 * 中的 weak 实现，使 GetBufferOffset() 能正确识别 shim 缓冲区地址。
 *============================================================================*/
uint8_t s_shim_comm_buffer[MODBUS_PORT_MAX_COMM_SIZE];

uint8_t *ModbusPort_GetRxBuffer(void) {
    return s_shim_comm_buffer;
}

uint32_t ModbusPort_GetBufferBaseAddress(void) {
    return (uint32_t)(uintptr_t)ModbusPort_GetRxBuffer();
}

LHL_StatusTypeDef LHL_DMA_Init(DMA_HandleTypeDef *hDMA) {
    if ((hDMA != NULL) && (hDMA->Channel == DMA_CHANNEL_0)) {
        s_dma_dest_address = hDMA->Init.Dest_Address;
    }
    return LHL_OK;
}
void LHL_DMA_ITConfig(DMA_HandleTypeDef *hDMA, DMA_IT_TypeDef Interrupt, FunctionalState State) {
    (void)hDMA; (void)Interrupt; (void)State;
}
void LHL_DMA_Start(DMA_HandleTypeDef *hDMA) {
    (void)hDMA;
}
uint32_t LHL_DMA_GetDestAddress(uint8_t Channel) {
    (void)Channel;
    return s_dma_dest_address;
}

/*==============================================================================
 * LHL DMAMUX stub
 *============================================================================*/
void LHL_DMAMUX_Init(DMAMUX_InitTypeDef *DMAMUX_InitStruct) {
    (void)DMAMUX_InitStruct;
}

/*==============================================================================
 * 中断函数桩（Modbus_port.c 中的 TIM6_DMAC0_IRQHandler 等）
 *============================================================================*/
void TIM6_DMAC0_IRQHandler(void) { /* host: 不处理中断 */ }
void DMA1_CH0_IRQHandler(void)    { /* host: 不处理 DMA 中断 */ }
void TIM6_IRQHandler(void)         { /* host: 不处理 BTIM 中断 */ }
void NVIC_EnableIRQ(DMA_IRQn_Type IRQn) { (void)IRQn; /* host: 无实际中断 */ }
#ifndef NVIC_DisableIRQ
void NVIC_DisableIRQ(DMA_IRQn_Type IRQn) { (void)IRQn; }
#endif

/*==============================================================================
 * Cortex-M 中断控制桩（compiler intrinsic 的 host 端空实现）
 *============================================================================*/
void __disable_irq(void) { /* host: 无实际中断需要禁用 */ }
void __enable_irq(void)  { /* host: 无实际中断需要启用 */ }

static void ResetShimState(void) {
    memset(s_shim_comm_buffer, 0, sizeof(s_shim_comm_buffer));
    s_uart_init_call_count = 0U;
    s_last_uart_baud_rate = 0U;
    s_last_uart_parity = 0U;
    s_btim_set_period_call_count = 0U;
    s_last_btim_period = 0U;
    s_dma_dest_address = ModbusPort_GetBufferBaseAddress();
}

static void ShimDmaWriteBytes(const uint8_t *frame, uint16_t length) {
    uint32_t baseAddress = ModbusPort_GetBufferBaseAddress();
    uint16_t offset;
    uint16_t index;

    if ((s_dma_dest_address < baseAddress) ||
        (s_dma_dest_address >= (baseAddress + MODBUS_PORT_MAX_COMM_SIZE))) {
        s_dma_dest_address = baseAddress;
    }

    offset = (uint16_t)(s_dma_dest_address - baseAddress);
    for (index = 0U; index < length; ++index) {
        s_shim_comm_buffer[offset] = frame[index];
        offset++;
        if (offset >= MODBUS_PORT_MAX_COMM_SIZE) {
            offset = 0U;
            ModbusPort_OnRxBufferWrapped();
        }
    }

    s_dma_dest_address = baseAddress + offset;
}

static void ShimProcessFrame(const uint8_t *frame, uint16_t length) {
    ShimDmaWriteBytes(frame, length);
    ModbusPort_OnIdleFrameDetected();
    ModbusPort_Poll();
}

/*==============================================================================
 * 主函数：验证 Modbus_port.c 在 host 模式下能正确初始化
 *============================================================================*/
int main(void) {
    uint8_t curAddr = 0, curBaud = 0, curParity = 0;
    uint8_t frame[16] = {0};
    uint16_t frameLength;
    uint32_t bufBase;

    printf("=== Modbus_port host init test ===\n");
    ResetShimState();

    /* NVR 模拟 Flash 初始状态为全 0xFF，先 Init 使其加载默认值 */
    NVR_Init();

    /* P1 fix: 注入 NVR 参数（Init 之后 Set 才不会覆盖），再调用 ModbusPort_Init()
     * 验证固件 Init 中读取的 NVR 值与设置值一致 */
    NVR_Params_t desired = {
        .ch1_is_valid = 1, .ch1_gain = 1.0f, .ch1_offset = 0.0f,
        .ch2_is_valid = 1, .ch2_gain = 1.0f, .ch2_offset = 0.0f,
        .slave_addr = 0x52,
        .baud_code  = 4,   /* 14400 */
        .parity_code = 2   /* Even */
    };
    NVR_SetAllParams(&desired);

    ModbusPort_Init();
    printf("ModbusPort_Init: OK\n");

    /* P1: 验证 ModbusPort_GetCurrentCommConfig() 返回的正是 NVR 设置的值 */
    ModbusPort_GetCurrentCommConfig(&curAddr, &curBaud, &curParity);
    printf("NVR params after init: addr=%u baud=%u parity=%u\n",
           (unsigned)curAddr, (unsigned)curBaud, (unsigned)curParity);
    if (curAddr != 0x52 || curBaud != 4 || curParity != 2) {
        printf("FAIL: NVR params mismatch! expected addr=82 baud=4 parity=2\n");
        return 1;
    }
    if (AssertTrue(s_uart_init_call_count >= 1u,
                   "UART init should be called during ModbusPort_Init()")) {
        return 1;
    }
    if (AssertTrue(s_last_uart_baud_rate == 14400u,
                   "UART init should use baud derived from NVR baud_code=4")) {
        return 1;
    }
    if (AssertTrue(s_last_uart_parity == UART_Parity_Even,
                   "UART init should use parity derived from NVR parity_code=2")) {
        return 1;
    }
    if (AssertTrue(s_btim_set_period_call_count >= 1u,
                   "BTIM period should be configured during ModbusPort_Init()")) {
        return 1;
    }
    if (AssertTrue(s_last_btim_period == CalcExpectedIdlePeriod(14400u),
                   "BTIM period should be derived from NVR baud_code=4")) {
        return 1;
    }
    printf("PASS: NVR init path correct\n");

    /* P2 fix: 验证 shim 缓冲区基址被正确识别 */
    bufBase = ModbusPort_GetBufferBaseAddress();
    printf("Buffer base address: 0x%lX\n", (unsigned long)bufBase);
    if (bufBase != (uint32_t)(uintptr_t)s_shim_comm_buffer) {
        printf("FAIL: Buffer base address mismatch!\n");
        return 1;
    }
    printf("PASS: Shim buffer base address injected\n");

    ResetCapturedLog();
    frameLength = BuildReadHoldingRegisters(
        frame, 0x52u, MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS, 3u);
    ShimProcessFrame(frame, frameLength);
    if (AssertTrue(CapturedLogContains(
                       "RTU rx: state=FRAME_READY len=8 addr=0x52 "
                       "func=0x03 func_code=3 baud=14400 status=ok"),
                   "FRAME_READY log should include function code value and baud rate")) {
        return 1;
    }
    if (AssertTrue(CapturedLogContains(
                       "RTU app: replied func=0x03 func_code=3 baud=14400 "
                       "len=11 bytes"),
                   "reply log should include function code value and baud rate")) {
        return 1;
    }

    ModbusPort_ResetCommReconfigStats();

    frameLength = BuildSingleRegisterWrite(
        frame, 0x52u, MODBUS_APP_RTD_HOLDING_SLAVE_ADDRESS, 0x53u);
    ShimProcessFrame(frame, frameLength);
    ModbusPort_GetCurrentCommConfig(&curAddr, &curBaud, &curParity);
    if (AssertTrue(ModbusPort_GetCommReconfigCallCount() == 1u,
                   "First FC06 frame should request one comm reconfig")) {
        return 1;
    }
    if (AssertTrue(curAddr == 0x53u,
                   "Receiver should apply new slave address after first frame")) {
        return 1;
    }

    frameLength = BuildSingleRegisterWrite(
        frame, 0x53u, MODBUS_APP_RTD_HOLDING_PARITY_CODE, 1u);
    ShimProcessFrame(frame, frameLength);
    ModbusPort_GetCurrentCommConfig(&curAddr, &curBaud, &curParity);
    if (AssertTrue(ModbusPort_GetCommReconfigCallCount() == 2u,
                   "Second FC06 frame should request a second comm reconfig")) {
        return 1;
    }
    if (AssertTrue(curParity == 1u,
                   "Second frame should be parsed after resync and update parity")) {
        return 1;
    }
    if (AssertTrue(s_last_uart_parity == UART_Parity_Odd,
                   "UART should be reinitialized with odd parity after second frame")) {
        return 1;
    }
    if (AssertTrue(s_last_uart_baud_rate == 14400u,
                   "Second reconfig should preserve the existing baud rate")) {
        return 1;
    }
    printf("PASS: DMA-driven comm reconfig/resync path correct\n");

    ModbusPort_ResetCommReconfigStats();
    printf("ModbusPort_ResetCommReconfigStats: OK (calls=%u)\n",
           (unsigned)ModbusPort_GetCommReconfigCallCount());

    printf("=== All Modbus_port host tests passed ===\n");
    return 0;
}

#endif /* NVR_HOST_TEST */
