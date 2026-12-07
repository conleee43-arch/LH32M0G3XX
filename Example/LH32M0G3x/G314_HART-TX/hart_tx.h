/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Define to prevent recursive inclusion -------------------------------------*/
#ifndef __HART_TX_H
#define __HART_TX_H

#ifdef __cplusplus
extern "C" {
#endif

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"

/* Exported define -----------------------------------------------------------*/
/* HART 物理接口引脚定义 (pGPIO0, 与 LHE2700 连接，已按原理图核对) */
#define HART_PORT                   pGPIO0
#define HART_CD_PIN                 GPIO_PIN_0  /* P0.0: LHE2700 pin6 CD 输出，无载波低、有载波高 */
#define HART_RXD_PIN                GPIO_PIN_1  /* P0.1: UART0 SIN0 复用输入，modem 解调输出 */
#define HART_TXD_PIN                GPIO_PIN_2  /* P0.2: UART0 SOUT0 复用输出，空闲高电平 */
#define HART_RTS_PIN                GPIO_PIN_3  /* P0.3: 推挽输出，低=发送(开调制器)，高=接收(高阻态) */

/* UART0 参数定义 (APB2 / PCLK2 = 2MHz) */
#define HART_TX_UART                pUART0
#define HART_TX_BAUDRATE            (1200U)
#define HART_TX_MAX_BUF_LEN         (64U)

/* 物理层联调默认发包参数：周期 1000ms 发送 1 组 {0x55, 0xAA} */
#define HART_TX_TEST_REPEAT_COUNT   (1U)
#define HART_TX_PERIOD_MS           (1000U)

/* LHE2700 Table 2 时序裕量参数 (1200bps 下 1 bit time ≈ 833.33us) */
#define HART_CD_QUIET_US            (5000U)     /* >= 6 bit time: 对应 t5 <= 6 bit time，载波消失判空闲 */
#define HART_RTS_LEAD_US            (1000U)     /* >= 1 bit time: 对应 t1 <= 1 bit time，RTS 拉低后等待载波建立 */
#define HART_RTS_TRAIL_US           (2000U)     /* >= 2 bit time: 对应 t2/t3 <= 1 bit time + 1 倍裕量 */
#define HART_RX_GUARD_US            (9000U)     /* >= 10 bit time: 对应 t6 <= 10 bit time，切回接收后 CD 稳定 */

/* Exported typedef ----------------------------------------------------------*/
typedef enum
{
    HART_TX_STATE_IDLE = 0U,
    HART_TX_STATE_WAIT_CD_IDLE,
    HART_TX_STATE_RTS_LEAD,
    HART_TX_STATE_SENDING,
    HART_TX_STATE_WAIT_TEMT,
    HART_TX_STATE_RTS_TRAIL,
    HART_TX_STATE_RX_GUARD
} hart_tx_state_t;

/* Exported functions --------------------------------------------------------*/
LHL_StatusTypeDef hart_tx_init(void);
LHL_StatusTypeDef hart_tx_send(const uint8_t *buf, uint16_t len);
LHL_StatusTypeDef hart_tx_send_test_pattern(uint8_t repeat_count);
void hart_tx_poll(void);
bool hart_tx_is_busy(void);
hart_tx_state_t hart_tx_get_state(void);
bool hart_tx_is_cd_active(void);

/* 中断回调入口 (由 lh32m0xx_it.c 调用) */
void hart_tx_uart0_irq_handler(void);
void hart_tx_btim0_irq_handler(void);

/* 接收侧预留空接口 (本阶段不实现 HART 接收与协议解析) */
void hart_rx_init_stub(void);
void hart_rx_poll_stub(void);
void hart_rx_on_byte_stub(uint8_t byte);

#ifdef __cplusplus
}
#endif

#endif /* __HART_TX_H */

/*********************************End of File**********************************/
