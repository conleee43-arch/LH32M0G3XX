# CLAUDE.md - 项目协作说明

## 1. 项目现况

本目录是一个双通道 RTD 测量示例工程，包含两部分：

- 嵌入式固件：`rtd/`、`Modbus_port/`、`main.c`
- PyModRTU 上位机：`PyModRTU/`

当前应以代码作为唯一真实来源，重点文件如下：

- 固件协议：`Modbus_port/modbus_app.h`、`Modbus_port/modbus_app.c`
- NVR 持久化：`nvr/nvr_params.h`、`nvr/nvr_params.c`
- RTD -> Modbus 同步：`rtd/rtd_protocol_adapter.c`
- RTD 测量与断线判断：`rtd/rtd_measurement.c`
- 工程链接与保留区：`KEIL/2CH3WRTD_Modbus_nvr.sct`
- 上位机寄存器分组：`PyModRTU/models/register_groups.py`
- 上位机解码：`PyModRTU/core/register_decoder.py`
- 上位机主界面：`PyModRTU/main.py`

## 2. 常用命令

### 2.1 KEIL 工程

| 操作 | 命令 | 说明 |
|------|------|------|
| 打开工程 | `KEIL\\2CH3WRTD_Modbus.uvprojx` | 使用 KEIL MDK 打开 |
| 编译 | `F7` | 构建整个工程 |
| 命令行编译 | `C:\\Keil_v5\\UV4\\UV4.exe -b .\\KEIL\\2CH3WRTD_Modbus.uvprojx` | 当前可在命令行全量构建 |
| 烧录 | `F8` | 下载到目标板 |

### 2.2 Host 测试

| 操作 | 命令 | 说明 |
|------|------|------|
| 运行固件 host tests | `powershell -ExecutionPolicy Bypass -File .\\tests\\host\\run_host_tests_clang.ps1` | 当前基线包含 `modbus_app` / `modbus_rtu` / `nvr_params` / `rtd_calibrate` / `modbus_port_real` |

### 2.3 PyModRTU 上位机

| 操作 | 命令 | 说明 |
|------|------|------|
| 安装依赖 | `cd PyModRTU && pip install -r requirements.txt` | 安装 Python 依赖 |
| 启动上位机 | `cd PyModRTU && python main.py` | 启动当前 GUI |
| 运行全部测试 | `cd PyModRTU && python -m pytest tests -q` | 当前基线为 `101 passed` |
| 运行调试页测试 | `cd PyModRTU && python -m pytest tests/test_debug_page.py -q` | 当前基线为 `22 passed` |

<p style="color:red"><strong>协议冲突：</strong><code>python -m PyModRTU</code> 不是当前有效启动方式；包内没有 <code>PyModRTU.__main__</code>。</p>

## 3. 当前 Modbus 关键地址

### 3.1 输入寄存器（FC04）

| 地址 | 内容 |
|------|------|
| `3-4` | CH1 温度 |
| `5-6` | CH2 温度 |
| `7` | CH1 断线标志 |
| `8` | CH2 断线标志 |
| `9-10` | CH1 原始电阻寄存器槽位 |
| `11-12` | CH2 原始电阻寄存器槽位 |
| `20` | CH1 详细故障类型 |
| `21` | CH2 详细故障类型 |
| `22-25` | 保留，当前固定为 `0` |

### 3.2 保持寄存器（FC03 / FC06 / FC10）

| 地址 | 内容 |
|------|------|
| `0` | 从机地址 |
| `1` | 波特率编码 |
| `2` | 校验编码 |
| `9-10` | CH1 `K` |
| `11-12` | CH1 `B` |
| `13-14` | CH2 `K` |
| `15-16` | CH2 `B` |
| `17` | 保存命令，写 `1` 生效 |

<p style="color:red"><strong>协议提示：</strong><code>PyModRTU/ui/calibration_page.py</code> 的 <code>100Ω/200Ω 写入</code> 按钮只做本地捕获；真正写入固件的是 <code>9~16</code> 四个 float 校准参数区，保存地址是 <code>17</code>。</p>

## 4. 目录结构

```text
2CH3WRTD_Modbus/
├── KEIL/                         # KEIL 工程文件
├── Modbus_port/                  # Modbus RTU 从站协议
├── nvr/                          # NVR 参数持久化驱动
├── PyModRTU/                     # Python 上位机
│   ├── core/
│   ├── models/
│   ├── tests/
│   └── ui/
├── rtd/                          # RTD 测量与校准
├── tests/host/                   # clang-cl 主机侧回归测试
├── CLAUDE.md
├── Modbus验证报文说明.md
└── 快速验证指南.md
```

## 5. 协作注意事项

- 修改 `.c/.h` 前先阅读原文件，不要猜测接口。
- `lh32m0xx_lhl.h` 属于芯片驱动头文件，默认视为只读。
- 当前寄存器说明请优先参考 `Modbus验证报文说明.md` 和 `PyModRTU/2CH3WRTD_Modbus Modbus 寄存器与上位机校准说明.md`。
- NVR 保留区由 `KEIL/2CH3WRTD_Modbus_nvr.sct` 固定为 `Page 28-29 (0x0801C000-0x0801DFFF)`，不要把应用代码重新扩回这 8 KB。
- 若文档与代码不一致，以代码为准，并在文档中显式标出冲突点。
