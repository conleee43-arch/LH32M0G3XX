/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include <stdint.h>

#include "lh32m0xx_lhl.h"
#include "afe_dma_sync.h"

/* Private define ------------------------------------------------------------*/

/******************************************************************************/
/*            Cortex-M0+ Processor Exceptions Handlers                        */
/******************************************************************************/

void NMI_Handler(void)
{
    while (1)
    {
    }
}

void HardFault_Handler(void)
{
    while (1)
    {
    }
}

void SVC_Handler(void)
{
}

void PendSV_Handler(void)
{
}

void SysTick_Handler(void)
{
    LHL_IncTick();
}

/******************************************************************************/
/*                 LH32M0xx  Peripherals Interrupt Handlers                   */
/******************************************************************************/

void DMA1_CH0_IRQHandler(void)
{
    LHL_DMA_ClearPending(DMA_CHANNEL_0);

    /* 读取 DMA0 当前目的地址，用于判断刚刚完成的是 A 帧还是 B 帧。 */
    g_afeLastDma0DestAddress = LHL_DMA_GetDestAddress(DMA_CHANNEL_0);

    if (g_afeLastDma0DestAddress < (uint32_t)(uintptr_t)&g_afeFrameBuffer.frameB)
    {
        g_afeReadyFrameIndex = AFE_FRAME_B;
    }
    else
    {
        g_afeReadyFrameIndex = AFE_FRAME_A;
    }

    /* ISR 里只置位标志，不做 printf。 */
    g_afeFrameReadyFlag = 1u;
    g_afeLogRequestFlag = 1u;

    LHL_GPIO_TogglePin(AFE_LED_PORT, AFE_LED_PIN);
}

void DMA1_CH1_IRQHandler(void)
{
    /* DMA1 主要承担脚本装载，此处仅清 pending，避免额外 ISR 开销。 */
    LHL_DMA_ClearPending(DMA_CHANNEL_1);
}

void DMA1_CH2_3_IRQHandler(void)
{
    /* 第一版未使用 DMA2/3。 */
}

/*********************************End of File**********************************/
