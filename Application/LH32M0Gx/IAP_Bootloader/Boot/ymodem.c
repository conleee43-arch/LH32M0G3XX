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
#define IS_CAP_LETTER(c)    (((c) >= 'A') && ((c) <= 'F'))
#define IS_LC_LETTER(c)     (((c) >= 'a') && ((c) <= 'f'))
#define IS_09(c)            (((c) >= '0') && ((c) <= '9'))
#define ISVALIDHEX(c)       (IS_CAP_LETTER(c) || IS_LC_LETTER(c) || IS_09(c))
#define ISVALIDDEC(c)       IS_09(c)
#define CONVERTDEC(c)       (c - '0')
#define CONVERTHEX_ALPHA(c) (IS_CAP_LETTER(c) ? ((c) - 'A'+10) : ((c) - 'a'+10))
#define CONVERTHEX(c)       (IS_09(c) ? ((c) - '0') : CONVERTHEX_ALPHA(c))

/* Private variables ---------------------------------------------------------*/
/* @note ATTENTION - please keep this variable 32bit aligned */
static uint8_t PacketData[YMODEM_PACKET_1K_SIZE + YMODEM_PACKET_DATA_INDEX + YMODEM_PACKET_TRAILER_SIZE] __ALIGN(32);
static uint8_t sFileName[YMODEM_FILE_NAME_LENGTH];

/* Private prototypes --------------------------------------------------------*/
static void PrepareIntialPacket(uint8_t *p_data, const uint8_t *p_file_name, uint32_t length);
static void PreparePacket(uint8_t *p_source, uint8_t *p_packet, uint8_t pkt_nr, uint32_t size_blk);
static LHL_StatusTypeDef ReceivePacket(uint8_t *p_data, uint32_t *p_length, uint32_t timeout);
void Integer2String(uint8_t *p_str, uint32_t intnum);
uint32_t String2Integer(uint8_t *p_inputstr, uint32_t *p_intnum);

/* Private functions ---------------------------------------------------------*/
/**
  * @brief  Receive a packet from sender
  * @param  data
  * @param  length
  *     0: end of transmission
  *     2: abort by sender
  *    >0: packet length
  * @param  timeout
  * @retval LHL_OK: normally return;LHL_BUSY: abort by user
  */
static LHL_StatusTypeDef ReceivePacket(uint8_t *p_data, uint32_t *p_length, uint32_t timeout)
{
  uint32_t crc;
  uint32_t packet_size = 0;
  LHL_StatusTypeDef status;
  uint8_t char1;

  *p_length = 0;
  status = LHL_UART_Receive(pUART0, &char1, 1, timeout);

  if (status == LHL_OK)
  {
    switch (char1)
    {
      case YMODEM_SOH:
        packet_size = YMODEM_PACKET_SIZE;
        break;
      case YMODEM_STX:
        packet_size = YMODEM_PACKET_1K_SIZE;
        break;
      case YMODEM_EOT:
        break;
      case YMODEM_CA:
        if ((LHL_UART_Receive(pUART0, &char1, 1, timeout) == LHL_OK) && (char1 == YMODEM_CA))
        {
          packet_size = 2;
        }
        else
        {
          status = LHL_ERROR;
        }
        break;
      case YMODEM_ABORT1:
      case YMODEM_ABORT2:
        status = LHL_BUSY;
        break;
      default:
        status = LHL_ERROR;
        break;
    }
    *p_data = char1;

    if (packet_size >= YMODEM_PACKET_SIZE )
    {
      status = LHL_UART_Receive(pUART0, &p_data[YMODEM_PACKET_NUMBER_INDEX], (uint16_t)packet_size + YMODEM_PACKET_OVERHEAD_SIZE, timeout);

      /* Simple packet sanity check */
      if (status == LHL_OK )
      {
        if (p_data[YMODEM_PACKET_NUMBER_INDEX] != ((p_data[YMODEM_PACKET_CNUMBER_INDEX]) ^ YMODEM_NEGATIVE_BYTE))
        {
          packet_size = 0;
          status = LHL_ERROR;
        }
        else
        {
          /* Check packet CRC */
          crc = (uint32_t)(p_data[ packet_size + YMODEM_PACKET_DATA_INDEX ] << 8);
          crc += p_data[ packet_size + YMODEM_PACKET_DATA_INDEX + 1 ];
          if (LHL_CRC16_Calculate(&p_data[YMODEM_PACKET_DATA_INDEX], (uint16_t)packet_size) != crc )
          {
            packet_size = 0;
            status = LHL_ERROR;
          }
        }
      }
      else
      {
        packet_size = 0;
      }
    }
  }
  *p_length = packet_size;
  return status;
}

/**
  * @brief  Prepare the first block
  * @param  p_data:  output buffer
  * @param  p_file_name: name of the file to be sent
  * @param  length: length of the file to be sent in bytes
  * @retval None
  */
static void PrepareIntialPacket(uint8_t *p_data, const uint8_t *p_file_name, uint32_t length)
{
    uint32_t i, j = 0;
    uint8_t astring[10];

    /* first 3 bytes are constant */
    p_data[YMODEM_PACKET_START_INDEX] = YMODEM_SOH;
    p_data[YMODEM_PACKET_NUMBER_INDEX] = 0x00;
    p_data[YMODEM_PACKET_CNUMBER_INDEX] = 0xff;

    /* Filename written */
    for (i = 0; (p_file_name[i] != '\0') && (i < YMODEM_FILE_NAME_LENGTH); i++)
    {
    p_data[i + YMODEM_PACKET_DATA_INDEX] = p_file_name[i];
    }

    p_data[i + YMODEM_PACKET_DATA_INDEX] = 0x00;

    /* file size written */
    Integer2String(astring, length);

    i = i + YMODEM_PACKET_DATA_INDEX + 1;
    while (astring[j] != '\0')
    {
    p_data[i++] = astring[j++];
    }

    /* padding with zeros */
    for (j = i; j < YMODEM_PACKET_SIZE + YMODEM_PACKET_DATA_INDEX; j++)
    {
    p_data[j] = 0;
    }
}

/**
  * @brief  Prepare the data packet
  * @param  p_source: pointer to the data to be sent
  * @param  p_packet: pointer to the output buffer
  * @param  pkt_nr: number of the packet
  * @param  size_blk: length of the block to be sent in bytes
  * @retval None
  */
static void PreparePacket(uint8_t *p_source, uint8_t *p_packet, uint8_t pkt_nr, uint32_t size_blk)
{
  uint8_t *p_record;
  uint32_t i, size, packet_size;

  /* Make first three packet */
  packet_size = size_blk >= YMODEM_PACKET_1K_SIZE ? YMODEM_PACKET_1K_SIZE : YMODEM_PACKET_SIZE;
  size = size_blk < packet_size ? size_blk : packet_size;
  if (packet_size == YMODEM_PACKET_1K_SIZE)
  {
    p_packet[YMODEM_PACKET_START_INDEX] = YMODEM_STX;
  }
  else
  {
    p_packet[YMODEM_PACKET_START_INDEX] = YMODEM_SOH;
  }
  p_packet[YMODEM_PACKET_NUMBER_INDEX] = pkt_nr;
  p_packet[YMODEM_PACKET_CNUMBER_INDEX] = (~pkt_nr);
  p_record = p_source;

  /* Filename packet has valid data */
  for (i = YMODEM_PACKET_DATA_INDEX; i < size + YMODEM_PACKET_DATA_INDEX;i++)
  {
    p_packet[i] = *p_record++;
  }
  if ( size  <= packet_size)
  {
    for (i = size + YMODEM_PACKET_DATA_INDEX; i < packet_size + YMODEM_PACKET_DATA_INDEX; i++)
    {
      p_packet[i] = 0x1A; /* EOF (0x1A) or 0x00 */
    }
  }
}


/* Public functions ---------------------------------------------------------*/
/**
  * @brief  Receive a file using the ymodem protocol with CRC16.
  * @param  p_size The size of the file.
  * @retval COM_StatusTypeDef result of reception/programming
  */
YMODEM_COMM_StatusTypeDef YModem_Receive(uint32_t *p_size)
{
  uint32_t i, packet_length, session_done = 0, file_done, errors = 0, session_begin = 0;
  uint32_t flashdestination, ramsource, filesize;
  uint8_t *file_ptr;
  uint8_t file_size[YMODEM_FILE_SIZE_LENGTH], tmp, packets_received;
  YMODEM_COMM_StatusTypeDef result = YMODEM_COMM_OK;

  /* Initialize flashdestination variable */
  flashdestination = IAP_APP_START_ADDRESS;

  while ((session_done == 0) && (result == YMODEM_COMM_OK))
  {
    packets_received = 0;
    file_done = 0;
    while ((file_done == 0) && (result == YMODEM_COMM_OK))
    {
      switch (ReceivePacket(PacketData, &packet_length, YMODEM_DOWNLOAD_TIMEOUT))
      {
        case LHL_OK:
          errors = 0;
          switch (packet_length)
          {
            case 2:
              /* Abort by sender */
              LHL_UART_SendData(pUART0, YMODEM_ACK);
              result = YMODEM_COMM_ABORT;
              break;
            case 0:
              /* End of transmission */
              LHL_UART_SendData(pUART0, YMODEM_ACK);
              file_done = 1;
              break;
            default:
              /* Normal packet */
              if (PacketData[YMODEM_PACKET_NUMBER_INDEX] != packets_received)
              {
                LHL_UART_SendData(pUART0, YMODEM_NAK);
              }
              else
              {
                if (packets_received == 0)
                {
                  /* File name packet */
                  if (PacketData[YMODEM_PACKET_DATA_INDEX] != 0)
                  {
                    /* File name extraction */
                    i = 0;
                    file_ptr = PacketData + YMODEM_PACKET_DATA_INDEX;
                    while ( (*file_ptr != 0) && (i < YMODEM_FILE_NAME_LENGTH))
                    {
                      sFileName[i++] = *file_ptr++;
                    }

                    /* File size extraction */
                    sFileName[i++] = '\0';
                    i = 0;
                    file_ptr ++;
                    while ( (*file_ptr != ' ') && (i < YMODEM_FILE_SIZE_LENGTH))
                    {
                      file_size[i++] = *file_ptr++;
                    }
                    file_size[i++] = '\0';
                    String2Integer(file_size, &filesize);

                    /* Test the size of the image to be sent */
                    /* Image size is greater than Flash size */
                    if (*p_size > (IAP_APP_SIZE + 1))
                    {
                      /* End session */
                      tmp = YMODEM_CA;
                      LHL_UART_Transmit(pUART0, &tmp, 1, YMODEM_NAK_TIMEOUT);
                      LHL_UART_Transmit(pUART0, &tmp, 1, YMODEM_NAK_TIMEOUT);
                      result = YMODEM_COMM_LIMIT;
                    }
                    /* erase user application area */
                    LHL_FLASH_Erase(LHL_FLASH_GetPage(IAP_APP_START_ADDRESS), LHL_FLASH_GetPage(IAP_APP_START_ADDRESS+IAP_APP_SIZE-1), LHL_LNG_TIMEOUT);
                    *p_size = filesize;

                    LHL_UART_SendData(pUART0, YMODEM_ACK);
                    LHL_UART_SendData(pUART0, YMODEM_CRC16);
                  }
                  /* File header packet is empty, end session */
                  else
                  {
                    LHL_UART_SendData(pUART0, YMODEM_ACK);
                    file_done = 1;
                    session_done = 1;
                    break;
                  }
                }
                else /* Data packet */
                {
                  ramsource = (uint32_t) & PacketData[YMODEM_PACKET_DATA_INDEX];

                  /* Write received data in Flash */
                  if (LHL_FLASH_Program(flashdestination, (uint32_t*) ramsource, (uint16_t)packet_length/4, LHL_LNG_TIMEOUT) == LHL_OK)                   
                  {
                    flashdestination += packet_length;
                    LHL_UART_SendData(pUART0, YMODEM_ACK);
                  }
                  else /* An error occurred while writing to Flash memory */
                  {
                    /* End session */
                    LHL_UART_SendData(pUART0, YMODEM_CA);
                    LHL_UART_SendData(pUART0, YMODEM_CA);
                    result = YMODEM_COMM_DATA;
                  }
                }
                packets_received ++;
                session_begin = 1;
              }
              break;
          }
          break;
        case LHL_BUSY: /* Abort actually */
            LHL_UART_SendData(pUART0, YMODEM_CA);
            LHL_UART_SendData(pUART0, YMODEM_CA);
          result = YMODEM_COMM_ABORT;
          break;
        case LHL_TIMEOUT:
        case LHL_ERROR:
          if (session_begin > 0)
          {
            errors ++;
          }
          if (errors > YMODEM_MAX_ERRORS)
          {
            /* Abort communication */
            LHL_UART_SendData(pUART0, YMODEM_CA);
            LHL_UART_SendData(pUART0, YMODEM_CA);
          }
          else
          {
            LHL_UART_SendData(pUART0, YMODEM_CRC16);
            LHL_UART_SendData(pUART0, YMODEM_CRC16); /* Ask for a packet */
          }
          break;
      }
    }
  }
  return result;
}

/**
  * @brief  通过YMODEM协议发送一个文件
  * @param  p_buf: 首地址
  * @param  p_file_name: 文件名
  * @param  file_size: 内容大小
  * @retval YMODEM_COMM_StatusTypeDef
  */
YMODEM_COMM_StatusTypeDef YModem_Transmit(uint8_t *p_buf, const uint8_t *p_file_name, uint32_t file_size)
{
  uint32_t errors = 0, ack_recpt = 0, size = 0, pkt_size;
  uint8_t *p_buf_int;
  YMODEM_COMM_StatusTypeDef result = YMODEM_COMM_OK;
  uint8_t blk_number = 1;
  uint8_t a_rx_ctrl[2];
  uint8_t i;   
  uint32_t temp_crc;

  /* Prepare first block - header */
  PrepareIntialPacket(PacketData, p_file_name, file_size);

  while (( !ack_recpt ) && ( result == YMODEM_COMM_OK ))
  {
    /* Send Packet */
    LHL_UART_Transmit(pUART0, &PacketData[YMODEM_PACKET_START_INDEX], YMODEM_PACKET_SIZE + YMODEM_PACKET_HEADER_SIZE, YMODEM_NAK_TIMEOUT);

    /* Send CRC or Check Sum based on CRC16_F */  
    temp_crc = LHL_CRC16_Calculate(&PacketData[YMODEM_PACKET_DATA_INDEX], YMODEM_PACKET_SIZE);
    LHL_UART_SendData(pUART0, (uint8_t)(temp_crc >> 8));
    LHL_UART_SendData(pUART0, (uint8_t)temp_crc);

    /* Wait for Ack and 'C' */
    if (LHL_UART_Receive(pUART0, &a_rx_ctrl[0], 1, YMODEM_NAK_TIMEOUT) == LHL_OK)
    {
      if (a_rx_ctrl[0] == YMODEM_ACK)
      {
        ack_recpt = 1;
      }
      else if (a_rx_ctrl[0] == YMODEM_CA)
      {
        if (LHL_UART_Receive(pUART0, &a_rx_ctrl[0], 1, YMODEM_NAK_TIMEOUT) == LHL_OK)
        {
            if (a_rx_ctrl[0] == YMODEM_CA)
            {
                LHL_Delay_uS( 2000 );
                /* 连续两个CA，强制终止会话，不回复，直接退出 */
                result = YMODEM_COMM_ABORT;
          }
        }
      }
    }
    else
    {
      errors++;
    }
    if (errors >= YMODEM_MAX_ERRORS)
    {
      result = YMODEM_COMM_ERROR;
    }
  }

  p_buf_int = p_buf;
  size = file_size;

  /* Here 1024 bytes length is used to send the packets */
  while ((size) && (result == YMODEM_COMM_OK ))
  {
    /* Prepare next packet */
    PreparePacket(p_buf_int, PacketData, blk_number, size);
    ack_recpt = 0;
    a_rx_ctrl[0] = 0;
    errors = 0;

    /* Resend packet if NAK for few times else end of communication */
    while (( !ack_recpt ) && ( result == YMODEM_COMM_OK ))
    {
      /* Send next packet */
      if (size >= YMODEM_PACKET_1K_SIZE)
      {
        pkt_size = YMODEM_PACKET_1K_SIZE;
      }
      else
      {
        pkt_size = YMODEM_PACKET_SIZE;
      }

      LHL_UART_Transmit(pUART0, &PacketData[YMODEM_PACKET_START_INDEX], (uint16_t)pkt_size + YMODEM_PACKET_HEADER_SIZE, YMODEM_NAK_TIMEOUT);
      
      /* Send CRC or Check Sum based on CRC16_F */    
      temp_crc = LHL_CRC16_Calculate(&PacketData[YMODEM_PACKET_DATA_INDEX], (uint16_t)pkt_size);
      LHL_UART_SendData(pUART0, (uint8_t)(temp_crc >> 8));
      LHL_UART_SendData(pUART0, (uint8_t)temp_crc);
      
      /* Wait for Ack */
      if ((LHL_UART_Receive(pUART0, &a_rx_ctrl[0], 1, YMODEM_NAK_TIMEOUT) == LHL_OK) && (a_rx_ctrl[0] == YMODEM_ACK))
      {
        ack_recpt = 1;
        if (size > pkt_size)
        {
          p_buf_int += pkt_size;
          size -= pkt_size;
          if (blk_number == (IAP_APP_SIZE / YMODEM_PACKET_1K_SIZE))
          {
            result = YMODEM_COMM_LIMIT; /* boundary error */
          }
          else
          {
            blk_number++;
          }
        }
        else
        {
          p_buf_int += pkt_size;
          size = 0;
        }
      }
      else
      {
        errors++;
      }

      /* Resend packet if NAK  for a count of 10 else end of communication */
      if (errors >= YMODEM_MAX_ERRORS)
      {
        result = YMODEM_COMM_ERROR;
      }
    }
  }

  /* Sending End Of Transmission char */
  ack_recpt = 0;
  a_rx_ctrl[0] = 0x00;
  errors = 0;
  while (( !ack_recpt ) && ( result == YMODEM_COMM_OK ))
  {
    LHL_UART_SendData(pUART0, YMODEM_EOT);

    /* Wait for Ack */
    if (LHL_UART_Receive(pUART0, &a_rx_ctrl[0], 1, YMODEM_NAK_TIMEOUT) == LHL_OK)
    {
      if (a_rx_ctrl[0] == YMODEM_ACK)
      {
        ack_recpt = 1;
      }
      else if (a_rx_ctrl[0] == YMODEM_CA)
      {
        if (LHL_UART_Receive(pUART0, &a_rx_ctrl[0], 1, YMODEM_NAK_TIMEOUT) == LHL_OK)
        {
            if (a_rx_ctrl[0] == YMODEM_CA)
            {
                LHL_Delay_uS( 2000 );
                /* 连续两个CA，强制终止会话，不回复，直接退出 */
                result = YMODEM_COMM_ABORT;
          }
        }
      }
    }
    else
    {
      errors++;
    }

    if (errors >=  YMODEM_MAX_ERRORS)
    {
      result = YMODEM_COMM_ERROR;
    }
  }

  /* Empty packet sent - some terminal emulators need this to close session */
  if ( result == YMODEM_COMM_OK )
  {
    /* Preparing an empty packet */
    PacketData[YMODEM_PACKET_START_INDEX] = YMODEM_SOH;
    PacketData[YMODEM_PACKET_NUMBER_INDEX] = 0;
    PacketData[YMODEM_PACKET_CNUMBER_INDEX] = 0xFF;
    for (i = YMODEM_PACKET_DATA_INDEX; i < (YMODEM_PACKET_SIZE + YMODEM_PACKET_DATA_INDEX); i++)
    {
      PacketData [i] = 0x00;
    }

    /* Send Packet */
    LHL_UART_Transmit(pUART0, &PacketData[YMODEM_PACKET_START_INDEX], YMODEM_PACKET_SIZE + YMODEM_PACKET_HEADER_SIZE, YMODEM_NAK_TIMEOUT);

    /* Send CRC or Check Sum based on CRC16_F */  
    temp_crc = LHL_CRC16_Calculate(&PacketData[YMODEM_PACKET_DATA_INDEX], YMODEM_PACKET_SIZE);
      LHL_UART_SendData(pUART0, (uint8_t)(temp_crc >> 8));
      LHL_UART_SendData(pUART0, (uint8_t)temp_crc);


    /* Wait for Ack and 'C' */
    if (LHL_UART_Receive(pUART0, &a_rx_ctrl[0], 1, YMODEM_NAK_TIMEOUT) == LHL_OK)
    {
      if (a_rx_ctrl[0] == YMODEM_CA)
      {
          LHL_Delay_uS( 2000 );
          result = YMODEM_COMM_ABORT;
      }
    }
  }

  return result; /* file transmitted successfully */
}

/**
  * @brief  Convert an Integer to a string
  * @param  p_str: The string output pointer
  * @param  intnum: The integer to be converted
  * @retval None
  */
void Integer2String(uint8_t *p_str, uint32_t intnum)
{
    uint32_t i, divider = 1000000000, pos = 0, status = 0;

    for (i = 0; i < 10; i++)
    {
        p_str[pos++] = (uint8_t)(intnum / divider) + 48;

        intnum = intnum % divider;
        divider /= 10;
        if ((p_str[pos-1] == '0') & (status == 0))
        {
            pos = 0;
        }
        else
        {
            status++;
        }
    }
}

/**
  * @brief  Convert a string to an integer
  * @param  p_inputstr: The string to be converted
  * @param  p_intnum: The integer value
  * @retval 1: Correct; 0: Error
  */
uint32_t String2Integer(uint8_t *p_inputstr, uint32_t *p_intnum)
{
    uint32_t i = 0, res = 0;
    uint32_t val = 0;

    if ((p_inputstr[0] == '0') && ((p_inputstr[1] == 'x') || (p_inputstr[1] == 'X')))
    {
        i = 2;
        while ( ( i < 11 ) && ( p_inputstr[i] != '\0' ) )
        {
            if (ISVALIDHEX(p_inputstr[i]))
            {
                val = (val << 4) + CONVERTHEX(p_inputstr[i]);
            }
            else
            {
                /* Return 0, Invalid input */
                res = 0;
                break;
            }
            i++;
        }

        /* valid result */
        if (p_inputstr[i] == '\0')
        {
            *p_intnum = val;
            res = 1;
        }
        }
        else /* max 10-digit decimal input */
        {
            while ( ( i < 11 ) && ( res != 1 ) )
            {
                if (p_inputstr[i] == '\0')
                {
                    *p_intnum = val;
                    /* return 1 */
                    res = 1;
                }
                else if (((p_inputstr[i] == 'k') || (p_inputstr[i] == 'K')) && (i > 0))
                {
                    val = val << 10;
                    *p_intnum = val;
                    res = 1;
                }
                else if (((p_inputstr[i] == 'm') || (p_inputstr[i] == 'M')) && (i > 0))
                {
                    val = val << 20;
                    *p_intnum = val;
                    res = 1;
                }
                else if (ISVALIDDEC(p_inputstr[i]))
                {
                    val = val * 10 + CONVERTDEC(p_inputstr[i]);
                }
                else
                {
                    /* return 0, Invalid input */
                    res = 0;
                    break;
                }
                i++;
            }
        }
    return res;
}

/*********************************End of File**********************************/
