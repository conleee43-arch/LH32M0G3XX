/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include <stdint.h>
#include <string.h>

#include "lh32m0xx_lhl.h"
#include "afe_dma_sync.h"
#include "afe_log_format.h"

static void SystemClock_Config(void);
static void GPIO_Config(void);
static void UART0_Config(void);

static void AFE_InitReference(void);
static void AFE_PrepareStepScripts(void);
static void AFE_InitExcitationCurrent(void);
static void AFE_InitADCs(void);
static void AFE_InitTIM2(void);
static void AFE_InitXLINK(void);
static void AFE_InitDMAMUX(void);
static void AFE_InitDMA0(void);
static void AFE_InitDMA1(void);

static uint32_t AFE_BuildIEXCRangeReg(void);
static uint32_t AFE_BuildIEXCCtrlReg(IEXC_CHANNEL_t iexc1Channel);
static uint32_t AFE_BuildADC1ControlReg(void);
static uint32_t AFE_BuildADC1ChannelCfgReg(uint8_t ainp, uint8_t ainm);

static void AFE_PrepareResultTCD(DMA_InitTypeDef* dmaInit,
                                 uint32_t destAddress,
                                 int32_t nextTcdAddress,
                                 FunctionalState intMajor);
static void AFE_PrepareScriptTCD(DMA_InitTypeDef* dmaInit,
                                 uint32_t srcAddress,
                                 uint32_t destAddress,
                                 int32_t nextTcdAddress,
                                 FunctionalState autoStart);

static void AFE_LogStartup(void);
static void AFE_LogFrameSummary(uint32_t frameIndex);
static void AFE_HandleFaults(void);
static void AFE_FatalHalt(uint32_t code);
static const AFE_SyncFrame_t* AFE_GetFrame(uint32_t frameIndex);

/* 步骤一 / 步骤二 -----------------------------------------*/
#define AFE_SCRIPT_STEP1_INDEX             (0u)
#define AFE_SCRIPT_STEP2_INDEX             (1u)

/* 错误码：初始化阶段一旦失败就停机，便于串口日志快速定位 -------------------*/
#define AFE_FATAL_REF_INIT                (1u)
#define AFE_FATAL_DMAMUX_INIT             (2u)
#define AFE_FATAL_DMA0_INIT               (3u)
#define AFE_FATAL_DMA1_INIT               (4u)

/* 全局状态：帧缓冲与 DMA/TCD 对象都集中放在本文件 ---------------*/

/* 双缓冲帧存储区（frameA + frameB），DMA0 依次写入 4 个 32B 结果块。
 * 规格文档建议帧缓存按 128B 对齐，这样 frameA.step1/step2 与 frameB.step1/step2
 * 会稳定落在 0x00/0x20/0x40/0x60 这四个边界上，便于 DMA 目标地址推导与调试。 */
AFE_SyncFrameBuffer_t g_afeFrameBuffer __ALIGN(128);

__RW uint32_t g_afeFrameReadyFlag;          /* ISR 置 1 通知主循环"有一帧已写完可消费"；主循环清 0 */
__RW uint32_t g_afeReadyFrameIndex;         /* 标识当前就绪帧：AFE_FRAME_A(0) 或 AFE_FRAME_B(1) */
__RW uint32_t g_afeLastDma0DestAddress;     /* ISR 记录 DMA0 上次写入的目标地址，用于帧切换判定 */
__RW uint32_t g_afeLogRequestFlag;          /* ISR 置 1 请求主循环输出日志；主循环输出后清 0 */
__RW uint32_t g_afeFrameCounter;            /* 主循环累加的帧序号，仅用于日志打印 */

/* 两拍（步骤一 / 步骤二），预先填好寄存器值，DMA1 运行时直接搬到外设*/

static AFE_StepScript_t g_afeStepScripts[2] __ALIGN(32);

static DMA_HandleTypeDef g_afeDma0Handle;   /* DMA0 操作句柄：（ADC→SRAM） */
static DMA_HandleTypeDef g_afeDma1Handle;   /* DMA1 操作句柄：（SRAM→外设寄存器） */
static DMA_InitTypeDef g_afeDma0Init[AFE_RESULT_TCD_COUNT];   /* DMA0 的 4 个 TCD 初始化参数 */
static DMA_InitTypeDef g_afeDma1Init[AFE_SCRIPT_TCD_COUNT];   /* DMA1 的 4 个 TCD 初始化参数 */
/* DMA0 TCD 描述符数组，eDMA Scatter-Gather 硬件要求 32 字节对齐 */
static DMA_DES_N_TypeDef g_afeDma0TcdList[AFE_RESULT_TCD_COUNT] __ALIGN(32);
/* DMA1 TCD 描述符数组，同上，32 字节对齐是硬性约束 */
static DMA_DES_N_TypeDef g_afeDma1TcdList[AFE_SCRIPT_TCD_COUNT] __ALIGN(32);

/* 一旦检测到 DMA / ADC 故障就锁存，防止重复打印错误日志 ----------------------*/
static __RW uint32_t g_afeFaultLatched;
static ADC_InitTypeDef g_afeAdc0LogCfg;   /* ADC0: 单极性 AIN4-AVSS */
static ADC_InitTypeDef g_afeAdc1LogCfg;   /* ADC1: 双极性，step1/step2 共用换算口径 */

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint32_t readyFrameIndex;

    LHL_IWDG_Stop();

    /* 初始化。 */
    SystemClock_Config();
    GPIO_Config();
    UART0_Config();

    /* 所有运行态对象先清零，避免描述符或状态位带入旧值。 */
    memset(&g_afeFrameBuffer, 0, sizeof(g_afeFrameBuffer));
    memset(g_afeStepScripts, 0, sizeof(g_afeStepScripts));
    memset(g_afeDma0Init, 0, sizeof(g_afeDma0Init));
    memset(g_afeDma1Init, 0, sizeof(g_afeDma1Init));
    memset(g_afeDma0TcdList, 0, sizeof(g_afeDma0TcdList));
    memset(g_afeDma1TcdList, 0, sizeof(g_afeDma1TcdList));

    g_afeFrameReadyFlag = 0u;
    g_afeReadyFrameIndex = AFE_FRAME_A;
    g_afeLastDma0DestAddress = 0u;
    g_afeLogRequestFlag = 0u;
    g_afeFrameCounter = 0u;
    g_afeFaultLatched = 0u;

    /* 初始化 */
    AFE_InitReference();
    AFE_PrepareStepScripts();
    AFE_InitExcitationCurrent();
    AFE_InitADCs();
    AFE_InitTIM2();
    AFE_InitXLINK();
    AFE_InitDMAMUX();
    AFE_InitDMA0();
    AFE_InitDMA1();

    NVIC_EnableIRQ(DMA1_CH0_IRQn);
    NVIC_SetPriority(DMA1_CH0_IRQn, 1);

    /* DMA1 先待命，DMA0 再等 ADC0_RDY 请求；最后才打开 TIM2 节拍。 */
    LHL_DMA_Start(&g_afeDma1Handle);
    LHL_DMA_Start(&g_afeDma0Handle);

    AFE_LogStartup();

    LHL_TIM_Start(pTIM2);

    while (1)
    {
        AFE_HandleFaults();

        if (g_afeFrameReadyFlag != 0u)
        {
            readyFrameIndex = g_afeReadyFrameIndex;

            g_afeFrameReadyFlag = 0u;

#if (AFE_RUNTIME_LOG_ENABLE && AFE_RUNTIME_LOG_FRAME_ENABLE)
            if (g_afeLogRequestFlag != 0u)
            {
                g_afeLogRequestFlag = 0u;
                /* 日志输出 */
                AFE_LogFrameSummary(readyFrameIndex);
            }
#endif
        }
    }
}

/* 使用内部HSI时钟，将HCLK/APB时钟统一配置到4MHz */
static void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef Clock_InitStructure;

    Clock_InitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2;
    Clock_InitStructure.AHBCLKDivider = RCC_SYSCLK_DIV4;
    Clock_InitStructure.APB1CLKDivider = RCC_HCLK_DIV1;
    Clock_InitStructure.APB2CLKDivider = RCC_HCLK_DIV1;

    if (LHL_RCC_ClockConfig(&Clock_InitStructure, LHL_NRM_TIMEOUT) != LHL_OK)
    {
        while (1)
        {
        }
    }
}

/* 配置LED引脚：P0.0 */
static void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;

    GPIO_InitStructure.Pin = AFE_LED_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;

    LHL_GPIO_Init(AFE_LED_PORT, &GPIO_InitStructure);
    LHL_GPIO_ResetPins(AFE_LED_PORT, AFE_LED_PIN);
}

/* 配置UART0：P0.1为RX，P0.2为TX，波特率115200-8N1 */
static void UART0_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    UART_InitTypeDef UART_InitStructure;

    GPIO_InitStructure.Pin = AFE_UART_RX_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0;
    LHL_GPIO_Init(AFE_UART_PORT, &GPIO_InitStructure);

    GPIO_InitStructure.Pin = AFE_UART_TX_PIN;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0;
    LHL_GPIO_Init(AFE_UART_PORT, &GPIO_InitStructure);

    UART_InitStructure.UART_BaudRate = AFE_UART_BAUDRATE;
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;
    UART_InitStructure.UART_StopBits = UART_StopBits_1;
    UART_InitStructure.UART_Parity = UART_Parity_None;
    LHL_UART_Init(pUART0, &UART_InitStructure);
}

static void AFE_InitReference(void)
{
    REF_InitTypeDef refInit;

    refInit.VREF = REF_INTERNAL_2P5V;
    refInit.VREF_Boost = DISABLE;
    refInit.VDRIVE = REF_INTERNAL_OFF;
    refInit.VDRIVE_Boost = DISABLE;

    if (LHL_REF_Init(&refInit) != LHL_OK)
    {
        AFE_FatalHalt(AFE_FATAL_REF_INIT);
    }
}

/* 预先生成步骤一 / 步骤二，DMA1 运行时只负责写回硬件。 */
static void AFE_PrepareStepScripts(void)
{
    g_afeStepScripts[AFE_SCRIPT_STEP1_INDEX].iexc_range = AFE_BuildIEXCRangeReg();
    g_afeStepScripts[AFE_SCRIPT_STEP1_INDEX].iexc_ctrl = AFE_BuildIEXCCtrlReg(AFE_IEXC1_STEP1_CHANNEL);
    g_afeStepScripts[AFE_SCRIPT_STEP1_INDEX].adc1_control = AFE_BuildADC1ControlReg();
    g_afeStepScripts[AFE_SCRIPT_STEP1_INDEX].adc1_channel_cfg =AFE_BuildADC1ChannelCfgReg(AFE_ADC1_STEP1_AINP, AFE_ADC1_STEP1_AINM);

    g_afeStepScripts[AFE_SCRIPT_STEP2_INDEX].iexc_range = AFE_BuildIEXCRangeReg();
    g_afeStepScripts[AFE_SCRIPT_STEP2_INDEX].iexc_ctrl = AFE_BuildIEXCCtrlReg(AFE_IEXC1_STEP2_CHANNEL);
    g_afeStepScripts[AFE_SCRIPT_STEP2_INDEX].adc1_control = AFE_BuildADC1ControlReg();
    g_afeStepScripts[AFE_SCRIPT_STEP2_INDEX].adc1_channel_cfg =AFE_BuildADC1ChannelCfgReg(AFE_ADC1_STEP2_AINP, AFE_ADC1_STEP2_AINM);
}

static void AFE_InitExcitationCurrent(void)
{
    /* 启动恒流源输出。 */
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC0, AFE_IEXC_FIXED_RANGE, AFE_IEXC0_CHANNEL);
    LHL_ADC_StartExcitationCurrent(EXC_CURRENT_SRC1, AFE_IEXC_FIXED_RANGE, AFE_IEXC1_STEP1_CHANNEL);

    pAFE->IEXC_RANGE = g_afeStepScripts[AFE_SCRIPT_STEP1_INDEX].iexc_range;
    pAFE->IEXC_CTRL = g_afeStepScripts[AFE_SCRIPT_STEP1_INDEX].iexc_ctrl;
}

static void AFE_InitADCs(void)
{
    ADC_InitTypeDef adcInit;

    memset(&adcInit, 0, sizeof(adcInit));
    memset(&g_afeAdc0LogCfg, 0, sizeof(g_afeAdc0LogCfg));
    memset(&g_afeAdc1LogCfg, 0, sizeof(g_afeAdc1LogCfg));

    adcInit.FS = AFE_ADC_FS;
    adcInit.PGA = ADC_PGA_GAIN_1;
    adcInit.Mode = ADC_MODE_SINGLE_CONVERSION;
    adcInit.Trigger = ADC_TRIGGER_HARDWARE;
    adcInit.ReferenceSelect = ADC_REF_REFP_to_REFN;
    adcInit.REF_BUFP = ENABLE;
    adcInit.REF_BUFM = ENABLE;
    adcInit.REF_Precharge = DISABLE;
    adcInit.Reference = AFE_ADC_REFERENCE_MV;

    /* ADC0 固定测量组3：AIN4-AVSS。 */
    adcInit.AINP = AFE_ADC0_AINP;
    adcInit.AINM = AFE_ADC0_AINM;
    adcInit.Code = ADC_CODE_BIPOLAR;
    LHL_ADC_Init(ADC_0, &adcInit);
    g_afeAdc0LogCfg = adcInit;   

    /* ADC1 按步骤一装入，后续由 DMA1 在两步间切换。 */
    adcInit.AINP = AFE_ADC1_STEP1_AINP;
    adcInit.AINM = AFE_ADC1_STEP1_AINM;
    adcInit.Code = ADC_CODE_BIPOLAR;
    LHL_ADC_Init(ADC_1, &adcInit);
    g_afeAdc1LogCfg = adcInit;   
    LHL_ADC_SetSync(ENABLE);
    LHL_ADC_DMACmd(ADC_0, ENABLE);
    LHL_ADC_DMACmd(ADC_1, ENABLE);
}

static void AFE_InitTIM2(void)
{
    TIM_InitTypeDef timInit;

    memset(&timInit, 0, sizeof(timInit));

    timInit.Period = AFE_TIM2_ARR;
    timInit.Prescaler = AFE_TIM2_PSC;
    timInit.ClockDivision = TIM_CKD_DIV1;
    timInit.CounterMode = TIM_COUNTERMODE_UP;
    timInit.AutoReloadPreload = ENABLE;

    LHL_TIM_Init(pTIM2, &timInit);
    /* TIM2 以更新事件作为 TRGO，统一定义采样边界。 */
    LHL_TIM_SetOutputTrigger(pTIM2, AFE_TIM2_TRGO_SOURCE);
}

static void AFE_InitXLINK(void)
{
    XLINK_InitTypeDef xlinkInit;

    memset(&xlinkInit, 0, sizeof(xlinkInit));

    /* TIM2_TRGO -> ADC0_TRIG，ADC1 通过 SIMU 跟随同步启动。 */
    xlinkInit.XLink_0_Input = XLINK0_INPUT_TIM2_TRGO;
    xlinkInit.XLink_0_Output = XLINK0_OUTPUT_ADC0_TRIG;

    LHL_XLINK_Init(&xlinkInit);
}

static void AFE_InitDMAMUX(void)
{
    DMAMUX_InitTypeDef dmamuxInit;

    memset(&dmamuxInit, 0, sizeof(dmamuxInit));

    dmamuxInit.DMA_Channel = AFE_RESULT_DMA_CHANNEL;
    dmamuxInit.Request_Source = REQUEST_SOURCE_ADC0;
    dmamuxInit.Periodic_Trigger = DISABLE;
    dmamuxInit.Cmd = ENABLE;

    if (LHL_DMAMUX_Init(&dmamuxInit) != LHL_OK)
    {
        AFE_FatalHalt(AFE_FATAL_DMAMUX_INIT);
    }
}

static void AFE_InitDMA0(void)
{
    memset(&g_afeDma0Handle, 0, sizeof(g_afeDma0Handle));

    g_afeDma0Handle.Channel = AFE_RESULT_DMA_CHANNEL;
    g_afeDma0Handle.Mode = DMA_SCATTER_GATHER_MODE;
    g_afeDma0Handle.Request = DMA_HARDWARE_REQUEST;
    g_afeDma0Handle.TCD_Count = AFE_RESULT_TCD_COUNT;
    g_afeDma0Handle.TCD_List = g_afeDma0TcdList;
    g_afeDma0Handle.TCD_Init = g_afeDma0Init;

    /* 4 个结果 TCD 对应 frameA.step1 -> frameA.step2 -> frameB.step1 -> frameB.step2。 */
    AFE_PrepareResultTCD(&g_afeDma0Init[0],
                         (uint32_t)(uintptr_t)&g_afeFrameBuffer.frameA.step1,
                         (int32_t)(intptr_t)&g_afeDma0TcdList[1],
                         DISABLE);
    AFE_PrepareResultTCD(&g_afeDma0Init[1],
                         (uint32_t)(uintptr_t)&g_afeFrameBuffer.frameA.step2,
                         (int32_t)(intptr_t)&g_afeDma0TcdList[2],
                         ENABLE);
    AFE_PrepareResultTCD(&g_afeDma0Init[2],
                         (uint32_t)(uintptr_t)&g_afeFrameBuffer.frameB.step1,
                         (int32_t)(intptr_t)&g_afeDma0TcdList[3],
                         DISABLE);
    AFE_PrepareResultTCD(&g_afeDma0Init[3],
                         (uint32_t)(uintptr_t)&g_afeFrameBuffer.frameB.step2,
                         (int32_t)(intptr_t)&g_afeDma0TcdList[0],
                         ENABLE);

    if (LHL_DMA_Init(&g_afeDma0Handle) != LHL_OK)
    {
        AFE_FatalHalt(AFE_FATAL_DMA0_INIT);
    }
}

static void AFE_InitDMA1(void)
{
    memset(&g_afeDma1Handle, 0, sizeof(g_afeDma1Handle));

    g_afeDma1Handle.Channel = AFE_SCRIPT_DMA_CHANNEL;
    g_afeDma1Handle.Mode = DMA_SCATTER_GATHER_MODE;
    g_afeDma1Handle.Request = DMA_HARDWARE_REQUEST;
    g_afeDma1Handle.TCD_Count = AFE_SCRIPT_TCD_COUNT;
    g_afeDma1Handle.TCD_List = g_afeDma1TcdList;
    g_afeDma1Handle.TCD_Init = g_afeDma1Init;

    /* 4 个脚本 TCD 成对工作：0/1 准备步骤二，2/3 准备步骤一。 */
    AFE_PrepareScriptTCD(&g_afeDma1Init[0],
                         (uint32_t)(uintptr_t)&g_afeStepScripts[AFE_SCRIPT_STEP2_INDEX].iexc_range,
                         (uint32_t)(uintptr_t)&pAFE->IEXC_RANGE,
                         (int32_t)(intptr_t)&g_afeDma1TcdList[1],
                         DISABLE);
    AFE_PrepareScriptTCD(&g_afeDma1Init[1],
                         (uint32_t)(uintptr_t)&g_afeStepScripts[AFE_SCRIPT_STEP2_INDEX].adc1_control,
                         (uint32_t)(uintptr_t)&pADC->ADC_CONTROL_1,
                         (int32_t)(intptr_t)&g_afeDma1TcdList[2],
                         ENABLE);
    AFE_PrepareScriptTCD(&g_afeDma1Init[2],
                         (uint32_t)(uintptr_t)&g_afeStepScripts[AFE_SCRIPT_STEP1_INDEX].iexc_range,
                         (uint32_t)(uintptr_t)&pAFE->IEXC_RANGE,
                         (int32_t)(intptr_t)&g_afeDma1TcdList[3],
                         DISABLE);
    AFE_PrepareScriptTCD(&g_afeDma1Init[3],
                         (uint32_t)(uintptr_t)&g_afeStepScripts[AFE_SCRIPT_STEP1_INDEX].adc1_control,
                         (uint32_t)(uintptr_t)&pADC->ADC_CONTROL_1,
                         (int32_t)(intptr_t)&g_afeDma1TcdList[0],
                         ENABLE);

    if (LHL_DMA_Init(&g_afeDma1Handle) != LHL_OK)
    {
        AFE_FatalHalt(AFE_FATAL_DMA1_INIT);
    }
}

static uint32_t AFE_BuildIEXCRangeReg(void)
{
    /* 第一版两路 IEXC 都固定在 200uA，仅切换 IEXC1 的输出通道。 */
    return ((uint32_t)AFE_IEXC_FIXED_RANGE << AFE_IEXC_RANGE_IEXC0_RANGE_Pos) |
           ((uint32_t)AFE_IEXC_FIXED_RANGE << AFE_IEXC_RANGE_IEXC1_RANGE_Pos);
}

static uint32_t AFE_BuildIEXCCtrlReg(IEXC_CHANNEL_t iexc1Channel)
{
    /* IEXC0 固定到 AIN3，IEXC1 在 AIN2 / AIN5 之间切换。 */
    return ((uint32_t)AFE_IEXC0_CHANNEL << AFE_IEXC_CTRL_IEXC0_CHAN_Pos) |
           ((uint32_t)iexc1Channel << AFE_IEXC_CTRL_IEXC1_CHAN_Pos) |
           AFE_IEXC_CTRL_IEXC0_EN_Msk |
           AFE_IEXC_CTRL_IEXC1_EN_Msk;
}

static uint32_t AFE_BuildADC1ControlReg(void)
{
    /* DMA1 只需要重装 ADC1 的单次硬件触发控制口径。 */
    return ((uint32_t)ADC_MODE_SINGLE_CONVERSION << ADC_SUBSYS_USER_ADC_CONTROL_1_MODE_Pos) |
           ((uint32_t)ADC_TRIGGER_HARDWARE << ADC_SUBSYS_USER_ADC_CONTROL_1_TRIG_SRC_SEL_Pos);
}

static uint32_t AFE_BuildADC1ChannelCfgReg(uint8_t ainp, uint8_t ainm)
{
    return ((uint32_t)ainp << ADC_SUBSYS_USER_CHANNEL_CFG_1_AINP_Pos) |
           ((uint32_t)ainm << ADC_SUBSYS_USER_CHANNEL_CFG_1_AINM_Pos);
}

static void AFE_PrepareResultTCD(DMA_InitTypeDef* dmaInit,
                                 uint32_t destAddress,
                                 int32_t nextTcdAddress,
                                 FunctionalState intMajor)
{
    memset(dmaInit, 0, sizeof(*dmaInit));

    dmaInit->Direction = DMA_PERIPH_TO_MEMORY;
    dmaInit->Src_Address = (uint32_t)(uintptr_t)&pADC->IO_CONTROL_IOUT;
    dmaInit->Dest_Address = destAddress;
    dmaInit->Data_Width = DMA_DATA_WIDTH_16B;
    dmaInit->Data_Size = 2;
    dmaInit->Repetition = 1;
    /* 采用间隔传输：首块读 ADC0，第二块跨 48B 读到 ADC1 窗口。 */
    dmaInit->Trans_Mode = DMA_INTERVAL_TRANSMISSION;
    dmaInit->Src_Interval_Factor = 3;
    dmaInit->Dest_Interval_Factor = 1;
    dmaInit->Chaining = TO_DMA_CHANNEL_1;
    dmaInit->TCD_Address = nextTcdAddress;
    dmaInit->Auto_Start = DISABLE;
    dmaInit->INT_Major = intMajor;
    dmaInit->INT_Half = DISABLE;
}

static void AFE_PrepareScriptTCD(DMA_InitTypeDef* dmaInit,
                                 uint32_t srcAddress,
                                 uint32_t destAddress,
                                 int32_t nextTcdAddress,
                                 FunctionalState autoStart)
{
    memset(dmaInit, 0, sizeof(*dmaInit));

    dmaInit->Direction = DMA_MEMORY_TO_PERIPH;
    dmaInit->Src_Address = srcAddress;
    dmaInit->Dest_Address = destAddress;
    dmaInit->Data_Width = DMA_DATA_WIDTH_4B;
    /* 单个脚本 TCD 一次写两个 32-bit 寄存器：IEXC 或 ADC1 配置对。 */
    dmaInit->Data_Size = 2;
    dmaInit->Repetition = 1;
    dmaInit->Trans_Mode = DMA_CYCLIC_TRANSMISSION;
    dmaInit->Chaining = TO_DMA_CHANNEL_NONE;
    dmaInit->TCD_Address = nextTcdAddress;
    dmaInit->Auto_Start = autoStart;
    dmaInit->INT_Major = DISABLE;
    dmaInit->INT_Half = DISABLE;
}

static void AFE_LogStartup(void)
{
#if (AFE_RUNTIME_LOG_ENABLE && AFE_RUNTIME_LOG_INIT_ENABLE)
    printf("\r\n***** LanShi AFE DMA Sync Acquisition *****\r\n");
    printf("[AFE] UART0=%lu, FS=ADC_SPS_10, TIM2_CLK=%luHz\r\n",
           (unsigned long)AFE_UART_BAUDRATE,
           (unsigned long)AFE_TIM2_INPUT_CLK_HZ);
    printf("[AFE] TIM2_PSC=%lu, TIM2_ARR=%lu, PERIOD_MIN=%luus, PERIOD_TARGET=%luus\r\n",
           (unsigned long)AFE_TIM2_PSC,
           (unsigned long)AFE_TIM2_ARR,
           (unsigned long)AFE_TIM2_PERIOD_MIN_US,
           (unsigned long)AFE_TIM2_PERIOD_TARGET_US);
    printf("[AFE] IEXC0=AIN3@200uA, IEXC1 step1=AIN2, step2=AIN5\r\n");
    printf("[AFE] ADC0=AIN4-AVSS, ADC1 step1=AIN0-AIN1, step2=AIN7-AIN8\r\n");
    printf("[AFE] DMA0 result-chain ready, DMA1 script-chain ready\r\n");
#endif
}

static void AFE_LogFrameSummary(uint32_t frameIndex)
{
    const AFE_SyncFrame_t* frame;
    char frameTag;
#if (AFE_RUNTIME_LOG_FLOAT_PRINTF)
    float a0s1mv, a1s1mv, a0s2mv, a1s2mv;
#else
    /* 定点 mV：保留符号位和三位小数，避免浮点 printf。 */
    float a0s1mv, a1s1mv, a0s2mv, a1s2mv;
    AFE_LogFixedMv_t a0s1fmt, a1s1fmt, a0s2fmt, a1s2fmt;
#endif

    frame = AFE_GetFrame(frameIndex);
    frameTag = (frameIndex == AFE_FRAME_A) ? 'A' : 'B';

    g_afeFrameCounter++;

    /* 换算 mV：LHL_ADC_GetVoltage 返回值单位为 mV（Reference 单位为 mV）*/
    a0s1mv = LHL_ADC_GetVoltage(frame->step1.ADC0_Data, &g_afeAdc0LogCfg);
    a1s1mv = LHL_ADC_GetVoltage(frame->step1.ADC1_Data, &g_afeAdc1LogCfg);
    a0s2mv = LHL_ADC_GetVoltage(frame->step2.ADC0_Data, &g_afeAdc0LogCfg);
    a1s2mv = LHL_ADC_GetVoltage(frame->step2.ADC1_Data, &g_afeAdc1LogCfg);

#if (AFE_RUNTIME_LOG_FLOAT_PRINTF)
    /* 浮点模式：需在启动文件把栈从 0x800 提到 0x1000 */
    printf("[AFE][Frame %lu][%c] S1 A0(ST=%08lx DATA=%08lx %.3fmV) A1(ST=%08lx DATA=%08lx %.3fmV)\r\n",
           (unsigned long)g_afeFrameCounter, frameTag,
           (unsigned long)frame->step1.ADC0_Status, (unsigned long)frame->step1.ADC0_Data, a0s1mv,
           (unsigned long)frame->step1.ADC1_Status, (unsigned long)frame->step1.ADC1_Data, a1s1mv);
    printf("[AFE][Frame %lu][%c] S2 A0(ST=%08lx DATA=%08lx %.3fmV) A1(ST=%08lx DATA=%08lx %.3fmV)\r\n",
           (unsigned long)g_afeFrameCounter, frameTag,
           (unsigned long)frame->step2.ADC0_Status, (unsigned long)frame->step2.ADC0_Data, a0s2mv,
           (unsigned long)frame->step2.ADC1_Status, (unsigned long)frame->step2.ADC1_Data, a1s2mv);
#else
    /* 定点模式（默认）：单独保存符号位，避免 -0.xxxmV 丢失负号。 */
    a0s1fmt = AFE_Log_FormatMillivolts(a0s1mv);
    a1s1fmt = AFE_Log_FormatMillivolts(a1s1mv);
    a0s2fmt = AFE_Log_FormatMillivolts(a0s2mv);
    a1s2fmt = AFE_Log_FormatMillivolts(a1s2mv);

    printf("[AFE][Frame %lu][%c] S1 A0(ST=%08lx DATA=%08lx %s%lu.%03lumV) A1(ST=%08lx DATA=%08lx %s%lu.%03lumV)\r\n",
           (unsigned long)g_afeFrameCounter, frameTag,
           (unsigned long)frame->step1.ADC0_Status,
           (unsigned long)frame->step1.ADC0_Data,
           (a0s1fmt.is_negative != 0u) ? "-" : "",
           (unsigned long)a0s1fmt.integer_part,
           (unsigned long)a0s1fmt.fractional_part,
           (unsigned long)frame->step1.ADC1_Status,
           (unsigned long)frame->step1.ADC1_Data,
           (a1s1fmt.is_negative != 0u) ? "-" : "",
           (unsigned long)a1s1fmt.integer_part,
           (unsigned long)a1s1fmt.fractional_part);
    printf("[AFE][Frame %lu][%c] S2 A0(ST=%08lx DATA=%08lx %s%lu.%03lumV) A1(ST=%08lx DATA=%08lx %s%lu.%03lumV)\r\n",
           (unsigned long)g_afeFrameCounter, frameTag,
           (unsigned long)frame->step2.ADC0_Status,
           (unsigned long)frame->step2.ADC0_Data,
           (a0s2fmt.is_negative != 0u) ? "-" : "",
           (unsigned long)a0s2fmt.integer_part,
           (unsigned long)a0s2fmt.fractional_part,
           (unsigned long)frame->step2.ADC1_Status,
           (unsigned long)frame->step2.ADC1_Data,
           (a1s2fmt.is_negative != 0u) ? "-" : "",
           (unsigned long)a1s2fmt.integer_part,
           (unsigned long)a1s2fmt.fractional_part);
#endif
}

static void AFE_HandleFaults(void)
{
    uint32_t dmaEs;
    uint32_t dmaErr;
    uint32_t adcErr;
    uint32_t adcStatus0;
    uint32_t adcStatus1;

    if (g_afeFaultLatched != 0u)
    {
        return;
    }

    dmaEs = pDMA_CONTROL->DMA_ES;
    dmaErr = pDMA_CONTROL->DMA_ERR;
    adcErr = pADC->ERROR_STATUS;
    adcStatus0 = pADC->ADC_STATUS_0;
    adcStatus1 = pADC->ADC_STATUS_1;

    /* 任何 DMA / ADC 错误一旦出现，立即停 TIM2 与 DMA，保持现场供串口观察。 */
    if (((dmaEs & DMA_ES_VLD_Msk) != 0u) ||
        (dmaErr != 0u) ||
        (adcErr != 0u) ||
        ((adcStatus0 & ADC_SUBSYS_USER_ADC_STATUS_0_ERROR_FLAG_Msk) != 0u) ||
        ((adcStatus1 & ADC_SUBSYS_USER_ADC_STATUS_1_ERROR_FLAG_Msk) != 0u))
    {
        g_afeFaultLatched = 1u;

        LHL_TIM_Stop(pTIM2);
        LHL_DMA_Stop(&g_afeDma0Handle);
        LHL_DMA_Stop(&g_afeDma1Handle);

#if (AFE_RUNTIME_LOG_ENABLE && AFE_RUNTIME_LOG_ERROR_ENABLE)
        printf("[AFE][FAULT] DMA_ES=%08lx DMA_ERR=%08lx ADC_ERR=%08lx ADC0_ST=%08lx ADC1_ST=%08lx\r\n",
               (unsigned long)dmaEs,
               (unsigned long)dmaErr,
               (unsigned long)adcErr,
               (unsigned long)adcStatus0,
               (unsigned long)adcStatus1);
#endif

        while (1)
        {
        }
    }
}

static void AFE_FatalHalt(uint32_t code)
{
#if (AFE_RUNTIME_LOG_ENABLE && AFE_RUNTIME_LOG_ERROR_ENABLE)
    printf("[AFE][FATAL] code=%lu\r\n", (unsigned long)code);
#endif

    while (1)
    {
    }
}

static const AFE_SyncFrame_t* AFE_GetFrame(uint32_t frameIndex)
{
    if (frameIndex == AFE_FRAME_A)
    {
        return &g_afeFrameBuffer.frameA;
    }

    return &g_afeFrameBuffer.frameB;
}

/*********************************End of File**********************************/
