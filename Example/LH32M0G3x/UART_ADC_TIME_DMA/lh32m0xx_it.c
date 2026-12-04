/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Private define ------------------------------------------------------------*/

/******************************************************************************/
/*            Cortex-M0+ Processor Exceptions Handlers                        */
/******************************************************************************/

/**
  * @brief  This function handles NMI exception.
  * @param  None
  * @retval None
  */
void NMI_Handler(void)
{
    /* Go to infinite loop when Hard Fault exception occurs */
    while (1);
}

/**
  * @brief  This function handles Hard Fault exception.
  * @param  None
  * @retval None
  */
void HardFault_Handler(void)
{
    /* Go to infinite loop when Hard Fault exception occurs */
    while (1);
}

/**
  * @brief  This function handles SVCall exception.
  * @param  None
  * @retval None
  */
void SVC_Handler(void)
{
}

/**
  * @brief  This function handles PendSVC exception.
  * @param  None
  * @retval None
  */
void PendSV_Handler(void)
{
}

/**
  * @brief  This function handles SysTick Handler.
  * @param  None
  * @retval None
  */
void SysTick_Handler(void)
{
    LHL_IncTick();
}

/******************************************************************************/
/*                 LH32M0xx  Peripherals Interrupt Handlers                   */
/******************************************************************************/

/**
  * @brief  BTIM1 定时器超时中断入口 (对应中断向量 TIM6_IRQn)
  * @note   当串口线上超过约 3 个字节传输时间没有新数据时，硬件沙漏漏完触发此中断，判定串口接收一帧结束
  */
void TIM6_IRQHandler(void)
{
    // 确认是否是 BTIM1 中断触发
    if (LHL_BTIM_GetPending(BTIMER_1) == SET)
    {
        // 1. 判定一帧结束，立即关闭 BTIM1 定时器，防止未发数前持续产生中断
        LHL_BTIM_Stop(BTIMER_1);
        
        // 2. 硬件写 1 清除 BTIM1 中断挂起标志位
        LHL_BTIM_ClearPending(BTIMER_1);
        
        // 3. 翻转 P0.0 LED 指示灯电平，表示成功检测到一帧空闲帧
        LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_0);
        
        // 4. 置位空闲通信接收完成标志位，通知主循环进行取帧打印
        bCommFlag = true;
    }
}

/**
  * @brief  DMA1 通道 2 和通道 3 共享中断入口 (对应中断向量 DMA1_CH2_CH3_IRQn)
  * @note   ADC0 使用 DMA_CHANNEL_2 搬运数据，通过半中断和主中断实现乒乓双缓冲
  */
void DMA1_CH2_3_IRQHandler(void)
{
    // 确认是否是 DMA_CHANNEL_2 (ADC0 DMA) 触发了中断
    DMA_IT_t pending_it = LHL_DMA_GetPending(DMA_CHANNEL_2);
    
    if (pending_it != 0)
    {
        if (pending_it == DMA_IT_HALF)
        {
            // 半满中断：前 10 个数据 (Buffer A) 已经填满
            adcFlag = 1;
        }
        else
        {
            // 全满/主中断：后 10 个数据 (Buffer B) 已经填满
            adcFlag = 2;
        }
        
        // 清除 DMA_CHANNEL_2 中断挂起标志位
        LHL_DMA_ClearPending(DMA_CHANNEL_2);
    }
}

/*********************************End of File**********************************/
