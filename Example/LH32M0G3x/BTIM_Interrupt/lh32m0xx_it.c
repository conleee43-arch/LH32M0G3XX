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
  * @brief  This function handles TIM5(BTIMER_0) interrupt request.
  * @param  None
  * @retval None
  */
void TIM5_IRQHandler(void)
{
    // 清除标志位
    LHL_BTIM_ClearPending(BTIMER_0); 
        
    LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_4);             //翻转P0.4	  
}

/**
  * @brief  This function handles TIM6(BTIMER_1) interrupt request.
  * @param  None
  * @retval None
  */
void TIM6_IRQHandler(void)
{
    // 清除标志位
    LHL_BTIM_ClearPending(BTIMER_1); 
        
    LHL_GPIO_TogglePin(pGPIO1, GPIO_PIN_7);             //翻转P1.7	  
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
