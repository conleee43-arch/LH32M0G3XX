/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __LH32M0XX_LHL_H
#define __LH32M0XX_LHL_H

/******************************************************************************
  *
  * @brief                  LH32M0xx LHL驱动库配置                             *
  *
  *****************************************************************************/
/* Define to use LHL Peripheral Drivers --------------------------------------*/
#define USE_LHL_DRIVERS                 /* 使用LHL驱动库                       */

#define LHL_UART_PRINTF pUART0          /* !!! 启用此定义将 printf 重定向指向物理串口 UART0 */

/* Select the right Package and Pinout ---------------------------------------*/
//#define QFN48_PKG
//#define QFN32_PKG
#define QFN40_PKG                       /* !!! 根据设计选择合适封装              */

/* Select Clocks--------------------------------------------------------------*/
#define LSE_VALUE ((uint32_t)32768)     /* LSE 默认频率32.768kHz               */

#define HSE_VALUE ((uint32_t)32000000)  /* !!! HSE 根据设计设定外部高速时钟频率Hz */

/* Select Others -------------------------------------------------------------*/

/* Includes ------------------------------------------------------------------*/
/* @Note: MUST be placed here, at the end of configuration of LHL ------------*/
#include "lh32m0g3x_lhl_config.h"
#include <stdbool.h>

/***************************LH32M0xx LHL驱动库配置结束***************************/


/*******************************以下为用户可用区域*******************************/
/* Global variable declaration------------------------------------------------*/

// 全局通信参数定义
#define MAX_COMM_SIZE          256   // 环形接收缓冲区大小
#define COMM_BUAD_RATE         115200  // 串口波特率
#define IDLE_FRAME_INTERVAL    3     // 空闲帧时间阈值（单位：字节传输时间）

// 全局 ADC 采样参数定义
#define ADC_DATA_SIZE          20    // ADC0 双缓冲区总大小 (前10个为BufferA，后10个为BufferB)

// 共享控制标志与 DMA / ADC 句柄外部声明
extern volatile bool bCommFlag;      // 串口一帧接收完成标志
extern volatile uint32_t adcFlag;    // ADC DMA 中断状态 (1: BufferA 半满, 2: BufferB 全满)
extern DMA_HandleTypeDef hDMA0;      // DMA0: 串口接收搬运，链式触发 DMA1
extern DMA_HandleTypeDef hDMA1;      // DMA1: Scatter-Gather 写入 BTIM1 寄存器
extern DMA_HandleTypeDef hDMA2;      // DMA2: ADC0 采样数据直接搬运通道
extern ADC_InitTypeDef ADC_InitStructure; // ADC0 配置参数结构体 (便于主循环换算电压)

#endif /* __LH32M0XX_LHL_H */

/*********************************End of File**********************************/
