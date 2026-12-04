/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

#ifndef __AFE_DMA_SYNC_H
#define __AFE_DMA_SYNC_H

#include "lh32m0xx_lhl.h"
#include "afe_log_format.h"

/* 板级资源映射：第一版固定使用 LED=P0.0，UART0 走 P0.1/P0.2 -------------------*/
#define AFE_LED_PORT                        pGPIO0
#define AFE_LED_PIN                         GPIO_PIN_0

#define AFE_UART_PORT                       pGPIO0
#define AFE_UART_RX_PIN                     GPIO_PIN_1
#define AFE_UART_TX_PIN                     GPIO_PIN_2
#define AFE_UART_BAUDRATE                   (115200u)

/* 定时与时序口径：TIM2 统一节拍，单位统一按 us 进行约束 ------------------------*/
#define AFE_TIM2_INPUT_CLK_HZ               (4000000u)
#define AFE_TIM2_COUNTER_CLK_HZ             (1000u)
#define AFE_TIM2_PSC                        (3999u)
#define AFE_TIM2_ARR                        (319u)
#define AFE_TIM2_TRGO_SOURCE                TIM_TRGOSOURCE_UPDATE

#define AFE_DMA_SWITCH_RESERVE_US           (10u)
#define AFE_ANALOG_SETTLE_RESERVE_US        (10u)
#define AFE_DIGITAL_FILTER_SETTLE_MIN_US    (300000u)
#define AFE_TIM2_PERIOD_MARGIN_US           (10000u)

#define AFE_TIM2_PERIOD_MIN_US              (AFE_DMA_SWITCH_RESERVE_US + \
                                             AFE_ANALOG_SETTLE_RESERVE_US + \
                                             AFE_DIGITAL_FILTER_SETTLE_MIN_US)

#define AFE_TIM2_PERIOD_TARGET_US           (AFE_TIM2_PERIOD_MIN_US + \
                                             AFE_TIM2_PERIOD_MARGIN_US)

/* ADC / AFE 固定配置：ADC0 固定组3，ADC1 在步骤一/步骤二之间切换 ---------------*/
#define AFE_ADC_FS                          ADC_SPS_10
#define AFE_ADC_REFERENCE_MV                (2500.0f)

#define AFE_ADC0_AINP                       ADC0_AINP_AIN4
#define AFE_ADC0_AINM                       0x10
#define AFE_ADC1_STEP1_AINP                 ADC1_AINP_AIN0
#define AFE_ADC1_STEP1_AINM                 ADC1_AINM_AIN1
#define AFE_ADC1_STEP2_AINP                 ADC1_AINP_AIN7
#define AFE_ADC1_STEP2_AINM                 ADC1_AINM_AIN8

#define AFE_IEXC_FIXED_RANGE                EXC_CURRENT_200uA
#define AFE_IEXC0_CHANNEL                   EXC_CURRENT_AIN3
#define AFE_IEXC1_STEP1_CHANNEL             EXC_CURRENT_AIN2
#define AFE_IEXC1_STEP2_CHANNEL             EXC_CURRENT_AIN5

/* DMA 资源：DMA0 负责结果，DMA1 负责下一拍脚本切换 ----------------------------*/
#define AFE_RESULT_DMA_CHANNEL              DMA_CHANNEL_0
#define AFE_SCRIPT_DMA_CHANNEL              DMA_CHANNEL_1
#define AFE_RESULT_TCD_COUNT                (4u)
#define AFE_SCRIPT_TCD_COUNT                (4u)

/* 运行期日志：ISR 内不直接 printf，只在主循环按帧输出摘要 ----------------------*/
#define AFE_RUNTIME_LOG_ENABLE              (1u)     /* 运行时日志总开关：1 表示开启日志，0 表示关闭日志 */
#define AFE_RUNTIME_LOG_UART                pUART0   /* 运行时日志使用的串口外设，这里指定为 UART0 */
#define AFE_RUNTIME_LOG_INIT_ENABLE         (1u)     /* 初始化日志开关：1 表示输出上电和初始化阶段的日志 */
#define AFE_RUNTIME_LOG_FRAME_ENABLE        (1u)     /* 帧日志开关：1 表示输出每一帧采样完成后的日志信息 */
#define AFE_RUNTIME_LOG_ERROR_ENABLE        (1u)     /* 错误日志开关：1 表示输出运行过程中的错误和故障信息 */
#define AFE_RUNTIME_LOG_ISR_PRINTF          (0u)     /* ISR 中打印开关：0 表示禁止在中断服务函数中调用 printf，避免影响实时性 */
#define AFE_RUNTIME_LOG_FLOAT_PRINTF        (0u)     /* 浮点打印开关：0=定点格式输出 mV（默认，栈友好），1=用 %.3f 直接打印（需把启动文件栈从 0x800 提到 0x1000）*/

/* DMA1 单步脚本：每拍只改 IEXC 与 ADC1，不触碰 ADC0 主链 ----------------------*/
typedef struct {
    uint32_t iexc_range;
    uint32_t iexc_ctrl;
    uint32_t adc1_control;
    uint32_t adc1_channel_cfg;
} AFE_StepScript_t;

/* 一帧由两个同步步骤组成：step1=组1+组3，step2=组2+组3 -----------------------*/
typedef struct {
    ADC_DualData_t step1;
    ADC_DualData_t step2;
} AFE_SyncFrame_t;

/* 双缓冲：DMA 在 frameA / frameB 之间交替写入，主循环按帧消费 ----------------*/
typedef struct {
    AFE_SyncFrame_t frameA;
    AFE_SyncFrame_t frameB;
} AFE_SyncFrameBuffer_t;

/* 用于标识当前完成的是哪一块帧缓冲 ------------------------------------------*/
typedef enum {
    AFE_FRAME_A = 0u,
    AFE_FRAME_B = 1u,
} AFE_FrameIndex_t;

/* 中断与主循环共享状态：全部由 ISR 置位，由主循环收尾 -------------------------*/
extern AFE_SyncFrameBuffer_t g_afeFrameBuffer;
extern __RW uint32_t g_afeFrameReadyFlag;
extern __RW uint32_t g_afeReadyFrameIndex;
extern __RW uint32_t g_afeLastDma0DestAddress;
extern __RW uint32_t g_afeLogRequestFlag;
extern __RW uint32_t g_afeFrameCounter;

#endif

/*********************************End of File**********************************/
