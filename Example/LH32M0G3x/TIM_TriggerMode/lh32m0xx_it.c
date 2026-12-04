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
  * @brief  This function handles TIM1 interrupt request.
  * @param  None
  * @retval None
  */
void TIM1_IRQHandler(void)
{ 
    if (LHL_TIM_GetPending(pTIM1, TIM_IT_UPDATE) == SET)        // TIM1 UPDATE中断
    {
        LHL_TIM_ClearPending(pTIM1, TIM_IT_UPDATE);             
        uCaptureIndex = 0xFF;
        LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);                   // 关LED  
    }
    if (LHL_TIM_GetPending(pTIM1, TIM_IT_CC1)  == SET)          // TIM1 CC1中断
    {
        LHL_TIM_ClearPending(pTIM1, TIM_IT_CC1);        
        uICValue = LHL_TIM_IC_GetCapture(pTIM1, TIM_CHANNEL_1); // 获取捕获值   
        if (uICValue <= 1)                                      // 首次触发
        {
            uCaptureIndex = 0x01;
            LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);             // 开LED  
        }
        else
        {
            uCaptureIndex = 0x02;                               // 非首次触发
        }    
    }

}

/**
  * @brief  This function handles EXTI2 & EXTI3 interrupt request.
  * @param  None
  * @retval None
  */
void EXTI2_3_IRQHandler(void)
{
    if (LHL_EXTI_GetPending(EXTI_LINE_3) == SET)
    {
        LHL_EXTI_ClearPending(EXTI_LINE_3);
    }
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
