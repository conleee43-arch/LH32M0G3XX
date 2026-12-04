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
  * @brief  This function handles UART0 interrupt request.
  * @param  None
  * @retval None
  */
void UART0_IRQHandler(void)
{    
    uint8_t it = LHL_UART_GetITStatus(pUART0);                                  // 获取中断标志位

    switch (it) {
        case UART_IT_RXNE:
            uart_buffer[counter++] = LHL_UART_ReadData(pUART0);                 // 接收数据
            break;
        
        case UART_IT_TXE:
            if(counter)                                                         // 如果缓存还有数据
            {
                LHL_UART_WriteData(pUART0, uart_buffer[--counter]);             // 送出数据
            }
            else
            {
                LHL_UART_WriteData(pUART0, 0x00);                               // Send NULL
                LHL_UART_ITConfig(pUART0, UART_IT_ETBEI, DISABLE);              // 关闭发送中断
            }
            break;
         
        case UART_IT_ERROR:
            printf("\n! E:%x\n",it);                                            // 打印错误信息（例如校验错误）
            LHL_UART_FlushData(pUART0);                                         // 丢弃数据（如果需要保留数据调用ReadData）            
            break;
            
        default:
            break;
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
