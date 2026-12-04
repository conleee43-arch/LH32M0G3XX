/******************************************************************************
 * lh32m0g3x_lhl_config.h
 *
 * Dual-use wrapper:
 * - NVR_HOST_TEST: use local stub definitions for host-side tests
 * - firmware build: include the vendor LHL configuration header
 ******************************************************************************/

#ifndef LH32M0G3X_LHL_CONFIG_H
#define LH32M0G3X_LHL_CONFIG_H

/* PC 运行环境测试模式下，使用简化的 stub 类型定义 */
#ifdef NVR_HOST_TEST

#include <stdint.h>

/* Stub 类型定义 */
typedef struct {
    volatile uint32_t RBR_THR_DLL;
} UART_TypeDef;

typedef struct {
    volatile uint32_t TCTRL_1;
} BTIM_TypeDef;

typedef struct {
    volatile uint32_t CR;
    volatile uint32_t ICSCR;
    volatile uint32_t CFGR;
    volatile uint32_t SMPCR;
    volatile uint32_t CIER;
    volatile uint32_t SR;
    volatile uint32_t TSTR;
    volatile uint32_t RSVR;
    volatile uint32_t ITLR;
    volatile uint32_t CLRR;
} RCC_TypeDef;

typedef struct {
    volatile uint32_t MODER;
    volatile uint32_t OTYPER;
    volatile uint32_t OSPEEDR;
    volatile uint32_t PUPDR;
    volatile uint32_t IDR;
    volatile uint32_t ODR;
    volatile uint32_t BSRR;
    volatile uint32_t LCKR;
    volatile uint32_t AFR[2];
    volatile uint32_t BRR;
} GPIO_TypeDef;

typedef struct {
    volatile uint32_t ISR;
    volatile uint32_t IFCR;
    volatile uint32_t CCR[4];
    volatile uint32_t CNDTR[4];
    volatile uint32_t CPAR[4];
    volatile uint32_t CMAR[4];
} DMAMUX_TypeDef;

typedef struct {
    volatile uint32_t ISR;
    volatile uint32_t IFCR;
    volatile uint32_t CCR;
    volatile uint32_t CNDTR;
    volatile uint32_t CPAR;
    volatile uint32_t CMAR;
} DMA_Channel_TypeDef;

#define DMA_CHANNEL_0 0
#define DMA_CHANNEL_1 1
#define DMA_CHANNEL_2 2
#define DMA_CHANNEL_3 3

#define DMA_CHANNEL_0_BASE (0x40020000UL)
#define DMA_CHANNEL_1_BASE (0x40020018UL)
#define DMA_CHANNEL_2_BASE (0x40020030UL)
#define DMA_CHANNEL_3_BASE (0x40020048UL)

#define REQUEST_SOURCE_UART1_RX 0

#define TCD_COUNT 2

#define DMA_HARDWARE_REQUEST 0
#define BTIM_TCTRL_TEN_Msk (1 << 0)
#define BTIM_TCTRL_TIE_Msk (1 << 1)

#define UART1_0_AF_SIN1 0
#define UART1_1_AF_SOUT1 0

typedef enum {
    DMA_IT_MAJOR = 0,
    DMA_IT_HALF = 1
} DMA_IT_TypeDef;

typedef enum {
    UART_FLAG_TEMT = 0
} UART_Flag_TypeDef;

typedef enum {
    GPIO_PIN_0 = (1 << 0),
    GPIO_PIN_1 = (1 << 1),
    GPIO_PIN_2 = (1 << 2),
    GPIO_PIN_3 = (1 << 3),
    GPIO_PIN_4 = (1 << 4),
    GPIO_PIN_5 = (1 << 5),
    GPIO_PIN_6 = (1 << 6),
    GPIO_PIN_7 = (1 << 7),
    GPIO_PIN_8 = (1 << 8),
    GPIO_PIN_9 = (1 << 9),
    GPIO_PIN_10 = (1 << 10),
    GPIO_PIN_11 = (1 << 11),
    GPIO_PIN_12 = (1 << 12),
    GPIO_PIN_13 = (1 << 13),
    GPIO_PIN_14 = (1 << 14),
    GPIO_PIN_15 = (1 << 15)
} GPIO_Pin_TypeDef;

typedef enum {
    GPIO_MODE_INPUT = 0,
    GPIO_MODE_OUTPUT_PP = 1,
    GPIO_MODE_AF_PP = 2
} GPIO_Mode_TypeDef;

typedef enum {
    GPIO_CURRENT_4mA = 0,
    GPIO_CURRENT_8mA = 1,
    GPIO_CURRENT_12mA = 2
} GPIO_Current_TypeDef;

typedef enum {
    GPIO_NOPULL = 0,
    GPIO_PULLUP = 1,
    GPIO_PULLDOWN = 2
} GPIO_Pull_TypeDef;

typedef enum {
    DISABLE = 0,
    ENABLE = 1
} FunctionalState;

typedef enum {
    RESET = 0,
    SET = !RESET
} FlagStatus;

typedef enum {
    LHL_OK = 0,
    LHL_ERROR = 1
} LHL_StatusTypeDef;

typedef enum {
    UART_WordLength_8b = 0,
    UART_WordLength_9b = 1
} UART_Word_Length_TypeDef;

typedef enum {
    UART_StopBits_1 = 0,
    UART_StopBits_2 = 2
} UART_Stop_Bits_TypeDef;

typedef enum {
    UART_Parity_None = 0,
    UART_Parity_Even = 2,
    UART_Parity_Odd = 3
} UART_Parity_TypeDef;

typedef enum {
    UART_HardwareFlowControl_None = 0
} UART_HardwareFlowControl_TypeDef;

typedef enum {
    BTIMER_1 = 0
} BTIM_TypeDef2;

typedef enum {
    IRQn_None = -1
} IRQn_Type;

typedef struct {
    uint32_t UART_BaudRate;
    UART_Word_Length_TypeDef UART_WordLength;
    UART_Stop_Bits_TypeDef UART_StopBits;
    UART_Parity_TypeDef UART_Parity;
    UART_HardwareFlowControl_TypeDef UART_HardwareFlowControl;
} UART_InitTypeDef;

typedef struct {
    uint32_t MDIS;
    uint32_t FreezingMode;
    uint32_t ChainedMode;
} BTIM_Base_InitTypeDef;

typedef enum {
    DMA_PERIPH_TO_MEMORY = 0,
    DMA_MEMORY_TO_PERIPH = 1
} DMA_Data_Direction_TypeDef;

typedef enum {
    DMA_DATA_WIDTH_1B = 0,
    DMA_DATA_WIDTH_2B = 1,
    DMA_DATA_WIDTH_4B = 2
} DMA_Data_Width_TypeDef;

typedef enum {
    DMA_CYCLIC_TRANSMISSION = 0,
    DMA_NORMAL_TRANSMISSION = 1
} DMA_Trans_Mode_TypeDef;

typedef enum {
    DMA_CHAINING_MODE = 0,
    DMA_SCATTER_GATHER_MODE = 1
} DMA_Mode_TypeDef;

typedef enum {
    TO_DMA_CHANNEL_NONE = 0,
    TO_DMA_CHANNEL_1 = 1,
    TO_DMA_CHANNEL_2 = 2,
    TO_DMA_CHANNEL_3 = 3
} DMA_Channel_Select_TypeDef;

typedef struct {
    DMA_Data_Direction_TypeDef Direction;
    uint32_t Src_Address;
    uint32_t Dest_Address;
    DMA_Data_Width_TypeDef Data_Width;
    uint32_t Data_Size;
    uint32_t Repetition;
    DMA_Trans_Mode_TypeDef Trans_Mode;
    int32_t TCD_Address;
    FunctionalState Auto_Start;
    FunctionalState INT_Major;
    FunctionalState INT_Half;
    DMA_Channel_Select_TypeDef Chaining;
} DMA_InitTypeDef;

typedef struct {
    uint8_t Channel;
    uint32_t Request;
    DMA_Mode_TypeDef Mode;
    DMA_InitTypeDef Init;
    /* TCD fields for scatter-gather mode */
    uint32_t TCD_Count;
    void* TCD_List;  /* Pointer to array of DMA_DES_N_TypeDef */
    DMA_InitTypeDef* TCD_Init;
} DMA_HandleTypeDef;

typedef struct {
    uint8_t DMA_Channel;
    uint8_t Request_Source;
    FunctionalState Periodic_Trigger;
    FunctionalState Cmd;
} DMAMUX_InitTypeDef;

typedef enum {
    GPIOx_AF_GPIO = 0,
    GPIOx_AF_UART1 = 1
} GPIO_AF_TypeDef;

typedef struct {
    GPIO_Pin_TypeDef Pin;
    GPIO_Mode_TypeDef Mode;
    GPIO_Current_TypeDef Current;
    GPIO_Pull_TypeDef Pull;
    FunctionalState SchmittTrigger;
    GPIO_AF_TypeDef Alternate;
} GPIO_InitTypeDef;

typedef enum {
    GPIO_PIN_SET = 1,
    GPIO_PIN_RESET = 0
} GPIO_PinState;

#define UART1_0_AF_SIN1 0
#define UART1_1_AF_SOUT1 0
#define GPIO1_0_AF_SIN1 0
#define GPIO1_1_AF_SOUT1 0

/* DMA 中断定义 */
typedef enum {
    DMA1_CH0_IRQn = 0,
    TIM6_IRQn_Enum = 1
} DMA_IRQn_Type;

#define TIM6_IRQn DMA1_CH0_IRQn

/* Stub 函数声明 */
LHL_StatusTypeDef LHL_UART_Init(void* uart, UART_InitTypeDef* init);
void LHL_UART_SendData(void* uart, uint8_t data);
FlagStatus LHL_UART_GetFlag(void* uart, UART_Flag_TypeDef flag);
void LHL_BTIM_Base_Init(void* btim, BTIM_Base_InitTypeDef* init);
uint32_t LHL_BTIM_GetClkFreq(void);
void LHL_BTIM_SetPeriod(BTIM_TypeDef2 timer, uint16_t period);
void LHL_BTIM_Stop(BTIM_TypeDef2 timer);
void LHL_BTIM_ITConfig(BTIM_TypeDef2 timer, FunctionalState state);
void LHL_GPIO_Init(void* gpio, GPIO_InitTypeDef* init);
void LHL_GPIO_WritePin(void* gpio, GPIO_Pin_TypeDef pin, GPIO_PinState state);
void NVIC_EnableIRQ(DMA_IRQn_Type IRQn);
uint32_t LHL_RCC_GetHCLKFreq(void);
void LHL_DMAMUX_Init(DMAMUX_InitTypeDef* init);
LHL_StatusTypeDef LHL_DMA_Init(DMA_HandleTypeDef* hdma);
void LHL_DMA_ITConfig(DMA_HandleTypeDef* hdma, DMA_IT_TypeDef it, FunctionalState state);
void LHL_DMA_Start(DMA_HandleTypeDef* hdma);
uint32_t LHL_DMA_GetDestAddress(uint8_t channel);
void __disable_irq(void);
void __enable_irq(void);

/* extern 全局变量 */
extern UART_TypeDef* const pUART1;
extern BTIM_TypeDef* const pBTIM;
extern DMAMUX_TypeDef* const pDMAMUX;
extern DMA_Channel_TypeDef* const DMA1_Channel0;
extern DMA_Channel_TypeDef* const DMA1_Channel1;
extern RCC_TypeDef* const pRCC;

#define pGPIO0 ((void*)0)
#define pGPIO1 ((void*)0)

/* DMA TCD 描述符类型（需要提前声明供 DMA_HandleTypeDef 使用） */
typedef struct {
    uint32_t SAR;
    uint32_t DAR;
    uint32_t CCR;
    uint32_t CNDTR;
    uint32_t CAR;
    uint32_t CBR;
    uint32_t RGDAAR;
    uint32_t BDAAR;
} DMA_DES_N_TypeDef;
#ifdef __cplusplus
extern "C" {
#endif
int Log_Printf(const char* fmt, ...);
#ifdef __cplusplus
}
#endif

#else

/*
 * 固件构建路径必须回到官方 LHL 配置头，否则 Keil/ArmClang 无法获得
 * CMSIS、芯片寄存器和外设驱动类型定义，会导致全工程级联编译失败。
 */
#include "../../../Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_lhl_config.h"

#endif /* NVR_HOST_TEST */

#endif /* LH32M0G3X_LHL_CONFIG_H */
