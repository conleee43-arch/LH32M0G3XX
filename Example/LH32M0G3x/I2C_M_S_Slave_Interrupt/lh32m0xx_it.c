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
/*            Cortex-M0 Processor Exceptions Handlers                         */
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
  * @brief  This function handles PPP interrupt request.
  * @param  None
  * @retval None
  */
void I2C1_EV_IRQHandler(void)
{
    uint32_t flag = LHL_I2C_GetLastFlag();
    
    if (flag & I2C_SR1_ADDR_Msk)
    {
        /* 从机地址匹配 */
        if (flag & (I2C_SR2_TRA_Msk<<16))
        {
            /* 从机发送器模式，发出首个数据 */
            hI2C.Mode = I2C_MODE_SLAVE_TRANSMITTER;
            LHL_I2C_SendData(hI2C.TxData[hI2C.Count++]);
        }
        else
        {
            /* 从机接收器模式 */
            hI2C.Mode = I2C_MODE_SLAVE_RECEIVER;      
        }
    }
    
    if (flag & I2C_SR1_RXNE_Msk)
	{
        /* 从机接收数据 */
        hI2C.RxData[hI2C.Count++] = LHL_I2C_ReceiveData();
        if (hI2C.Count >= hI2C.Size) hI2C.Count = 0;        // 如果接收数据Count超过最大Size，则覆盖写入
	}
    
    if (flag & I2C_SR1_TXE_Msk)
	{
		/* 从机发出数据 */
        LHL_I2C_SendData(hI2C.TxData[hI2C.Count++]);
        if (hI2C.Count >= hI2C.Size) hI2C.Count = 0;        // 如果接收数据Count超过最大Size，则重复读取
	}
    
    if (flag & I2C_SR1_AF_Msk)
    {
        /* 从接收器模式：主机回复NACK */
        LHL_I2C_ClearFlag(I2C_FLAG_AF);
        /* 发送完成 */
        hI2C.Status = I2C_STATE_NACK;
    }
    
    if (flag & I2C_SR1_STOPF_Msk)
    {
        /* 从接收器模式：主机发出STOP */
        LHL_I2C_GenerateSTOP(ENABLE);
        /* 接收完成 */
        hI2C.Status = I2C_STATE_STOP;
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

/*********************************End of File**********************************/
