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
uint8_t uCaptureIndex = 0;
uint32_t uICValue1, uICValue2;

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
    uint32_t uValueDiff, uFrequency;
    
    //if (LHL_TIM_GetPending(pTIM1, TIM_IT_CC1) != RESET)  // 判断是否TIM1 CC1中断
    //{
        LHL_TIM_ClearPending(pTIM1, TIM_IT_CC1);         // 清除中断标志
       // LHL_TIM_IC_Stop(pTIM1, TIM_CHANNEL_1);

//        if (uCaptureIndex == 0)
//        {
//            /* 获取首次捕获计数值 */
//            //uICValue1 = LHL_TIM_IC_GetCapture(pTIM1, TIM_CHANNEL_1);
//            uICValue1 = pTIM1->SR;
//                    uCaptureIndex++;

//        }
//        else if (uCaptureIndex == 1)
//        {     
//                /* 获取第二次捕获计数值 */
//            //uICValue2 = LHL_TIM_IC_GetCapture(pTIM1, TIM_CHANNEL_1);
//            uICValue2 = pTIM1->SR;
//                    uCaptureIndex++;


//        }

    //}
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
                
        /* 每次按下按键K1, 则占空比增加10%，最高至90%后往复循环 */
        if (DutyValue < 90)
        {
            DutyValue += 10;
        }
        else
        {
            DutyValue = 10;
        }
        LHL_TIM_PWM_SetDutyCycle(pTIM1, DutyValue, TIM_CHANNEL_1);
#ifdef QFN48_PKG
        LHL_TIM_PWM_SetDutyCycle(pTIM1, DutyValue, TIM_CHANNEL_2);
#endif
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
