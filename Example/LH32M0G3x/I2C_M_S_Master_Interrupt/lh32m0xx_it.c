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
  * @brief  This function handles I2C interrupt request.
  * @param  None
  * @retval None
  */
void I2C1_EV_IRQHandler(void)
{
    uint32_t flag = LHL_I2C_GetLastFlag();
    uint16_t timeout;
    
    if (flag & I2C_SR1_SB_Msk)
    {
        /* 产生起始条件后，主机发送地址 */
        LHL_I2C_Send7bitAddress((uint8_t)hI2C.Init.Address, hI2C.Mode);
        hI2C.Status = I2C_STATE_ADDRESS;
    }
    
    if (flag & I2C_SR1_ADDR_Msk)
    {
        /* 得到从机地址响应后，进入主发送器或主接收器模式 */
        if (hI2C.Mode == I2C_MODE_MASTER_RECEIVER)
        {
            /* 主接收器模式 */
            if (hI2C.Size == 1)
            {
                /* 数据量为1需要提前设置NACK和STOP */
                LHL_I2C_AcknowledgeConfig(DISABLE);
                LHL_I2C_GenerateSTOP(ENABLE);
            }
            else
            {
                LHL_I2C_AcknowledgeConfig(ENABLE);
            }
        }
        else if (hI2C.Mode == I2C_MODE_MASTER_TRANSMITTER)
        {
            /* 主发送器模式：地址匹配后发出首个数据 */
            LHL_I2C_SendData(hI2C.TxData[hI2C.Count++]);            
            if (hI2C.Size == 1)
            {
                /* 数据量为1需要提前设置STOP */
                LHL_I2C_GenerateSTOP(ENABLE);
                hI2C.Status = I2C_STATE_TRANSMITTED;
            }
        }
    }
    
    if (flag & I2C_SR1_RXNE_Msk)
    {
        /* 主接收器模式：判断接收数据数量，主动NACK  */
        if (hI2C.Count == (hI2C.Size-2))
        {
            /* 还剩1个字节时设置NACK和STOP（当前1个字节未读） */
            LHL_I2C_AcknowledgeConfig(DISABLE);
            LHL_I2C_GenerateSTOP(ENABLE);
            hI2C.RxData[hI2C.Count++] = LHL_I2C_ReceiveData();
        }
        else if (hI2C.Count == (hI2C.Size-1))
        {
            /* 最后一个字节接收完成 */
            hI2C.RxData[hI2C.Count++] = LHL_I2C_ReceiveData();
            hI2C.Status = I2C_STATE_RECEIVED;
        }
        else if (hI2C.Count < (hI2C.Size-2))
        {
            hI2C.RxData[hI2C.Count++] = LHL_I2C_ReceiveData();
            hI2C.Status = I2C_STATE_RECEIVING;
        }
    }
    
    if (flag & (I2C_SR1_TXE_Msk))
    {
        /* 主发送器模式：送出数据；发送足够数量后，主动STOP */
        if (hI2C.Count == (hI2C.Size-1))
        {
            LHL_I2C_SendData(hI2C.TxData[hI2C.Count++]);
            LHL_I2C_GenerateSTOP(ENABLE);
            /* 发送完成 */
            hI2C.Status = I2C_STATE_TRANSMITTED;
        }
        else if (hI2C.Count <(hI2C.Size-1))
        {
            LHL_I2C_SendData(hI2C.TxData[hI2C.Count++]);
            hI2C.Status = I2C_STATE_TRANSMITTING;
        }
    } 
    
    if (flag & I2C_SR1_AF_Msk)
    {
        /* 主发送器模式：若从机回复NACK，则主机产生STOP并重置 */
        LHL_I2C_ClearFlag(I2C_FLAG_AF);
        LHL_I2C_GenerateSTOP(ENABLE);
        
        timeout = 0xFFFF;                                       // 超时参数
        while(pI2C->SR2)
        {
            if (timeout-- == 0)
            {
                /* I2C总线未从BUSY和MASTER恢复：超时错误 */
                hI2C.Status = I2C_STATE_ERROR;
                return;
            }
        }
        
        LHL_I2C_Cmd(DISABLE);
        LHL_I2C_Cmd(ENABLE);
        hI2C.Status = I2C_STATE_NACK;
    }
    
    if (flag & I2C_SR1_STOPF_Msk)
    {
        /* 主机不应检测到STOP（在收到NACK后，STOPF位不被置位）*/
        LHL_I2C_GenerateSTOP(ENABLE);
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

        /*5. I2C主模式，产生一个开始条件 */
        if(LHL_I2C_GetFlag(I2C_FLAG_BUSY) == RESET)
        {
            LHL_I2C_GenerateSTART(ENABLE);            
            hI2C.Status = I2C_STATE_START;
        }
        else
        {
            hI2C.Status = I2C_STATE_BUSY;
        }
        
        LHL_GPIO_TogglePin(pGPIO0, GPIO_PIN_0);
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
