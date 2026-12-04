/******************************************************************************
 * 版权所有：苏州领慧立芯科技有限公司
 * Copyright (c) 2020-2025 Suzhou Legendsemi Technology Co., Ltd.
 ******************************************************************************
 * All rights reserved. Distributed under MIT license.
 * The file is encoded in UTF-8 without signature.
 ******************************************************************************/

/* Includes ------------------------------------------------------------------*/
#include "lh32m0xx_lhl.h"
#include <stdio.h>
#include <string.h>

// 1. 串口 DMA 接收句柄与缓冲区定义
DMA_HandleTypeDef hDMA0; // DMA0: 串口接收搬运，链式触发 DMA1
DMA_HandleTypeDef hDMA1; // DMA1: Scatter-Gather 写入 BTIM1 寄存器

// 散聚模式下 DMA1 所需的物理 TCD 描述符和初始化配置
DMA_InitTypeDef DMA_InitStructure[2];
__ALIGN(32) DMA_DES_N_TypeDef TCD_Quene[2]; // 必须进行 32 字节对齐

uint8_t commBuffer[MAX_COMM_SIZE]; // 环形接收缓冲区 (256 字节)
volatile bool bCommFlag = false;    // 一帧串口接收完成标志

// BTIM1 寄存器注入常量：[0] 为停止计数（清0），[1] 为启动计数与使能中断
uint32_t BTimerCTRLValue[2];
uint32_t IdleFrameValue = 0;       

// 2. ADC DMA 连续采样句柄与双缓冲区定义
DMA_HandleTypeDef hDMA2; // DMA2: ADC0 连续转换搬运通道 (双缓冲)
__ALIGN(32) uint32_t adcData[ADC_DATA_SIZE]; // ADC 乒乓缓存 (大小20，前10为BufferA，后10为BufferB)
volatile uint32_t adcFlag = 0;               // ADC双缓冲事件 (1: HT/BufferA满, 2: TC/BufferB满)

ADC_InitTypeDef ADC_InitStructure; // 全局 ADC0 配置参数结构体 (便于在 main 循环中换算电压)

/* Private declaration -------------------------------------------------------*/
void SystemClock_Config(void);
void GPIO_Config(void);
void UART0_Config(void);
void REF_Config(void);
void ADC0_Config(void);

/* Functions -----------------------------------------------------------------*/
int main(void)
{
    uint32_t lastBufferIndex = 0;    // 上一帧串口处理结束时的缓冲区物理指针
    uint32_t currentBufferIndex = 0; // 当前串口 DMA 写入的物理指针
    uint32_t currentCommLength = 0;  // 提取出的单帧串口实际数据长度

    // 1. 系统基础配置与看门狗复位
    LHL_IWDG_Stop();       // 停止默认使能的看门狗，防止调试/串口阻塞打印导致复位
    SystemClock_Config();  // 配置运行时钟树运行在 8MHz
    GPIO_Config();         // 初始化 P0.0 LED 指示灯
    UART0_Config();        // 初始化 UART0 (P0.1 SIN, P0.2 SOUT)，波特率 9600

    printf("\n***** LH32M0 UART0 Variable Length Rx + ADC0 DMA Continuous Diff Configured *****\n");
    printf("Please send any UART packets (<256 Bytes). Timed idle threshold: ~3.1ms\n");
    printf("AIN0 - AIN1 differential continuous ADC sampling started, rate: 50 SPS\n\n");

    // 2. BTIM1 定时器超时周期配置
    // BTIM1 运行于 HCLK = 8MHz，未级联时为 16位定时器
    BTIM_Base_InitTypeDef BTIM_InitStructure;
    BTIM_InitStructure.MDIS = ENABLE;          // 开启 BTIM 外设模块
    BTIM_InitStructure.FreezingMode = DISABLE; // 保持计数
    BTIM_InitStructure.ChainedMode = DISABLE;  // 禁用级联，使用独立 16位 BTIM1
    LHL_BTIM_Base_Init(pBTIM, &BTIM_InitStructure);

    // 动态计算超时周期值：3 个字节的串口传输时间
    // 115200 bps 下，每个字节传输约需 10 bit (1起始 + 8数据 + 1停止) 时间
    // 换算成定时器周期数值：IdleFrameValue = 8,000,000Hz * 3 * 10 / 115200 - 1 = 2082
    IdleFrameValue = (SystemCoreClock * IDLE_FRAME_INTERVAL * 10) / COMM_BUAD_RATE - 1;
    LHL_BTIM_SetPeriod(BTIMER_1, (uint16_t)IdleFrameValue);

    // 提前准备好重写 BTIM1->TCTRL_1 寄存器的数值
    BTimerCTRLValue[0] = 0; // 停止 BTIM1
    BTimerCTRLValue[1] = BTIM_TCTRL_TEN_Msk | BTIM_TCTRL_TIE_Msk; // 重新使能并开启中断

    // 打开 BTIM1 定时器中断，并在内核 NVIC 中允许中断通道 22 (TIM6)
    LHL_BTIM_ITConfig(BTIMER_1, ENABLE);
    NVIC_EnableIRQ(TIM6_IRQn);

    // 3. 内部参考基准源配置 (AFE REF)
    REF_Config();

    // 4. ADC0 (AIN0 - AIN1 差分) 外设初始化
    ADC0_Config();

    // 5. DMAMUX 路由请求源配置
    // 开启外设/总线时钟，以供写 DMAMUX 与 DMA 控制器
    RCC_AHBPeriphClockCmd(RCC_AHBENR_DMA1EN_Msk, ENABLE);

    DMAMUX_InitTypeDef DMAMUX_InitChannel;

    // 通道 0：绑定到 UART0_RX 硬件请求 (空闲判帧接收流)
    DMAMUX_InitChannel.DMA_Channel = DMA_CHANNEL_0;
    DMAMUX_InitChannel.Request_Source = REQUEST_SOURCE_UART0_RX;
    DMAMUX_InitChannel.Periodic_Trigger = DISABLE;
    DMAMUX_InitChannel.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitChannel);

    // 通道 2：绑定到 ADC0 转换完成硬件请求 (新分配通道，实现乒乓双缓冲采集)
    DMAMUX_InitChannel.DMA_Channel = DMA_CHANNEL_2;
    DMAMUX_InitChannel.Request_Source = REQUEST_SOURCE_ADC0;
    DMAMUX_InitChannel.Periodic_Trigger = DISABLE;
    DMAMUX_InitChannel.Cmd = ENABLE;
    LHL_DMAMUX_Init(&DMAMUX_InitChannel);

    // 6. 串口接收 DMA0 配置 (循环环形接收)
    hDMA0.Channel = DMA_CHANNEL_0;
    hDMA0.Mode = DMA_CHAINING_MODE;
    hDMA0.Request = DMA_HARDWARE_REQUEST;
    hDMA0.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hDMA0.Init.Src_Address = (uint32_t)&pUART0->RBR_THR_DLL; // 源地址：UART0 接收数据寄存器
    hDMA0.Init.Dest_Address = (uint32_t)commBuffer;          // 目的地址：环形缓冲区首地址
    hDMA0.Init.Data_Width = DMA_DATA_WIDTH_1B;               // 单字节搬运
    hDMA0.Init.Data_Size = 1;                                // 每次请求搬 1 字节
    hDMA0.Init.Repetition = MAX_COMM_SIZE;                   // 256 次满一圈后自动绕回
    hDMA0.Init.Trans_Mode = DMA_CYCLIC_TRANSMISSION;         // 循环模式，长效接收
    hDMA0.Init.Chaining = TO_DMA_CHANNEL_1;                  // 联动：每收 1 字节自动链式拉起 DMA_CHANNEL_1
    LHL_DMA_Init(&hDMA0);

    // 7. 串口超时喂狗 DMA1 配置 (分散聚合模式，用于写入 BTIM1 TCTRL_1)
    hDMA1.Channel = DMA_CHANNEL_1;
    hDMA1.Mode = DMA_SCATTER_GATHER_MODE;
    hDMA1.Request = DMA_HARDWARE_REQUEST;                    // 链式硬触发
    hDMA1.TCD_Count = 2;                                     // SGA包含 2 个任务单
    hDMA1.TCD_Init = DMA_InitStructure;
    hDMA1.TCD_List = TCD_Quene;

    // TCD0: 清零 TCTRL_1 (关闭/复位 BTIM1)
    DMA_InitStructure[0].Direction = DMA_MEMORY_TO_PERIPH;
    DMA_InitStructure[0].Src_Address = (uint32_t)&BTimerCTRLValue[0];
    DMA_InitStructure[0].Dest_Address = (uint32_t)&pBTIM->TCTRL_1;
    DMA_InitStructure[0].Data_Width = DMA_DATA_WIDTH_4B;     // 32位字宽写入
    DMA_InitStructure[0].Data_Size = 1;
    DMA_InitStructure[0].Repetition = 1;
    DMA_InitStructure[0].Trans_Mode = DMA_CYCLIC_TRANSMISSION;
    DMA_InitStructure[0].TCD_Address = (int32_t)&TCD_Quene[1]; // 完成后链到 TCD1
    DMA_InitStructure[0].Auto_Start = DISABLE;                  // 等待联动，不抢跑
    DMA_InitStructure[0].INT_Major = DISABLE;
    DMA_InitStructure[0].INT_Half = DISABLE;
    DMA_InitStructure[0].Chaining = TO_DMA_CHANNEL_NONE;

    // TCD1: 写入 TEN|TIE (自启动，再次开启 BTIM1 超时计数)
    DMA_InitStructure[1].Direction = DMA_MEMORY_TO_PERIPH;
    DMA_InitStructure[1].Src_Address = (uint32_t)&BTimerCTRLValue[1];
    DMA_InitStructure[1].Dest_Address = (uint32_t)&pBTIM->TCTRL_1;
    DMA_InitStructure[1].Data_Width = DMA_DATA_WIDTH_4B;
    DMA_InitStructure[1].Data_Size = 1;
    DMA_InitStructure[1].Repetition = 1;
    DMA_InitStructure[1].Trans_Mode = DMA_CYCLIC_TRANSMISSION;
    DMA_InitStructure[1].TCD_Address = (int32_t)&TCD_Quene[0]; // 自闭环指向 TCD0
    DMA_InitStructure[1].Auto_Start = ENABLE;                   // TCD0搬完后顺延自动执行
    DMA_InitStructure[1].INT_Major = DISABLE;
    DMA_InitStructure[1].INT_Half = DISABLE;
    DMA_InitStructure[1].Chaining = TO_DMA_CHANNEL_NONE;

    LHL_DMA_Init(&hDMA1);

    // 8. ADC0 乒乓双缓冲 DMA2 配置 (直接/循环搬运)
    hDMA2.Channel = DMA_CHANNEL_2;
    hDMA2.Mode = DMA_DIRECT_MODE;
    hDMA2.Request = DMA_HARDWARE_REQUEST;
    hDMA2.Init.Direction = DMA_PERIPH_TO_MEMORY;
    hDMA2.Init.Src_Address = (uint32_t)&pADC->ADC_DATA_0;     // 源地址：ADC0 结果寄存器 (24位有效数据)
    hDMA2.Init.Dest_Address = (uint32_t)adcData;              // 目的地址：双缓冲内存首地址
    hDMA2.Init.Data_Width = DMA_DATA_WIDTH_4B;               // 32位字宽 (读32位清数据RDY状态)
    hDMA2.Init.Data_Size = 1;                                // 每次请求搬 1 个 Word
    hDMA2.Init.Repetition = ADC_DATA_SIZE;                   // 大循环 20 次 (半满10，全满20)
    hDMA2.Init.Trans_Mode = DMA_CYCLIC_TRANSMISSION;         // 循环模式，无需 CPU 干预自动回绕
    hDMA2.Init.Chaining = TO_DMA_CHANNEL_NONE;               // 独立通道，无链式
    
    // 打开 DMA2 内部的半中断和完成中断以触发双缓冲，并在 NVIC 中开启通道 2 和 3 的共享中断
    hDMA2.Init.INT_Half = ENABLE;                            // 允许半满中断
    hDMA2.Init.INT_Major = ENABLE;                           // 允许完成中断
    LHL_DMA_Init(&hDMA2);

    // 使能 DMA2 的中断 (半中断与主完成中断)
    LHL_DMA_ITConfig(&hDMA2, DMA_IT_MAJOR | DMA_IT_HALF, ENABLE);
    NVIC_EnableIRQ(DMA1_CH2_CH3_IRQn);                       // NVIC内核使能

    // 9. 启动各硬件通道，正式激活整体流水线
    lastBufferIndex = (uint32_t)commBuffer; // 初始化串口环形边界
    adcFlag = 0;                            // 清除 ADC 中断状态

    LHL_DMA_Start(&hDMA2);                  // 启动 ADC0 DMA2，先于 ADC0 挂起等待请求
    LHL_DMA_Start(&hDMA0);                  // 启动串口 DMA0 接收

    LHL_ADC_Start(ADC_0);                   // 启动 ADC0 连续采样转换，硬件正式自跑

    // 10. CPU 多任务非阻塞调度主循环
    while (1)
    {
        // ----------------- 任务 A：非阻塞串口空闲判帧处理 -----------------
        if (bCommFlag)
        {
            // 读取当前 DMA0 的最新写入目的物理地址 (DADDR)
            currentBufferIndex = LHL_DMA_GetDestAddress(DMA_CHANNEL_0);

            // 通过环形寻址计算单帧实际字节长度
            if (currentBufferIndex >= lastBufferIndex)
            {
                currentCommLength = currentBufferIndex - lastBufferIndex;
            }
            else
            {
                currentCommLength = MAX_COMM_SIZE - (lastBufferIndex - currentBufferIndex);
            }

            // 只有当接收到非零长度的真实报文时，提取并进行非阻塞打印
            if (currentCommLength > 0)
            {
                printf("UART Packet Rx [%d Bytes]: [", currentCommLength);
                for (uint32_t i = 0; i < currentCommLength; i++)
                {
                    uint8_t *pData = (uint8_t *)lastBufferIndex;
                    
                    // 可见字符直接显示，非可见字符以 16 进制转义显示
                    if (*pData >= 32 && *pData <= 126) {
                        putchar(*pData);
                    } else {
                        printf("\\x%02X", *pData);
                    }

                    // 推进物理指针，若达 commBuffer 物理上限则回绕
                    lastBufferIndex++;
                    if (lastBufferIndex >= (uint32_t)(commBuffer + MAX_COMM_SIZE))
                    {
                        lastBufferIndex = (uint32_t)commBuffer;
                    }
                }
                printf("]\n");
            }

            // 备份当前指针位置，清零判帧标志，放行下一帧接收
            lastBufferIndex = currentBufferIndex;
            bCommFlag = false;
        }

        // ----------------- 任务 B：非阻塞 ADC0 乒乓双缓冲数据处理 -----------------
        if (adcFlag > 0)
        {
            uint32_t currentAdcFlag = adcFlag;
            adcFlag = 0; // 立即清零，防止打印期间的新中断标志被冲刷
            
            uint32_t startIndex = (currentAdcFlag == 1) ? 0 : 10;
            
            if (currentAdcFlag == 1)
            {
                // HT (Half Transfer) 半满中断：前半缓冲 A 就绪 (索引 0 ~ 9)
                printf("\n>>> ADC0 Buffer A Ready! Processing index 0 to 9:\n");
            }
            else
            {
                // TC (Transfer Complete) 主中断：后半缓冲 B 就绪 (索引 10 ~ 19)
                printf("\n>>> ADC0 Buffer B Ready! Processing index 10 to 19:\n");
            }

            // 进行 10 个数据点的码值提取、符号位扩展与 mV 级电压换算打印
            for (uint32_t i = 0; i < 10; i++)
            {
                uint32_t rawVal = adcData[startIndex + i];
                // 使用官方库 API 换算实际毫伏电压 (由于 bipolar 编码， rawVal 低24位有效，GetVoltage 自带符号位扩展)
                float voltage_mv = LHL_ADC_GetVoltage(rawVal, &ADC_InitStructure);
                
                printf("  [%02d] Raw: 0x%06X -> Voltage: %.4f mV\n", startIndex + i, rawVal & 0xFFFFFF, voltage_mv);
            }
        }
    }
}

/**
  * @brief  配置系统时钟树
  * @note   时钟源为内部 32MHz HSI，除以 2 降为 16MHz SYSCLK。
  *         AHB 再次除以 2，使得总线 SystemCoreClock/HCLK 恒定运行在 8MHz。
  */
void SystemClock_Config(void)
{
    RCC_ClockInitTypeDef RCC_ClockInitStructure;
    RCC_ClockInitStructure.SYSCLKSource = RCC_SYSCLK_SRC_HSI_DIV2;
    RCC_ClockInitStructure.AHBCLKDivider = RCC_SYSCLK_DIV2;
    RCC_ClockInitStructure.APB1CLKDivider = RCC_HCLK_DIV1;
    RCC_ClockInitStructure.APB2CLKDivider = RCC_HCLK_DIV1;
    LHL_RCC_ClockConfig(&RCC_ClockInitStructure, LHL_NRM_TIMEOUT);
}

/**
  * @brief  配置普通 GPIO 引脚
  */
void GPIO_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    LHL_GPIO_DeInit();

    // P0.0 推挽输出，配置为载板 LED 状态灯，初始化点亮
    GPIO_InitStructure.Pin = GPIO_PIN_0 | GPIO_PIN_4;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP;
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIOx_AF_GPIO;
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    LHL_GPIO_ResetPins(pGPIO0, GPIO_PIN_0); // 亮灯指示
}

/**
  * @brief  配置物理串口 UART0 (P0.1 SIN0_RX / P0.2 SOUT0_TX)
  */
void UART0_Config(void)
{
    GPIO_InitTypeDef GPIO_InitStructure;
    UART_InitTypeDef UART_InitStructure;

    // 1. 引脚 AF 复用
    GPIO_InitStructure.Pin = GPIO_PIN_1;
    GPIO_InitStructure.Mode = GPIO_MODE_INPUT; // RX 为输入
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = ENABLE;
    GPIO_InitStructure.Alternate = GPIO0_1_AF_SIN0; // 复用 SIN0
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    GPIO_InitStructure.Pin = GPIO_PIN_2;
    GPIO_InitStructure.Mode = GPIO_MODE_OUTPUT_PP; // TX 为输出
    GPIO_InitStructure.Current = GPIO_CURRENT_4mA;
    GPIO_InitStructure.Pull = GPIO_NOPULL;
    GPIO_InitStructure.SchmittTrigger = DISABLE;
    GPIO_InitStructure.Alternate = GPIO0_2_AF_SOUT0; // 复用 SOUT0
    LHL_GPIO_Init(pGPIO0, &GPIO_InitStructure);

    // 2. 串口协议层格式配置：115200, 8N1，无硬件流控
    UART_InitStructure.UART_BaudRate = COMM_BUAD_RATE;
    UART_InitStructure.UART_WordLength = UART_WordLength_8b;
    UART_InitStructure.UART_StopBits = UART_StopBits_1;
    UART_InitStructure.UART_Parity = UART_Parity_None;
    LHL_UART_Init(pUART0, &UART_InitStructure);
}

/**
  * @brief  配置模拟前端 AFE 的内部 2.5V 基准参考电压 (REF0)
  */
void REF_Config(void)
{
    REF_InitTypeDef REF_InitStructure;
    
    // 配置内部 2.5V 基准源，使能 REF0
    REF_InitStructure.VREF = REF_INTERNAL_2P5V;
    REF_InitStructure.VREF_Boost = DISABLE;
    REF_InitStructure.VDRIVE = REF_INTERNAL_OFF;
    REF_InitStructure.VDRIVE_Boost = DISABLE;
    LHL_REF_Init(&REF_InitStructure);
}

/**
  * @brief  配置数模转换器 ADC0 参数
  * @note   设置为：AIN0 - AIN1 差分输入、双极性、连续采样、软件触发，并开启基准源 buffer 增强驱动
  */
void ADC0_Config(void)
{
    // AFE 及 ADC0 模块时钟使能
    RCC_APB2PeriphClockCmd(RCC_APB2ENR_AFEEN_Msk | RCC_APB2ENR_ADC0EN_Msk, ENABLE);

    // 复位 ADC0 外设至默认状态
    LHL_ADC_DeInit(ADC_0);

    // 配置 ADC 属性结构体
    ADC_InitStructure.AINP = ADC0_AINP_AIN0;                      // 差分正输入端：AIN0
    ADC_InitStructure.AINM = ADC0_AINM_AIN1;                      // 差分负输入端：AIN1 (Option B差分对)
    ADC_InitStructure.FS = ADC_SPS_50;                            // 采样速率设定为 50 SPS
    ADC_InitStructure.PGA = ADC_PGA_GAIN_1;                       // PGA 增益设为 1，不放大
    ADC_InitStructure.Code = ADC_CODE_BIPOLAR;                    // 双极性编码 (支持负向差分，测 AIN0 - AIN1 差压)
    ADC_InitStructure.Mode = ADC_MODE_CONTINUOUS_CONVERSION;      // 连续转换模式
    ADC_InitStructure.Trigger = ADC_TRIGGER_SOFTWARE;              // 软件启动
    ADC_InitStructure.ReferenceSelect = ADC_REF_REFP_to_REFN;     // 选择内部/外部 VREF 参考电压
    ADC_InitStructure.REF_BUFP = ENABLE;                          // 启用参考电压正极 Pre-buffer
    ADC_InitStructure.REF_BUFM = ENABLE;                          // 启用参考电压负极 Pre-buffer
    ADC_InitStructure.REF_Precharge = DISABLE;                    // 关闭预充电
    ADC_InitStructure.Reference = 2500.0f;                        // 基准标尺设定为 2500.0f (毫伏级 mV 换算)

    // 将配置参数写入 ADC0 寄存器
    LHL_ADC_Init(ADC_0, &ADC_InitStructure);

    // 允许 ADC0 触发 DMA 请求，当每次转换就绪后去敲击 DMA_CHANNEL_2
    LHL_ADC_DMACmd(ADC_0, ENABLE);
}

/*********************************End of File**********************************/
