/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "hart_tx.h"

/* Private variables ---------------------------------------------------------*/
static uint8_t s_tx_buf[HART_TX_MAX_BUF_LEN];
static volatile uint16_t s_tx_len = 0U;
static volatile uint16_t s_tx_idx = 0U;
static volatile hart_tx_state_t s_state = HART_TX_STATE_IDLE;
static volatile bool s_btim0_expired = false;
static bool s_cd_quiet_timing = false;

/* Private function prototypes -----------------------------------------------*/
static void hart_btim0_stop_and_clear(void);
static void hart_btim0_start_us(uint32_t delay_us);

/* Private functions ---------------------------------------------------------*/
/* 停止 BTIMER_0 并清除溢出标志 (禁止传入 BTIMER 级联枚举，规避 SDK %= Bug) */
static void hart_btim0_stop_and_clear(void)
{
    LHL_BTIM_Stop(BTIMER_0);
    LHL_BTIM_ClearPending(BTIMER_0);
    s_btim0_expired = false;
}

/* 使用 BTIMER_0 (HCLK = 2MHz) 启动一次微秒级超时定时 */
static void hart_btim0_start_us(uint32_t delay_us)
{
    uint32_t hclk = LHL_RCC_GetHCLKFreq();
    uint32_t ticks_per_us = hclk / 1000000UL;
    uint32_t ticks;
    uint16_t period;

    if (ticks_per_us == 0UL)
    {
        ticks_per_us = 1UL;
    }

    ticks = ticks_per_us * delay_us;
    if (ticks == 0UL)
    {
        ticks = 1UL;
    }
    else if (ticks > 65536UL)
    {
        ticks = 65536UL;
    }
    else
    {
        /* 合法 16-bit 计数范围 */
    }

    period = (uint16_t)(ticks - 1UL);
    hart_btim0_stop_and_clear();
    LHL_BTIM_Start(BTIMER_0, period, 0U);
}

/* Exported functions --------------------------------------------------------*/
/**
  * @brief  初始化 HART 物理层发送接口 (GPIO + UART0 1200bps 8O1 + BTIMER_0)
  * @retval LHL_OK 成功，其他值表示初始化失败
  */
LHL_StatusTypeDef hart_tx_init(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    UART_InitTypeDef UART_InitStructure;
    BTIM_Base_InitTypeDef BTIM_InitStructure;
    LHL_StatusTypeDef status;

    /* 1. 配置 HART 引脚：先预置推挽输出锁存器防毛刺，再切换模式 */
    /* P0.3 (HART_RTS): 空闲拉高进入接收态，LHE2700 HART_OUT 呈高阻 (~77kOhm) */
    LHL_GPIO_SetPins(HART_PORT, HART_RTS_PIN);
    GPIO_InitStructure.Pin            = HART_RTS_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(HART_PORT, &GPIO_InitStructure);
    LHL_GPIO_SetPins(HART_PORT, HART_RTS_PIN);

    /* P0.0 (HART_CD): LHE2700 载波检测输出，输入 + 施密特触发器 */
    GPIO_InitStructure.Pin            = HART_CD_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate      = GPIOx_AF_GPIO;
    LHL_GPIO_Init(HART_PORT, &GPIO_InitStructure);

    /* P0.1 (HART_RXD): 复用为 UART0 SIN0 输入 (本阶段仅配置物理口线，不开接收中断逻辑) */
    GPIO_InitStructure.Pin            = HART_RXD_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_INPUT;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate      = GPIO0_1_AF_SIN0;
    LHL_GPIO_Init(HART_PORT, &GPIO_InitStructure);

    /* P0.2 (HART_TXD): 复用为 UART0 SOUT0 输出，空闲高电平 */
    LHL_GPIO_SetPins(HART_PORT, HART_TXD_PIN);
    GPIO_InitStructure.Pin            = HART_TXD_PIN;
    GPIO_InitStructure.Mode           = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current        = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull           = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate      = GPIO0_2_AF_SOUT0;
    LHL_GPIO_Init(HART_PORT, &GPIO_InitStructure);

    /* 2. 配置 UART0 为 1200bps, 8 数据位, 奇校验, 1 停止位 (8O1)
     *    波特率分频核算 (公式见 lh32m0g3x_uart.c，UART0 挂载于 APB2 / PCLK2):
     *      PCLK2 = 2,000,000 Hz, freq / 16 = 125,000 Hz
     *      divider   = (2,000,000 / 16) / 1200 = 104
     *      remainder = (2,000,000 / 16) % 1200 = 200
     *      DLF       = ((200 * 16) + (1200 / 2)) / 1200 = 3800 / 1200 = 3
     *      实际波特率 = 2,000,000 / (16 * (104 + 3/16)) = 1199.76 bps (误差 -0.02%)
     */
    UART_InitStructure.UART_BaudRate             = HART_TX_BAUDRATE;
    UART_InitStructure.UART_WordLength           = UART_WordLength_8b;
    UART_InitStructure.UART_StopBits             = UART_StopBits_1;
    UART_InitStructure.UART_Parity               = UART_Parity_Odd;
    UART_InitStructure.USART_HardwareFlowControl = 0U;
    status = LHL_UART_Init(HART_TX_UART, &UART_InitStructure);
    if (status != LHL_OK)
    {
        return status;
    }

    /* 关闭全部 UART0 中断，并用安全读操作清空接收缓冲 (禁用未实现的 LHL_UART_FlushData) */
    LHL_UART_ITConfig(HART_TX_UART,
                      UART_IT_ERBFI | UART_IT_ETBEI | UART_IT_ELSI | UART_IT_EDSSI,
                      DISABLE);
    while ((HART_TX_UART->LSR & UART_FLAG_DR) != 0U)
    {
        (void)LHL_UART_ReadData(HART_TX_UART);
    }

    /* 配置 UART0 NVIC 中断优先级高于 SysTick 与 TIM5，保证连续喂数无字节间隙 */
    NVIC_SetPriority(UART0_IRQn, 1U);
    NVIC_EnableIRQ(UART0_IRQn);

    /* 3. 配置 BTIMER_0 为 16-bit 独立定时模式，用于 RTS/CD 时序裕量计时 */
    BTIM_InitStructure.MDIS         = ENABLE;
    BTIM_InitStructure.FreezingMode = DISABLE;
    BTIM_InitStructure.ChainedMode  = DISABLE;
    LHL_BTIM_Base_Init(pBTIM, &BTIM_InitStructure);

    hart_btim0_stop_and_clear();
    LHL_BTIM_ITConfig(BTIMER_0, ENABLE);
    NVIC_SetPriority(TIM5_IRQn, 2U);
    NVIC_EnableIRQ(TIM5_IRQn);

    s_tx_len = 0U;
    s_tx_idx = 0U;
    s_cd_quiet_timing = false;
    s_state = HART_TX_STATE_IDLE;

    return LHL_OK;
}

/**
  * @brief  启动一次非阻塞 HART 物理层发送 (通用缓冲发送接口)
  * @param  buf 待发送数据缓冲区指针
  * @param  len 待发送字节数 (1 ~ HART_TX_MAX_BUF_LEN)
  * @retval LHL_OK 已接受发送请求; LHL_BUSY 正在发送中; LHL_ERROR 参数非法
  */
LHL_StatusTypeDef hart_tx_send(const uint8_t *buf, uint16_t len)
{
    uint16_t i;

    if ((buf == NULL) || (len == 0U) || (len > HART_TX_MAX_BUF_LEN))
    {
        return LHL_ERROR;
    }

    if (s_state != HART_TX_STATE_IDLE)
    {
        return LHL_BUSY;
    }

    for (i = 0U; i < len; i++)
    {
        s_tx_buf[i] = buf[i];
    }

    s_tx_len = len;
    s_tx_idx = 0U;
    s_cd_quiet_timing = false;
    hart_btim0_stop_and_clear();
    s_state = HART_TX_STATE_WAIT_CD_IDLE;

    return LHL_OK;
}

/**
  * @brief  触发物理层测试序列 {0x55, 0xAA} 发送
  * @param  repeat_count 重复次数 (默认 1 次，2 字节约 18.33ms)
  * @retval LHL_OK / LHL_BUSY / LHL_ERROR
  */
LHL_StatusTypeDef hart_tx_send_test_pattern(uint8_t repeat_count)
{
    uint8_t pattern_buf[HART_TX_MAX_BUF_LEN];
    uint16_t len = 0U;
    uint8_t i;

    if ((repeat_count == 0U) || (((uint16_t)repeat_count * 2U) > HART_TX_MAX_BUF_LEN))
    {
        return LHL_ERROR;
    }

    for (i = 0U; i < repeat_count; i++)
    {
        pattern_buf[len++] = 0x55U;
        pattern_buf[len++] = 0xAAU;
    }

    return hart_tx_send(pattern_buf, len);
}

/**
  * @brief  HART 发送状态机主轮询函数，需在主循环中高频调用
  */
void hart_tx_poll(void)
{
    switch (s_state)
    {
        case HART_TX_STATE_IDLE:
            break;

        case HART_TX_STATE_WAIT_CD_IDLE:
            /* 必须先确认 CD(P0.0) 连续低电平至少 t5(6 bit time)，防止环路载波刚消失误冲突 */
            if (hart_tx_is_cd_active())
            {
                if (s_cd_quiet_timing)
                {
                    hart_btim0_stop_and_clear();
                    s_cd_quiet_timing = false;
                }
            }
            else
            {
                if (!s_cd_quiet_timing)
                {
                    s_cd_quiet_timing = true;
                    hart_btim0_start_us(HART_CD_QUIET_US);
                }
                else if (s_btim0_expired)
                {
                    hart_btim0_stop_and_clear();
                    s_cd_quiet_timing = false;

                    /* 二次复核 CD 仍为低后才拉低 RTS 进入发送态 */
                    if (!hart_tx_is_cd_active())
                    {
                        LHL_GPIO_ResetPins(HART_PORT, HART_RTS_PIN);
                        hart_btim0_start_us(HART_RTS_LEAD_US);
                        s_state = HART_TX_STATE_RTS_LEAD;
                    }
                }
                else
                {
                    /* 等待静默裕量计时完成 */
                }
            }
            break;

        case HART_TX_STATE_RTS_LEAD:
            /* 等待 RTS 下降沿后 >= 1 bit time (t1)，再向 UART0 写入首字节 */
            if (s_btim0_expired)
            {
                hart_btim0_stop_and_clear();

                if (LHL_UART_GetFlag(HART_TX_UART, UART_FLAG_THRE) == SET)
                {
                    s_tx_idx = 1U;
                    if (s_tx_len > 1U)
                    {
                        /* 先切换状态并写首字节，再开 TXE 中断连续喂后续字节 */
                        s_state = HART_TX_STATE_SENDING;
                        LHL_UART_WriteData(HART_TX_UART, s_tx_buf[0]);
                        LHL_UART_ITConfig(HART_TX_UART, UART_IT_ETBEI, ENABLE);
                    }
                    else
                    {
                        s_state = HART_TX_STATE_WAIT_TEMT;
                        LHL_UART_WriteData(HART_TX_UART, s_tx_buf[0]);
                        __LHL_DSB;
                    }
                }
            }
            break;

        case HART_TX_STATE_SENDING:
            /* 由 UART0_IRQHandler 在 UART_IT_TXE 中持续喂数，确保字节间零空隙 */
            break;

        case HART_TX_STATE_WAIT_TEMT:
            /* 必须等移位寄存器彻底空闲 (TEMT=1)，严禁在字节中间或停止位未发完时翻转 RTS */
            if (LHL_UART_GetFlag(HART_TX_UART, UART_FLAG_TEMT) == SET)
            {
                hart_btim0_start_us(HART_RTS_TRAIL_US);
                s_state = HART_TX_STATE_RTS_TRAIL;
            }
            break;

        case HART_TX_STATE_RTS_TRAIL:
            /* 保持 RTS 低电平 >= 2 bit time (t2/t3 <= 1 bit time + 1 倍裕量) 后拉高 */
            if (s_btim0_expired)
            {
                hart_btim0_stop_and_clear();
                LHL_GPIO_SetPins(HART_PORT, HART_RTS_PIN);
                hart_btim0_start_us(HART_RX_GUARD_US);
                s_state = HART_TX_STATE_RX_GUARD;
            }
            break;

        case HART_TX_STATE_RX_GUARD:
            /* 等待 >= 10 bit time (t6)，确保切回接收态后 CD 指示已稳定 */
            if (s_btim0_expired)
            {
                hart_btim0_stop_and_clear();
                s_state = HART_TX_STATE_IDLE;
            }
            break;

        default:
            hart_btim0_stop_and_clear();
            LHL_UART_ITConfig(HART_TX_UART, UART_IT_ETBEI, DISABLE);
            LHL_GPIO_SetPins(HART_PORT, HART_RTS_PIN);
            s_state = HART_TX_STATE_IDLE;
            break;
    }
}

bool hart_tx_is_busy(void)
{
    return (s_state != HART_TX_STATE_IDLE);
}

hart_tx_state_t hart_tx_get_state(void)
{
    return s_state;
}

bool hart_tx_is_cd_active(void)
{
    return (LHL_GPIO_ReadPin(HART_PORT, HART_CD_PIN) == GPIO_PIN_SET);
}

/**
  * @brief  UART0 中断处理入口
  */
void hart_tx_uart0_irq_handler(void)
{
    uint8_t iid = (uint8_t)(LHL_UART_GetITStatus(HART_TX_UART) & UART_IIR_IID_Msk);

    switch (iid)
    {
        case UART_IT_TXE:
            if ((s_state == HART_TX_STATE_SENDING) && (s_tx_idx < s_tx_len))
            {
                LHL_UART_WriteData(HART_TX_UART, s_tx_buf[s_tx_idx]);
                s_tx_idx++;
                if (s_tx_idx >= s_tx_len)
                {
                    /* 最后一个字节已送入 THR，关闭 TXE 中断并转入等待 TEMT 移位完成 */
                    LHL_UART_ITConfig(HART_TX_UART, UART_IT_ETBEI, DISABLE);
                    s_state = HART_TX_STATE_WAIT_TEMT;
                }
            }
            else
            {
                LHL_UART_ITConfig(HART_TX_UART, UART_IT_ETBEI, DISABLE);
            }
            break;

        case UART_IT_RXNE:
            hart_rx_on_byte_stub(LHL_UART_ReadData(HART_TX_UART));
            break;

        case UART_IT_ERROR:
            (void)HART_TX_UART->LSR;
            while ((HART_TX_UART->LSR & UART_FLAG_DR) != 0U)
            {
                (void)LHL_UART_ReadData(HART_TX_UART);
            }
            break;

        default:
            break;
    }
}

/**
  * @brief  BTIMER_0 (TIM5_IRQn) 单次超时中断处理入口
  */
void hart_tx_btim0_irq_handler(void)
{
    if (LHL_BTIM_GetPending(BTIMER_0) == SET)
    {
        LHL_BTIM_Stop(BTIMER_0);
        LHL_BTIM_ClearPending(BTIMER_0);
        s_btim0_expired = true;
    }
}

/* 接收侧预留空接口函数，本阶段不做任何接收处理与协议解析 */
void hart_rx_init_stub(void)
{
}

void hart_rx_poll_stub(void)
{
}

void hart_rx_on_byte_stub(uint8_t byte)
{
    (void)byte;
}

/*********************************End of File**********************************/
