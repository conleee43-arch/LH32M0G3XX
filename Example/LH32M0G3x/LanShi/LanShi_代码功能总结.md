# LanShi 示例工程代码功能总结

> 基于 `Example/LanShi` 目录下全部源码及规格文档整理

---

## 1. 工程概述

本工程基于 **LH32M0G3x** 微控制器，实现了一套 **AFE（模拟前端）同步多通道采集系统**。核心目标是：通过 TIM2 定时触发、XLINK 同步、双 ADC 同步采样、DMA 链式搬运，完成高精度、低 CPU 占用的传感器数据采集，并经 UART0 输出结构化日志。

---

## 2. 文件说明

| 文件 | 说明 |
|------|------|
| `main.c` | 主程序，负责系统初始化、主循环帧消费与日志输出 |
| `afe_dma_sync.h` | AFE DMA 同步采集核心数据结构与类型定义 |
| `afe_log_format.c/.h` | 结构化日志格式化与 UART 输出实现 |
| `lh32m0xx_it.c` | 中断服务程序（DMA0 完成中断，帧就绪通知） |
| `lh32m0xx_lhl.h` | LHL 官方外设驱动头文件汇总 |
| `AFE_DMA_Sync_Acquisition_Spec.md` | 系统规格设计文档（实现口径基准） |

---

## 3. 核心功能模块

### 3.1 时钟与板级初始化

- `SystemClock_Config()`：配置系统时钟
- `GPIO_Config()`：GPIO 初始化
- `UART0_Config()`：配置 UART0，用于串口日志输出

### 3.2 AFE 模拟前端初始化

| 函数 | 功能 |
|------|------|
| `AFE_InitReference()` | 初始化内部基准源（BGP/VREF） |
| `AFE_InitExcitationCurrent()` | 配置 IEXC0/IEXC1 激励电流源 |
| `AFE_InitADCs()` | 初始化 ADC0 与 ADC1，使能同步触发（SIMU）模式 |
| `AFE_InitTIM2()` | 初始化 TIM2 作为 ADC 硬件触发源，设置采样节拍 |
| `AFE_InitXLINK()` | 初始化 XLINK，确保双 ADC 严格同步采样 |

### 3.3 DMA 链式搬运

#### DMA0 — 结果链（ADC → SRAM）

- 使用 **Scatter-Gather（TCD 链）** 模式
- ADC0 采样完成触发 DMA0，将 ADC0 与 ADC1 结果依次搬入帧缓冲
- 每拍写入一个 `AFE_StepResult_t`（含 ADC0/ADC1 原始值）
- 写完全帧（步骤一 + 步骤二）后触发 Major 链接，通知 DMA1
- DMA0 Major 中断置位帧就绪标志，通知主循环消费数据

#### DMA1 — 脚本链（SRAM → 外设寄存器）

- 使用 **Scatter-Gather** 模式
- DMA0 完成后通过 `MAJORELINK` 链式触发 DMA1
- DMA1 将预构建的 `AFE_StepScript_t` 脚本（含 IEXC/ADC 寄存器值）搬写到外设
- 实现步骤一（IEXC0 激励）→ 步骤二（IEXC1 激励）的自动切换，无需 CPU 干预

### 3.4 双缓冲帧管理

```
g_afeFrameBuffer
├── frameA
│   ├── step1: AFE_StepResult_t  (ADC0_raw, ADC1_raw)
│   └── step2: AFE_StepResult_t
└── frameB
    ├── step1: AFE_StepResult_t
    └── step2: AFE_StepResult_t
```

- DMA0 交替写入 frameA / frameB，实现 **Ping-Pong 双缓冲**
- `g_afeReadyFrameIndex` 标识当前可消费帧（0 = frameA，1 = frameB）
- `g_afeFrameReadyFlag` 由 ISR 置 1，主循环读完后清 0
- 帧缓存按 **128 字节对齐**，TCD 描述符按 **32 字节对齐**

### 3.5 两步测量脚本

| 步骤 | IEXC 配置 | 采样通道（ADC1） | 采样通道（ADC0） |
|------|-----------|-----------------|------------------|
| Step 1 | IEXC0 激励 | 单端AIN4-AGND | 差分(AIN0-AIN1)  |
| Step 2 | IEXC1 激励 | 单端AIN4-AGND | 差分(AIN7-AIN8) |

脚本寄存器值在初始化阶段预构建（`AFE_PrepareStepScripts()`），运行时 DMA1 直接搬写，零 CPU 开销。

### 3.6 中断处理

`lh32m0xx_it.c` 中 DMA0 Major 完成中断：

1. 记录 `g_afeLastDma0DestAddress`（用于判断当前写入帧）
2. 置位 `g_afeFrameReadyFlag` 通知主循环
3. 置位 `g_afeLogRequestFlag` 请求日志输出

### 3.7 日志系统

`afe_log_format.c/.h` 提供：

- `AFE_LogStartup()`：上电启动信息
- `AFE_LogFrameSummary()`：每帧采样结果摘要（帧序号、Step1/Step2 原始值）
- `AFE_HandleFaults()`：故障检测与上报（DMA_ES、ADC ERROR_FLAG 等）
- `AFE_FatalHalt()`：致命错误停机，通过错误码快速定位初始化失败点

---

## 4. 整体数据流

```
TIM2 定时触发
    │
    ▼
XLINK 同步
    │
    ├──► ADC0 采样（差分/单端）
    └──► ADC1 采样（差分）
           │
           ▼
        DMA0（ADC结果 → SRAM 帧缓冲）
           │ Major 完成
           ├──► DMA1（脚本SRAM → 外设寄存器，切换IEXC/ADC配置）
           └──► 中断：置帧就绪标志
                    │
                    ▼
              主循环消费帧数据
                    │
                    ▼
              UART0 输出结构化日志
```

---

## 5. 关键设计要点

| 要点 | 说明 |
|------|------|
| 硬件触发 | ADC 触发源为 TIM2 硬件触发，不使用软件触发 |
| 双 ADC 同步 | 通过 XLINK + `SIMU` 位保证 ADC0/ADC1 严格同拍采样 |
| 零 CPU 搬运 | DMA0/DMA1 全程自动完成，主循环仅消费就绪帧 |
| 脚本切换 | IEXC 激励切换和 ADC 通道重配均由 DMA1 脚本完成，无中断开销 |
| 内存对齐 | TCD 32B 对齐，帧缓存 128B 对齐，符合 DMA Scatter-Gather 要求 |
| 错误处理 | 检测 DMA_ES、ADC ERROR_FLAG，故障时停止 TIM2/DMA 并保留现场 |
| 第一版边界 | 固定节拍连续循环，无 RTOS，无运行时动态重配置 |

---

## 6. 错误码定义

| 错误码 | 含义 |
|--------|------|
| 1 | 基准源初始化失败（`AFE_FATAL_REF_INIT`） |
| 2 | DMAMUX 初始化失败（`AFE_FATAL_DMAMUX_INIT`） |
| 3 | DMA0 初始化失败（`AFE_FATAL_DMA0_INIT`） |
| 4 | DMA1 初始化失败（`AFE_FATAL_DMA1_INIT`） |

---

## 7. 依赖的外设驱动

工程通过 `LHL_*` 官方 API 操作以下外设：

- **TIM2**：`LHL_TIM_Init` / `LHL_TIM_SetOutputTrigger` / `LHL_TIM_Start`
- **XLINK**：`LHL_XLINK_Init`
- **ADC0/ADC1**：`LHL_ADC_Init` / `LHL_ADC_SetSync` / `LHL_ADC_DMACmd`
- **DMAMUX**：`LHL_DMAMUX_Init`
- **DMA0/DMA1**：`LHL_DMA_Init` / `LHL_DMA_Start` / `LHL_DMA_ITConfig`
- **UART0**：`LHL_UART_Init`
- **IEXC**：寄存器直写（LHL API 不覆盖时允许）
- **BGP/VREF**：寄存器直写

---

*文档自动生成，基于 `Example/LanShi` 全部源码及 `AFE_DMA_Sync_Acquisition_Spec.md` 规格文档整理。*
