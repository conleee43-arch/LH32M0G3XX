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
/*  Add here the Interrupt Handler for the used peripheral(s) (PPP), for the  */
/*  available peripheral interrupt handler's name please refer to the startup */
/*  file (startup.s).                                                         */
/******************************************************************************/

/**
  * @brief  This function handles DMA CHANNEL0 interrupt request.
  * @param  None
  * @retval None
  */
void DMA1_CH0_IRQHandler(void)
{
    LHL_DMA_ClearPending(DMA_CHANNEL_0);
}
 
/**
 * @brief  This function handles DMA CHANNEL1 interrupt request.
 * @param  None
 * @retval None
 */
void DMA1_CH1_IRQHandler(void)
{
    LHL_DMA_ClearPending(DMA_CHANNEL_1);
}

/**
  * @brief  This function handles TIM6(BTIMER_1) interrupt request.
  * @param  None
  * @retval None
  */
void TIM6_IRQHandler(void)
{
    /* 此中断触发，意味着检测到UART空闲帧 */
    LHL_BTIM_Stop(BTIMER_1);                                                    // 停止BTIM

    LHL_BTIM_ClearPending(BTIMER_1);                                            // 清中断标志

    LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_0);                                     // 翻转P0.0（LED）

    bCommFlag = true;    
}

/**
  * @brief  This function handles PPP interrupt request.
  * @param  None
  * @retval None
  */
/*void PPP_IRQHandler(void)
{
}*/

/*********************************End of File**********************************/
