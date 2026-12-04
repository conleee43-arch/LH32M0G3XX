# NVR Persistence Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 按实施报告把 NVR 参数持久化拆成可渐进交付的固件任务，先锁定 Flash 保留区和可测试骨架，再分阶段完成 NVR 核心、校准集成、通信配置延迟生效和板级联调。

**Architecture:** 先把工作拆成三层：`PC运行环境侧可验证的纯逻辑层`、`固件应用层集成`、`只能板级验证的端口层重配置`。NVR 核心采用“双页追加日志 + 垃圾回收”的数据模型，但在落地顺序上先完成结构体/CRC/扫描，再补写入与垃圾回收，最后再接入 RTD 和 Modbus，避免一次跨越 Flash、应用层和串口时序三个风险面。

**Tech Stack:** LH32M0G3x firmware (C), Keil/uVision project, Modbus RTU app/port layers, PC运行环境侧 Clang 测试在 `tests/host` 下

---

## 工作边界

- `rtd/rtd_calibrate.c` 的校准参数掉电保存
- `Modbus_port/modbus_app.c` 的寄存器镜像改为连接 NVR RAM 镜像
- `Modbus_port/Modbus_port.c` 的通信参数延迟到安全点生效
- `KEIL/2CH3WRTD_Modbus_nvr.sct` 的 NVR 保留区启用
- 新增 `nvr/` 模块与对应 PC运行环境测试

## 工作边界外

- 外置 EEPROM 方案
- IAP / Bootloader 重构
- 上位机协议新增功能
- 非 NVR 相关的 RTD 测量算法改动

## Task 1: 先锁定链接与验证基线

**Files:**
- Create: `KEIL/2CH3WRTD_Modbus_nvr.sct`
- Modify: `KEIL/2CH3WRTD_Modbus.uvprojx`
- Reference: `docs/NVR参数持久化存储实施报告.md`

**Step 1: 新增 scatter 文件**

- 创建 `KEIL/2CH3WRTD_Modbus_nvr.sct`
- 将 `LR_IROM1` / `ER_IROM1` 缩减为 `0x0001C000`
- 在注释里明确 `0x0801C000-0x0801DFFF` 为 Page 28-29 NVR 保留区

**Step 2: 启用自定义 scatter 文件**

- 修改 `KEIL/2CH3WRTD_Modbus.uvprojx`
- 将：
  - `<useFile>0</useFile>` 改为 `<useFile>1</useFile>`
  - `<ScatterFile></ScatterFile>` 改为 `<ScatterFile>.\2CH3WRTD_Modbus_nvr.sct</ScatterFile>`

**Step 3: 建立实施前基线记录**

- 记录当前已确认的起点：
  - `rtd/rtd_calibrate.c:34` 的 `RtdCalibrate_Init()` 为空
  - `rtd/rtd_calibrate.c:73` 的 `RtdCalibrate_Save()` 仍为占位实现
  - `Modbus_port/Modbus_port.h:31-33` 使用编译期通信常量
  - `KEIL/2CH3WRTD_Modbus.uvprojx:370,374` 尚未启用 scatter file

**Step 4: 做一次 Keil 编译验证**

- 在 uVision 中执行 `Build Target`
- 关注两件事：
  - 工程仍可链接
  - 代码总量未超过 112KB 应用区

**Exit Criteria**

- Page 28-29 已由工程配置层面保留
- 后续任何 NVR 代码接入都不会冒着“烧进代码区”的风险

## Task 2: 建立 NVR 模块骨架和 PC运行环境可测切面

**Files:**
- Create: `nvr/nvr_params.h`
- Create: `nvr/nvr_params.c`
- Create: `tests/host/nvr_params_test.c`
- Modify: `tests/host/run_host_tests_clang.ps1`
- Optional: `tests/host/README.clang.md`

**Step 1: 先把头文件和静态约束落地**

- 在 `nvr/nvr_params.h` 中定义：
  - `NVR_Params_t`
  - `NVR_Record_t`
  - 默认值宏
  - Page 地址/ID 常量
  - 对外 API 原型
- 保留 `_Static_assert(sizeof(NVR_Params_t) == 24)` 和 `_Static_assert(sizeof(NVR_Record_t) == 36)`

**Step 2: 在实现文件中先只放纯逻辑和 RAM 镜像**

- 在 `nvr/nvr_params.c` 中先放：
  - `g_nvr_params`
  - `g_nextSeq`
  - `g_activePage`
  - `g_backupPage`
  - `NVR_LoadDefaults()`
  - `NVR_CalcCRC16()`
- 暂时不要一次写完整 Flash 读写

**Step 3: 预留 PC运行环境测试切面**

- 为 `nvr/nvr_params.c` 增加最小测试切面，目标是 PC运行环境测试能驱动“双页缓冲区”而不依赖真实 MCU Flash
- 推荐做法：
  - 把“读页内容 / 擦页 / 写 32 位 word”收口成内部 helper
  - 在 `NVR_HOST_TEST` 条件下用 RAM 数组模拟 Page A / Page B

**Step 4: 先写最小 PC运行环境测试**

- 在 `tests/host/nvr_params_test.c` 覆盖：
  - 结构体大小与对齐
  - 默认值加载
  - CRC16 对固定输入的稳定结果

**Step 5: 把新测试纳入脚本**

- 修改 `tests/host/run_host_tests_clang.ps1`
- 让它新增构建/执行 `nvr_params_test`

**Run**

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\host\run_host_tests_clang.ps1
```

**Expected**

- `modbus_app_test: ok`
- `modbus_rtu_test: ok`
- `nvr_params_test: ok`

## Task 3: 先完成“读路径”，再完成“写路径”

**Files:**
- Modify: `nvr/nvr_params.c`
- Test: `tests/host/nvr_params_test.c`

**Step 1: 实现记录有效性判断**

- 增加 `NVR_IsRecordValid()`
- 判定条件只使用：
  - `magic == NVR_RECORD_MAGIC_VALID`
  - `crc16 == NVR_CalcCRC16(params)`
  - `len == sizeof(NVR_Params_t)`

**Step 2: 实现单页扫描**

- 增加 `NVR_FindLatestRecord(page, outRecord, outOffset)`
- 顺序扫描整页
- 对每条记录按“magic + CRC + len”判断
- 返回该页最后一条有效记录和其 offset

**Step 3: 实现双页启动恢复**

- 在 `NVR_Load()` / `NVR_Init()` 中完成：
  - Page A / Page B 扫描
  - 选择最新有效记录
  - 两页都空时回退默认值
  - 计算 `g_nextSeq`
  - 确定 `g_activePage` 和 `g_backupPage`

**Step 4: 先写 PC运行环境恢复测试**

- 在 `tests/host/nvr_params_test.c` 中覆盖：
  - 两页全空 -> 默认值
  - 仅 A 页有有效记录 -> 选 A
  - A/B 都有有效记录 -> 选 `seq` 更大者
  - `magic` 正确但 CRC 错误 -> 忽略
  - `payload` 存在但 `magic` 缺失 -> 视为未提交记录

**Run**

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\host\run_host_tests_clang.ps1
```

**Expected**

- `nvr_params_test` 覆盖启动恢复核心场景并通过

## Task 4: 完成追加写入、提交标记和双页 垃圾回收

**Files:**
- Modify: `nvr/nvr_params.c`
- Test: `tests/host/nvr_params_test.c`

**Step 1: 实现下一个写入位置查找**

- 增加 `NVR_FindNextWriteOffset()`
- 规则只允许顺序追加到空白区
- 不能覆盖已有记录

**Step 2: 实现记录写入顺序**

- 增加 `NVR_WriteRecord()`
- 固定顺序：
  1. 写 `seq/crc16/len/params`
  2. 最后单独写 `magic`

**Step 3: 实现保存主流程**

- 完成 `NVR_Save()`
- 当前页空间足够时直接追加
- 成功后 `g_nextSeq++`

**Step 4: 实现双页切换 垃圾回收**

- 增加 `NVR_RunGcAndSwitchPage()`
- 步骤固定为：
  1. 擦除备用页
  2. 从活动页取最后一条有效记录
  3. 拷贝到备用页首条
  4. 交换活动页/备用页

**Step 5: 写 PC运行环境行为测试**

- 覆盖：
  - 连续保存两次后 `seq` 单调递增
  - 最新记录总能被重新加载
  - 页尾不足一条记录时触发 垃圾回收
  - 垃圾回收 后旧页仍可作为回退来源
  - `magic` 未提交的半写记录不会污染启动恢复
  - 擦页失败 / 写 payload 失败 / 写 magic 失败时 `NVR_Save()` 返回失败

**Run**

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\host\run_host_tests_clang.ps1
```

**Expected**

- `nvr_params_test` 已经能把报告中的 NVR 核心机制独立证明出来

## Task 5: 接入校准模块，但先只碰校准参数

**Files:**
- Modify: `rtd/rtd_calibrate.c`
- Modify: `main.c`
- Create: `tests/host/rtd_calibrate_test.c`
- Modify: `tests/host/run_host_tests_clang.ps1`

**Step 1: 在 `RtdCalibrate_Init()` 中接入 NVR 读取**

- 从 `NVR_GetCalibParams()` 读取 CH1/CH2
- 仅同步 `is_valid / gain / offset_ohms`

**Step 2: 在 `RtdCalibrate_Save()` 中接入 NVR 写入**

- 先将当前 RAM 校准参数同步到 `NVR_SetCalibParams()`
- 再调用 `NVR_Save()`
- 保持函数返回值可用于上层判断保存成功/失败

**Step 3: 在 `main.c` 中提前初始化 NVR**

- 在 `RtdMeasurement_Init()` 之前调用 `NVR_Init()`
- 确保 RTD 初始化读取的是掉电恢复后的参数

**Step 4: 写校准 PC运行环境测试**

- 在 `tests/host/rtd_calibrate_test.c` 覆盖：
  - 默认值初始化
  - 写入校准参数后保存
  - 再次初始化后参数能恢复

**Run**

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\host\run_host_tests_clang.ps1
```

**Expected**

- `rtd_calibrate_test: ok`
- 校准参数持久化已形成闭环，但还未引入通信重配置风险

## Task 6: 在应用层把通信配置改为“先暂存、后申请生效”

**Files:**
- Modify: `Modbus_port/Modbus_port.h`
- Modify: `Modbus_port/modbus_app.c`
- Test: `tests/host/modbus_app_test.c`

**Step 1: 先补端口层接口声明**

- 在 `Modbus_port/Modbus_port.h` 新增：
  - `ModbusPort_RequestCommReconfig(uint16_t addr, uint16_t baudCode, uint16_t parityCode);`
  - `ModbusPort_ApplyPendingCommConfigIfNeeded(void);`

**Step 2: 改 `ModbusApp_ResetRtdDefaults()` 的数据来源**

- 不再硬编码 `0x50 / 9600 / parity 0`
- 改为从 `NVR_GetSlaveAddr()` / `NVR_GetBaudCode()` / `NVR_GetParityCode()` 取值

**Step 3: 改 `ModbusApp_WriteHoldingRegister()`**

- 地址 0/1/2 写入时：
  - 更新 `s_holdingRegisters`
  - 同步到 NVR RAM 镜像
  - 调用 `ModbusPort_RequestCommReconfig(...)`
- 地址 17 写入 `1` 时：
  - 调用 `NVR_Save()`
  - 成功后将 `SAVE` 寄存器回零

**Step 4: 先写 PC运行环境侧行为测试**

- 在 `tests/host/modbus_app_test.c` 中加入 stub 统计：
  - `ModbusPort_RequestCommReconfig()` 调用次数
  - 最后一次申请的地址/波特率/校验参数
- 覆盖：
  - FC06 写地址寄存器 -> 仅申请 pending，不立即依赖端口层真实生效
  - FC16 一次写 0/1/2 -> 最终申请参数应为整帧最后一致值
  - 写寄存器 17 -> 触发保存路径

**Run**

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\host\run_host_tests_clang.ps1
```

**Expected**

- `modbus_app_test` 能证明“应用层暂存 + 统一申请”成立

## Task 7: 最后再做端口层安全点生效

**Files:**
- Modify: `Modbus_port/Modbus_port.c`
- Modify: `Modbus_port/Modbus_port.h`

**Step 1: 增加 pending 配置状态**

- 在 `Modbus_port.c` 中新增：
  - pending 标志
  - pending 地址/波特率/校验值
  - 运行中当前配置镜像

**Step 2: 把 UART/BTIM1 配置从编译期常量改为参数化**

- 让 `UART1_Config()` 支持基于运行时配置设置波特率/校验
- 让 `BTIM1_Config()` 按当前波特率重算 3.5 字符时间

**Step 3: 实现生效流程**

- 在 `ModbusPort_ApplyPendingCommConfigIfNeeded()` 中完成：
  - 暂停相关接收状态
  - 重新配置 UART
  - 重新配置 BTIM1
  - 同步 DMA / 软件 offset / wrap 状态
  - 用新地址重新初始化 `ModbusRtuReceiver`

**Step 4: 把生效插到安全点**

- 在 `ProcessReceivedFrame()` 中：
  - 正常单播：`TransmitFrame()` 完成后再生效
  - 广播写：无回包，处理完成后生效
  - 异常/丢帧：不生效

**Step 5: 做板级验证**

- 验证 1：FC06 写地址后，本次请求先正常应答，下一帧用新地址
- 验证 2：FC16 一次写 `0/1/2`，只发生一次生效，无中间态
- 验证 3：改波特率后仍能正确收帧、分帧和回复
- 验证 4：改校验位后主站按新串口参数可继续通信

**Exit Criteria**

- 端口层风险被收敛在最后一个阶段
- 在进入这个阶段前，NVR 核心和应用层逻辑都已经各自有单独闭环

## Task 8: 工程接线、下载配置与最终验收

**Files:**
- Modify: `KEIL/2CH3WRTD_Modbus.uvprojx`
- Modify: `docs/NVR参数持久化存储实施报告.md`
- Optional: `CLAUDE.md`

**Step 1: 把 `nvr/nvr_params.c` 加入 Keil 工程**

- 新建 `nvr` 分组
- 添加头文件搜索路径 `../nvr`

**Step 2: 确认下载算法**

- 在 Keil `Utilities -> Settings` 中确认下载算法会覆盖 Page 28-29
- 避免“程序区已保留，但烧录策略不一致”造成假问题

**Step 3: 跑完整 PC运行环境测试**

```powershell
powershell -ExecutionPolicy Bypass -File .\tests\host\run_host_tests_clang.ps1
```

**Expected**

- `modbus_app_test: ok`
- `modbus_rtu_test: ok`
- `nvr_params_test: ok`
- `rtd_calibrate_test: ok`

**Step 4: 跑 Keil 完整编译**

- 在 uVision 中执行 `Build Target`
- 确认：
  - 无新增链接错误
  - 代码大小仍小于 112KB

**Step 5: 跑板级验收清单**

- 首次烧录后使用默认值启动
- 通过 Modbus 修改 K/B 并保存
- 断电重启后恢复校准参数
- 修改地址/波特率/校验并保存
- 当前帧正常回包后，下一帧按新通信参数通信
- 连续多次断电重启保持稳定

## 风险关卡

- 不要在 Task 2 前写任何真实 Flash 擦写逻辑
- 不要在 Task 4 前接入 `modbus_app.c`
- 不要在 Task 6 前尝试改 `Modbus_port.c` 的串口热重配
- 不要把“保存到 NVR”和“立即让 UART 生效”放在同一个提交里调试

## Acceptance Criteria

- `RtdCalibrate_Save()` 不再是空实现
- Page 28-29 被 scatter file 正式保留
- `NVR_Save()` 支持追加日志、提交标记和双页 垃圾回收
- 启动时能从两页中恢复最近有效记录
- 写寄存器 `0/1/2` 只申请 pending 通信变更，不会打断当前帧回包
- 写寄存器 `17 = 1` 能完成参数保存
- PC运行环境测试能覆盖 NVR 核心和应用层行为
- 板级验证能覆盖 UART/BTIM1/DMA/Receiver 的重配置闭环
