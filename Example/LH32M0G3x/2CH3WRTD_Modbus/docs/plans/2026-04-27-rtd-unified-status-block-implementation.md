# RTD Unified Status Block Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** 将 RTD 主状态读取收敛到 `FC04 3~14` 的统一状态块，使温度、故障标志、原始电阻和故障类型能够单次一致读取，同时保留旧地址的兼容能力。

**Architecture:** 固件侧在每轮 `RtdProtocolAdapter_SyncToModbus()` 中，把同一批测量结果同时镜像到新的主状态块 `3~14`，并在过渡期继续维护 legacy 的 `20~21`。Python 侧把默认轮询改为一次读取新的统一状态块，解码后直接更新完整快照，不再依赖“先读 `G1` 再补读 `G6`”的两段式流程。

**Tech Stack:** C firmware, Modbus RTU register map, Python/PySide6 UI, Python unit tests, host-side C tests

---

## Scope

- 新主路径：`FC04 3~14`
- legacy 兼容路径：`FC04 20~21`
- 统一状态块字段：
  - `3~4` CH1 温度
  - `5~6` CH2 温度
  - `7` CH1 故障标志
  - `8` CH2 故障标志
  - `9~10` CH1 原始电阻
  - `11~12` CH2 原始电阻
  - `13` CH1 故障类型
  - `14` CH2 故障类型

## Out of Scope

- 两点校准闭环实现
- 新增 100Ω / 200Ω 专用命令寄存器
- 校准页交互重构

## Task 1: 固件地址表收敛到统一状态块

**Files:**
- Modify: `Modbus_port/modbus_app.h`
- Modify: `rtd/rtd_protocol_adapter.c`
- Reference: `rtd/rtd_measurement.h`

**Step 1: 先写 host 侧地址期望**

- 在 `tests/host/modbus_app_test.c` 增加一个新的读取用例，按 `FC04 3~14` 期望返回 12 个寄存器。
- 先不要删除旧 `20~21` 用例，保留兼容检查。

**Step 2: 调整固件地址定义**

- 在 `Modbus_port/modbus_app.h` 中新增主路径故障类型地址：
  - `MODBUS_APP_RTD_INPUT_CH1_FAULT_TYPE_PRIMARY 13U`
  - `MODBUS_APP_RTD_INPUT_CH2_FAULT_TYPE_PRIMARY 14U`
- 保留现有：
  - `MODBUS_APP_RTD_INPUT_CH1_FAULT_TYPE 20U`
  - `MODBUS_APP_RTD_INPUT_CH2_FAULT_TYPE 21U`
- 在注释中明确：
  - `13/14` 是统一状态块主路径
  - `20/21` 是 legacy 兼容路径

**Step 3: 在同步函数中双写故障类型**

- 修改 `rtd/rtd_protocol_adapter.c` 的 `RtdProtocolAdapter_SyncToModbus()`：
  - 保持温度、故障标志、原始电阻继续写 `3~12`
  - 把详细故障类型写到 `13/14`
  - 同时继续写 `20/21` 作为兼容输出
- 不改变当前温度 `-300.0f` 的故障占位策略。

**Step 4: 运行 host 测试**

Run:

```powershell
gcc -std=c99 -I. -I./Modbus_port -I./rtd tests/host/modbus_app_test.c Modbus_port/modbus_app.c rtd/rtd_utils.c -o .test-temp/modbus_app_test.exe
.test-temp/modbus_app_test.exe
```

Expected:

- 新增的 `FC04 3~14` 用例通过
- 原有 `20~21` 兼容用例继续通过

**Step 5: Commit**

```bash
git add Modbus_port/modbus_app.h rtd/rtd_protocol_adapter.c tests/host/modbus_app_test.c
git commit -m "feat: add unified RTD status block addresses"
```

## Task 2: Python 寄存器分组切到统一状态块

**Files:**
- Modify: `PyModRTU/models/register_groups.py`
- Modify: `PyModRTU/core/register_decoder.py`
- Modify: `PyModRTU/models/device_snapshot.py`
- Test: `PyModRTU/tests/test_register_groups.py`
- Test: `PyModRTU/tests/test_register_decoder.py`
- Test: `PyModRTU/tests/test_device_snapshot.py`

**Step 1: 先写 Python 分组测试**

- 在 `test_register_groups.py` 中把默认主状态块断言改为：
  - `G1.function_code == 4`
  - `G1.start_address == 3`
  - `G1.count == 12`
- 保留 `G6.start_address == 20`，但把它视为 legacy 兼容组。

**Step 2: 更新寄存器分组定义**

- 在 `register_groups.py` 中将 `G1` 改为统一状态块：
  - `start_address=3`
  - `count=12`
  - 描述改为“统一状态块”
- `G2` 和 `G6` 保留，但在注释或描述中标为 legacy / 兼容用途。

**Step 3: 更新解码器**

- 在 `register_decoder.py` 中让 `decode_group("G1")` 一次返回：
  - `ch1_temperature`
  - `ch2_temperature`
  - `ch1_open_circuit`
  - `ch2_open_circuit`
  - `ch1_raw_resistance`
  - `ch2_raw_resistance`
  - `ch1_fault_type`
  - `ch2_fault_type`
- `G2` 和 `G6` 的 legacy 解码保留，避免旧入口立即失效。

**Step 4: 更新快照字段归属**

- 在 `device_snapshot.py` 中，把 `G1` 对应字段扩展为温度、故障标志、原始电阻、故障类型。
- 保留 `G2` / `G6` 的映射，作为兼容读取时的回填入口。

**Step 5: 跑 Python 单元测试**

Run:

```powershell
cd PyModRTU
python -m pytest tests/test_register_groups.py tests/test_register_decoder.py tests/test_device_snapshot.py -q
```

Expected:

- `G1` 新结构相关断言通过
- `G2` / `G6` legacy 解码断言仍通过

**Step 6: Commit**

```bash
git add PyModRTU/models/register_groups.py PyModRTU/core/register_decoder.py PyModRTU/models/device_snapshot.py PyModRTU/tests/test_register_groups.py PyModRTU/tests/test_register_decoder.py PyModRTU/tests/test_device_snapshot.py
git commit -m "feat: decode unified RTD status block"
```

## Task 3: 会话控制去掉 G6 补读依赖

**Files:**
- Modify: `PyModRTU/core/session_controller.py`
- Modify: `PyModRTU/main.py`
- Test: `PyModRTU/tests/test_session_controller.py`

**Step 1: 先写失败测试**

- 删除或改写当前这两类行为测试：
  - `test_g1_open_state_requests_immediate_g6_refresh_when_fault_type_is_normal`
  - `test_g1_recovered_state_requests_immediate_g6_refresh_when_fault_type_is_stale`
- 改成新的断言：
  - 收到一次 `G1` 数据后，快照已经包含 `fault_type`
  - 不再触发 `request_group_refresh("G6")`

**Step 2: 精简 session controller**

- 在 `session_controller.py` 中删除对 `_refresh_fault_diagnostics_if_needed()` 的主流程依赖。
- 若该函数仅为 legacy 路径存在，可保留但不再由默认轮询调用；更推荐直接删除并同步清理引用。
- 确认 `refresh_groups(["G4"])` 等非故障诊断路径不受影响。

**Step 3: 清理主窗口里的过渡注释**

- 在 `PyModRTU/main.py` 中移除“重新渲染设备快照以更新故障类型显示（断线时显示未获取而不是类型更新中）”这类只服务于补读流程的注释。

**Step 4: 运行测试**

Run:

```powershell
cd PyModRTU
python -m pytest tests/test_session_controller.py -q
```

Expected:

- 不再存在依赖 `G6` 立即补读的断言
- 连接、配置写入、快照更新等其他测试继续通过

**Step 5: Commit**

```bash
git add PyModRTU/core/session_controller.py PyModRTU/main.py PyModRTU/tests/test_session_controller.py
git commit -m "refactor: remove G6 fault detail refresh dependency"
```

## Task 4: 调试页改成单帧状态渲染

**Files:**
- Modify: `PyModRTU/ui/debug_page.py`
- Modify: `PyModRTU/utils/status_texts.py`
- Test: `PyModRTU/tests/test_debug_page.py`
- Optional rename follow-up: `open_state_text` callers

**Step 1: 先写 UI 行为测试**

- 删除或改写依赖过渡态的断言：
  - `"断线(类型更新中)"`
  - `"断线(未获取)"`
- 新测试应改为：
  - 一次 `G1` 快照即可渲染明确故障类型
  - 故障标志为 `0` 时显示“正常”
  - 故障标志为 `1` 且故障类型为 `4` 时显示“ADC异常”

**Step 2: 调整调试页渲染逻辑**

- 在 `debug_page.py` 中移除 `_fault_type_pending_update()` 及其派生分支。
- `_format_fault_type()` 改为直接根据统一状态块中的故障标志与故障类型显示最终文本。
- `_has_display_fault()` 改为仅基于当前帧的故障标志 / 故障类型决定高亮。

**Step 3: 收敛文案**

- 在 `status_texts.py` 中确认 `fault_type_text()` 继续覆盖 `0~5`。
- 视是否同步改名决定：
  - 最小改动：保留 `open_state_text()`，但注释改成“故障标志文本”
  - 更彻底：重命名为 `fault_flag_text()`，并一起更新调用点

**Step 4: 运行测试**

Run:

```powershell
cd PyModRTU
python -m pytest tests/test_debug_page.py tests/test_status_texts.py -q
```

Expected:

- 不再出现“类型更新中/未获取”的过渡态断言
- 统一状态块的单帧显示测试通过

**Step 5: Commit**

```bash
git add PyModRTU/ui/debug_page.py PyModRTU/utils/status_texts.py PyModRTU/tests/test_debug_page.py PyModRTU/tests/test_status_texts.py
git commit -m "refactor: render fault details from unified status frame"
```

## Task 5: 兼容性回归与 legacy 保留策略

**Files:**
- Modify: `tests/host/modbus_app_test.c`
- Modify: `PyModRTU/tests/test_poller_thread.py`
- Modify: `PyModRTU/tests/test_register_decoder.py`

**Step 1: 补 legacy 回归测试**

- host 侧保留 `FC04 20~21` 用例，验证 legacy 地址仍可读。
- Python 侧保留：
  - `decode_group("G6")`
  - 直接读取 `G2`
- 明确这些测试的目的不是主流程，而是兼容旧调用。

**Step 2: 轮询线程回归**

- 在 `test_poller_thread.py` 中增加或调整一个案例：
  - `register_groups=["G1"]` 时一次返回 12 个寄存器
  - 数量不匹配时仍会清理 stale RX

**Step 3: 运行兼容测试**

Run:

```powershell
cd PyModRTU
python -m pytest tests/test_poller_thread.py tests/test_register_decoder.py -q
```

Expected:

- 主路径 `G1` 新长度通过
- legacy `G2` / `G6` 测试通过

**Step 4: Commit**

```bash
git add tests/host/modbus_app_test.c PyModRTU/tests/test_poller_thread.py PyModRTU/tests/test_register_decoder.py
git commit -m "test: keep legacy RTD register paths covered"
```

## Task 6: 文档与验证指南收口

**Files:**
- Modify: `Modbus协议与PyModRTU对齐总说明.md`
- Modify: `快速验证指南.md`
- Optional: `CLAUDE.md`

**Step 1: 更新主说明**

- 把“当前正式主路径”改成：
  - `FC04 3~14` 为主路径
  - `FC04 20~21` 为 legacy
- 把 `G1` / `G6` 的说明同步改成实施后状态。

**Step 2: 更新验证指南**

- 快速验证步骤改成一次读取统一状态块。
- 删除“先读 `7/8` 再补读 `20/21`”作为主验证路径的描述。

**Step 3: 跑最终测试集合**

Run:

```powershell
cd PyModRTU
python -m pytest -q
```

Expected:

- Python 测试全绿

Run:

```powershell
.test-temp/modbus_app_test.exe
```

Expected:

- host 侧测试全绿

**Step 4: Commit**

```bash
git add Modbus协议与PyModRTU对齐总说明.md 快速验证指南.md CLAUDE.md
git commit -m "docs: document unified RTD status block rollout"
```

## Risk Checklist

- 不要直接删除 `20/21`，先保留兼容镜像
- 不要在同一提交里同时重构校准页流程
- 不要把保持寄存器 `9~16` 的校准参数区和输入寄存器 `9~14` 的状态块语义混淆
- Python `G1` 长度从 `6` 变成 `12` 后，所有依赖计数的测试都要同步更新

## Acceptance Criteria

- 主站可通过一次 `FC04 3~14` 获取完整 RTD 状态
- Python 默认轮询不再依赖 `G6` 补读
- 调试页不再显示“类型更新中/未获取”这类过渡态
- `20/21` 在兼容期仍可读取到相同故障类型
- 文档、固件、Python 地址表三者一致
