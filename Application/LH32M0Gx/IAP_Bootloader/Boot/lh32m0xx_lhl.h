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

#define LHL_UART_PRINTF pUART0          /* !!! 启用此定义则调用lhl.c的printf实现 */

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

/***************************LH32M0xx LHL驱动库配置结束***************************/


/*******************************以下为用户可用区域*******************************/
/* Global variable declaration------------------------------------------------*/
#include "ymodem.h"                                                 

#define IAP_BOOT_START_ADDRESS  (0x08000000U)                           /* Bootloader起始地址，默认为芯片Flash首地址 */
#define IAP_BOOT_SIZE           (0x4000U)                               /* Bootloader程序大小，默认为16kB */
#define IAP_APP_START_ADDRESS   (IAP_BOOT_START_ADDRESS + IAP_BOOT_SIZE)/* App程序起始地址 */
#define IAP_APP_SIZE            (0x10000U)                              /* App程序大小，默认为64kB */
#define IAP_FLAG_ADDRESS        (0x20001FF8U)                           /* IAP升级请求标志位，默认放置在SRAM末地址2字节 */
#define IAP_VALID_FLAG          (0x5A5A5A5AA5A5A5A5ULL)                 /* IAP升级有效标志 */






#endif

/*********************************End of File**********************************/
