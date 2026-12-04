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
  * @brief  This function handles EXTI2 & EXTI3 interrupt request.
  * @param  None
  * @retval None
  */
void EXTI2_3_IRQHandler(void)
{
    if (LHL_EXTI_GetPending(EXTI_LINE_3) == SET)
    {
        LHL_EXTI_ClearPending(EXTI_LINE_3);
        
        LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0);             // 亮灯
                        
        LHL_ADC_Start(ADC_0);                               // 启动ADC0，转换完成后触发DMA CH0
    }
}

/**
 * @brief  This function handles DMA2 and DMA3 interrupt request.
 * @param  None
 * @retval None
 */
void DMA1_CH1_IRQHandler(void)
{
    LHL_DMA_ClearPending(DMA_CHANNEL_1);
    
    uCurrentBuffer = LHL_DMA_GetDestAddress(DMA_CHANNEL_0); // 获取DMA0当前指向的Buffer

    adcFlag++;                          

    LHL_GPIO_SetPins(pGPIO0, GPIO_PIN_0);                   // 熄灯
}

/**
 * @brief  This function handles DMA2 and DMA3 interrupt request.
 * @param  None
 * @retval None
 */
void DMA1_CH2_3_IRQHandler(void)
{

}

/**
 * @brief  This function handles DMA0 interrupt request.
 * @param  None
 * @retval None
 */
void DMA1_CH0_IRQHandler(void)
{
                         
}

/**
  * @brief  This function handles ADC0 interrupt request.
  * @param  None
  * @retval None
  */
void ADC0_IRQHandler(void)
{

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
