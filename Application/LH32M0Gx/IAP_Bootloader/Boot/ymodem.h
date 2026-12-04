/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include <stdint.h>

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __YMODEM_H
#define __YMODEM_H

/* Exported types ------------------------------------------------------------*/

/**
  * @brief  Comm status structures definition
  */
typedef enum
{
  YMODEM_COMM_OK       = 0x00,
  YMODEM_COMM_ERROR    = 0x01,
  YMODEM_COMM_ABORT    = 0x02,
  YMODEM_COMM_TIMEOUT  = 0x03,
  YMODEM_COMM_DATA     = 0x04,
  YMODEM_COMM_LIMIT    = 0x05
} YMODEM_COMM_StatusTypeDef;
/**
  * @}
  */

/* Exported constants --------------------------------------------------------*/
/* Packet structure defines */
#define YMODEM_PACKET_HEADER_SIZE      ((uint32_t)3)
#define YMODEM_PACKET_DATA_INDEX       ((uint32_t)4)
#define YMODEM_PACKET_START_INDEX      ((uint32_t)1)
#define YMODEM_PACKET_NUMBER_INDEX     ((uint32_t)2)
#define YMODEM_PACKET_CNUMBER_INDEX    ((uint32_t)3)
#define YMODEM_PACKET_TRAILER_SIZE     ((uint32_t)2)
#define YMODEM_PACKET_OVERHEAD_SIZE    (YMODEM_PACKET_HEADER_SIZE + YMODEM_PACKET_TRAILER_SIZE - 1)
#define YMODEM_PACKET_SIZE             ((uint32_t)128)
#define YMODEM_PACKET_1K_SIZE          ((uint32_t)1024)

/* /-------- Packet in IAP memory ------------------------------------------\
 * | 0      |  1    |  2     |  3   |  4      | ... | n+4     | n+5  | n+6  | 
 * |------------------------------------------------------------------------|
 * | unused | start | number | !num | data[0] | ... | data[n] | crc0 | crc1 |
 * \------------------------------------------------------------------------/
 * the first byte is left unused for memory alignment reasons                 */

#define YMODEM_FILE_NAME_LENGTH        ((uint32_t)64)
#define YMODEM_FILE_SIZE_LENGTH        ((uint32_t)16)

#define YMODEM_SOH                     ((uint8_t)0x01)  /* start of 128-byte data packet */
#define YMODEM_STX                     ((uint8_t)0x02)  /* start of 1024-byte data packet */
#define YMODEM_EOT                     ((uint8_t)0x04)  /* end of transmission */
#define YMODEM_ACK                     ((uint8_t)0x06)  /* acknowledge */
#define YMODEM_NAK                     ((uint8_t)0x15)  /* negative acknowledge */
#define YMODEM_CA                      ((uint8_t)0x18)  /* two of these in succession aborts transfer */
#define YMODEM_CRC16                   ((uint8_t)0x43)  /* 'C' == 0x43, request 16-bit CRC */
#define YMODEM_NEGATIVE_BYTE           ((uint8_t)0xFF)

#define YMODEM_ABORT1                  ((uint8_t)0x41)  /* 'A' == 0x41, abort by user */
#define YMODEM_ABORT2                  ((uint8_t)0x61)  /* 'a' == 0x61, abort by user */

#define YMODEM_NAK_TIMEOUT             ((uint32_t)0x200000)
#define YMODEM_DOWNLOAD_TIMEOUT        ((uint32_t)1000000)
#define YMODEM_MAX_ERRORS              ((uint32_t)5)

/* Exported functions ------------------------------------------------------- */
YMODEM_COMM_StatusTypeDef YModem_Transmit(uint8_t *p_buf, const uint8_t *p_file_name, uint32_t file_size);
YMODEM_COMM_StatusTypeDef YModem_Receive(uint32_t *p_size);

#endif  /* __YMODEM_H */

/*********************************End of File**********************************/
