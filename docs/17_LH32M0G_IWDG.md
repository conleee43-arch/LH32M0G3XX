# IWDG 驱动参考（独立看门狗 / 上电默认运行 / 低功耗协同）

> **说明**：覆盖 `lh32m0g3x_iwdg.h/.c` 的有效 API、LH32M0G3x 特有的**上电默认运行机制**、预分频与重载超时公式、单向永久锁机制、低功耗下看门狗行为及源码已知问题。
> **核对源码**：`Drivers/LHL/LH32M0G3x/inc/lh32m0g3x_iwdg.h`、`lib/lh32m0g3x_iwdg.c`、`Device/LH32M0G3x/lh32m0g3x.h` 及 `IWDG`、`PWR_DeepSleep_IWDG`、`RCC_Reset_Source` 例程。

---

## 1. 外设能力与选型边界

| 项目 | 规格说明 |
| :--- | :--- |
| **外设实例** | 单路独立看门狗：**`pIWDG`**（独立时钟源，不依赖系统时钟 HCLK/PCLK） |
| **时钟源与上电默认行为** | 时钟源固定为内部低速 RC **`LSI`（标称 32kHz）**。<br>**极关键芯片特性：上电复位后 IWDG 默认处于运行状态！** 默认 `PR = 0x7`（256 分频，125Hz），`RLR = 0x9C0`（2496），**若软件不做任何处理（既不 Stop 也不 Reload），约 `2496 / 125 ≈ 19.97 秒`（约 20 秒）后芯片自动复位！** |
| **分频与计数器范围** | 7 档预分频（`4 / 8 / 16 / 32 / 64 / 128 / 256`） + 12-bit 递减重载值（`0x000 ~ 0xFFF`，即 `0 ~ 4095`） |
| **超时周期覆盖范围** | 以标称 `LSI = 32kHz` 计：<br>- 最短：`PR=4, RLR=1` → `0.125 ms`<br>- 最长：`PR=256, RLR=4095` → **`32.768 秒`** |
| **启停与写保护机制** | ① 支持软件随时暂停 `LHL_IWDG_Stop()` 与恢复 `LHL_IWDG_Resume()`（未调用 `LHL_IWDG_Lock()` 前）；<br>② 支持硬件单向锁定 `LHL_IWDG_Lock()`：**一旦置位 `pIWDG->LOCK = 1`，`PR` / `RLR` / `EN` 永久不可改写，仅任意硬件复位可解除** |
| **低功耗行为** | **在 `Sleep`、`DeepSleep1`、`DeepSleep2` 模式下 LSI 保持运行，已开启的 IWDG 会继续倒计时并在超时后直接复位 MCU**（除非进入休眠前未锁定时主动 `LHL_IWDG_Stop()`，或由 LPTIM/RTC 周期唤醒喂狗） |
| **能力边界** | ① 无窗口模式、无提前唤醒中断（超期直接产生硬件复位并置位 `RCC_CSR.IWDGRSTF`）；② LSI 存在温漂与工艺误差，喂狗间隔务必预留至少 **25%~30% 安全余量** |

---

## 2. 硬依赖与资源清单

| 资源项 | 配置与说明 |
| :--- | :--- |
| **时钟源** | 内部 32kHz `LSI`（硬件默认运行，无需通过 `RCC_APBxPeriphClockCmd` 额外开启外设时钟） |
| **复位标志关联** | 发生看门狗复位后，可通过 `LHL_RCC_GetResetSource()` 检查 `.IWDGReset == SET` 或 `LHL_RCC_GetFlag(RCC_FLAG_IWDGRST) == SET` |
| **关键寄存器** | `pIWDG->KR`（键寄存器）、`pIWDG->PR`（分频）、`pIWDG->RLR`（12-bit 重载）、`pIWDG->SR`（`PVU`/`RVU` 更新忙标志）、`pIWDG->EN`（启停开关）、`pIWDG->LOCK`（单向锁） |
| **NVIC 中断 / 引脚 / DMA** | 均无占用 |

---

## 3. 精确 API、结构体与枚举速查

### 3.1 键值宏、标志宏与预分频枚举

| 分类 | 精确宏 / 枚举 | 数值 | 含义说明 |
| :--- | :--- | :---: | :--- |
| **键值宏 (`pIWDG->KR`)** | `KR_KEY_UNLOCK` | `0x5555` | 解锁 `PR` 与 `RLR` 寄存器写保护 |
| | `KR_KEY_RELOAD` | `0xAAAA` | 重装载计数器（喂狗）并恢复 `PR`/`RLR` 写保护 |
| | `KR_KEY_START` | `0xAAAA` | 与 `KR_KEY_RELOAD` 同值，`LHL_IWDG_Start()` 内部使用 |
| | `KR_KEY_ENABLE` | `0xCCCC` | 头文件中定义，但驱动库未实际使用（启停走 `pIWDG->EN`） |
| **状态标志宏 (`pIWDG->SR`)** | `IWDG_FLAG_PVU` | `0x0001` | 预分频值更新进行中（清零后才可再写 `PR`） |
| | `IWDG_FLAG_RVU` | `0x0002` | 重装载值更新进行中（清零后才可再写 `RLR`） |
| **校验宏** | `IS_IWDG_RELOAD(RELOAD)` | `<= 0xFFF` | 12-bit 有效范围 `0 ~ 4095` |
| **预分频枚举 (`IWDG_PRESCALER_t`)** | `IWDG_PRESCALER_4` | `0x00` | LSI / 4 = 8000 Hz（0.125 ms/tick，最大 0.512 s） |
| | `IWDG_PRESCALER_8` | `0x01` | LSI / 8 = 4000 Hz（0.25 ms/tick，最大 1.024 s） |
| | `IWDG_PRESCALER_16` | `0x02` | LSI / 16 = 2000 Hz（0.5 ms/tick，最大 2.048 s） |
| | `IWDG_PRESCALER_32` | `0x03` | LSI / 32 = 1000 Hz（1.0 ms/tick，最大 4.096 s） |
| | `IWDG_PRESCALER_64` | `0x04` | LSI / 64 = 500 Hz（2.0 ms/tick，最大 8.192 s） |
| | `IWDG_PRESCALER_128` | `0x05` | LSI / 128 = 250 Hz（4.0 ms/tick，最大 16.384 s） |
| | `IWDG_PRESCALER_256` | `0x06` | LSI / 256 = 125 Hz（8.0 ms/tick，最大 32.768 s） |

### 3.2 超时时间计算公式

$$T_{\text{timeout}} \text{ (s)} = \frac{\text{Prescaler} \times \text{Reload}}{f_{\text{LSI}}}$$

其中标称 $f_{\text{LSI}} = 32000\text{ Hz}$，$\text{Reload} \in [1, 4095]$。常用组合速查：
- **1 秒**：`IWDG_PRESCALER_32` + `Reload = 1000`
- **4 秒**：`IWDG_PRESCALER_32` + `Reload = 4000`
- **10 秒**：`IWDG_PRESCALER_256` + `Reload = 1250`
- **30 秒**：`IWDG_PRESCALER_256` + `Reload = 3750`

### 3.3 有效函数清单

```c
/* 启停与喂狗 */
LHL_StatusTypeDef LHL_IWDG_Stop(void);                                              /* 写 EN=0 暂停（已 Lock 则返回 LHL_ERROR） */
LHL_StatusTypeDef LHL_IWDG_Resume(void);                                            /* 写 EN=1 继续（不重装当前计数值） */
LHL_StatusTypeDef LHL_IWDG_Start(void);                                             /* 写 KR=0xAAAA 重装并置 EN=1 启动 */
void              LHL_IWDG_Reload(void);                                            /* 写 KR=0xAAAA 喂狗（Lock 后仍可正常喂狗） */

/* 参数配置与锁保护 */
LHL_StatusTypeDef LHL_IWDG_Unlock(void);                                            /* 写 KR=0x5555 解锁 PR/RLR 写入 */
void              LHL_IWDG_Lock(void);                                              /* 写 LOCK=1 永久锁定 PR/RLR/EN，仅复位可解 */
LHL_StatusTypeDef LHL_IWDG_SetPrescaler(IWDG_PRESCALER_t IWDG_Prescaler, uint32_t Timeout);
LHL_StatusTypeDef LHL_IWDG_SetReload(uint16_t Reload, uint32_t Timeout);
```

> **禁用符号警告**：
> 1. `IWDG_GetFlagStatus()` 在 `lh32m0g3x_iwdg.h:73` 中已被注释且未实现，**禁止调用**；如需查询同步忙标志请直接判断 `pIWDG->SR & IWDG_SR_PVU_Msk` 或 `pIWDG->SR & IWDG_SR_RVU_Msk`。
> 2. 枚举名全部为**全大写** `IWDG_PRESCALER_32` 等；`Example/LH32M0G3x/RCC_Reset_Source/main.c:63` 中遗留的驼峰写法 `IWDG_Prescaler_32` 是旧版宏名，在新头文件中**不存在**，切勿照抄！

---

## 4. 标准初始化流水线

```text
场景 A：调试 / 不需要看门狗的工程
  main() 首行立即调用 LHL_IWDG_Stop()          // 防止约 20 秒后默认看门狗自动复位

场景 B：量产启用自定义周期看门狗
  1. LHL_IWDG_Stop()                           // 停掉上电默认的 20s 看门狗
  2. LHL_IWDG_SetPrescaler(prescaler, LHL_NRM_TIMEOUT)  // 内部已调 Unlock 并等待 PVU==0
  3. LHL_IWDG_SetReload(reload, LHL_NRM_TIMEOUT)        // 内部已调 Unlock 并等待 RVU==0
  4. LHL_IWDG_Start()                          // 写入 0xAAAA 重载新参数并置 EN=1 启动
  5. [可选高安全等级] LHL_IWDG_Lock()          // 锁定 PR/RLR/EN，防止跑飞代码误关狗
  6. 主循环周期性调用 LHL_IWDG_Reload()         // 建议喂狗周期 <= 0.5 * T_timeout
```

---

## 5. 常用代码参考（基于 `Template_Minimal`）

### 5.1：标准看门狗初始化（自定义秒级超时，含可选永久锁定）

```c
/* 按目标秒数(1 ~ 32s)配置并启动 IWDG；lockAfterStart=ENABLE 时启用防误关单向锁 */
LHL_StatusTypeDef IWDG_Config_Seconds(uint32_t seconds, FunctionalState lockAfterStart)
{
    IWDG_PRESCALER_t psc;
    uint16_t         reload;

    if ((seconds == 0U) || (seconds > 32U))
    {
        return LHL_ERROR;
    }

    if (seconds <= 4U)
    {
        psc    = IWDG_PRESCALER_32;           /* 1000 Hz, 1ms/tick */
        reload = (uint16_t)(seconds * 1000U); /* <= 4000 */
    }
    else
    {
        psc    = IWDG_PRESCALER_256;          /* 125 Hz, 8ms/tick */
        reload = (uint16_t)(seconds * 125U);  /* <= 4000 */
    }

    if (LHL_IWDG_Stop() != LHL_OK)                                  { return LHL_ERROR; }
    if (LHL_IWDG_SetPrescaler(psc, LHL_NRM_TIMEOUT) != LHL_OK)      { return LHL_ERROR; }
    if (LHL_IWDG_SetReload(reload, LHL_NRM_TIMEOUT) != LHL_OK)      { return LHL_ERROR; }
    /* 等待 PR/RLR 异步同步到 LSI 时钟域后再重装启动（防首周期沿用旧值） */
    while ((pIWDG->SR & (IWDG_SR_PVU_Msk | IWDG_SR_RVU_Msk)) != 0U) {}
    if (LHL_IWDG_Start() != LHL_OK)                                 { return LHL_ERROR; }

    if (lockAfterStart == ENABLE)
    {
        LHL_IWDG_Lock(); /* 锁定后仅能 LHL_IWDG_Reload()，无法再 Stop 或改周期 */
    }
    return LHL_OK;
}
```

### 5.2：低功耗 DeepSleep2 + IWDG 协同（定时唤醒喂狗 / 异常卡死自复位）

```c
/* 组合原则：LPTIM1 周期 (如 5s) 严格小于 IWDG 超时 (如 10s)，醒来即喂狗 */
void IWDG_DeepSleep_DemoLoop(void)
{
    /* 初始化 10s 看门狗（若未锁定，也可在极长休眠前按业务需求 Stop/Resume） */
    if (IWDG_Config_Seconds(10U, DISABLE) != LHL_OK)
    {
        while (1) {}
    }

    /* 此处配置好 LPTIM1(5s) 或 EXTI 唤醒源及 LHL_PWR_SetPowerMode(PWR_MODE_DEEP_SLEEP_2) */
    while (1)
    {
        LHL_IWDG_Reload();          /* 休眠前先喂饱 */
        LHL_PWR_EnterSleep();       /* DeepSleep2 期间 IWDG 仍以 LSI 计数 */
        LHL_IWDG_Reload();          /* 正常唤醒后立刻喂狗，若唤醒源失效则 10s 内自动复位 */
        /* 执行周期采样/上报业务... */
    }
}
```

---

## 6. 与其他外设的配合方式

| 组合方向 | 对接外设 | 硬件连接 / 协作方式 | 注意事项 |
| :--- | :--- | :--- | :--- |
| **IWDG + RCC** | `RCC` | 复位重启后在 `main()` 入口调用 `LHL_RCC_GetResetSource()`，检查 `.IWDGReset == SET` 以记录看门狗异常重启日志或进入安全恢复分支 | `LHL_RCC_GetResetSource()` 读完会自动清空复位标志，必须在开机第一时间调用并缓存结果 |
| **IWDG + PWR** | `PWR` + `LPTIM`/`RTC` | ① **持续看护方案**：保持 IWDG 运行，用 `LPTIM1`/`RTC` 以 `< 0.5 * T_timeout` 周期唤醒喂狗；<br>② **超长休眠方案**：若休眠时间超过 32.7s 且未调用 `LHL_IWDG_Lock()`，可在 `LHL_PWR_EnterSleep()` 前调用 `LHL_IWDG_Stop()`，唤醒后 `LHL_IWDG_Start()` | 若已调用 `LHL_IWDG_Lock()`，则无法 Stop，休眠最长时间绝对不能超过 32s |
| **IWDG + Flash/EEPROM 擦写** | `FLASH` / `EEPROM` | 长耗时批量擦写前先执行一次 `LHL_IWDG_Reload()`，并在循环每页擦写间隙喂狗 | 切勿在写保护超时或长时间阻塞轮询中漏喂狗 |

---

## 7. 常见坑点与参考例程索引

### 7.1 已知问题与注意事项

1. **上电默认开启 20 秒复位（头号新手坑）**：LH32M0G3x 与 STM32 不同，**上电后 IWDG 默认已经运行**（`PR=256, RLR=0x9C0 ≈ 20s`）。任何不使用看门狗的工程，必须在 `main()` 第一行调用 `LHL_IWDG_Stop()`，否则程序跑 20 秒就会莫名重启！
2. **`SetPrescaler` / `SetReload` 写入后未等待 `PVU`/`RVU` 清零**：看 `lh32m0g3x_iwdg.c:138-141` 与 `169-172` 行，库函数在写完 `pIWDG->PR` / `pIWDG->RLR` 后把等待 `PVU`/`RVU` 复位的循环注释掉了。如果紧接着立刻调用 `LHL_IWDG_Start()`（写 `0xAAAA`），新分频/重载值可能尚未跨时钟域同步到 32kHz LSI 域，导致**第一个看门狗周期仍按旧参数计时**！高可靠应用建议在 `LHL_IWDG_Start()` 前加一句 `while (pIWDG->SR & (IWDG_SR_PVU_Msk | IWDG_SR_RVU_Msk)) {}`（见第 5.1 节）。
3. **`LHL_IWDG_Resume()` 不会喂狗**：源码 `lh32m0g3x_iwdg.c:38-49` 中 `LHL_IWDG_Resume()` 只写 `pIWDG->EN = 1`，**不写 `0xAAAA` 重载计数器**，计数器会接着暂停前的剩余值继续倒数；若希望恢复时重新满额计时，请用 **`LHL_IWDG_Start()`**（先写 `KR=0xAAAA` 再写 `EN=1`）。
4. **`LHL_IWDG_Lock()` 不可逆且导致修改 API 返回 `LHL_ERROR`**：调用 `LHL_IWDG_Lock()` 后，`LHL_IWDG_Stop()`、`Resume()`、`Start()`、`Unlock()`、`SetPrescaler()`、`SetReload()` 全部都会因 `pIWDG->LOCK & IWDG_LOCK_IWDG_LOCK_Msk` 直接返回 `LHL_ERROR`，只有 `LHL_IWDG_Reload()` 仍可正常喂狗。
5. **官方例程 `RCC_Reset_Source` 的枚举拼写错误**：`Example/LH32M0G3x/RCC_Reset_Source/main.c:63` 写了 `IWDG_Prescaler_32`，但 `lh32m0g3x_iwdg.h:37` 定义的是全大写 **`IWDG_PRESCALER_32`**；编写代码时一律以头文件全大写枚举为准。
6. **在中断里喂狗的反模式**：虽然 `PWR_DeepSleep_IWDG` 演示了在按键 EXTI 中断中喂狗，但实际产品应尽量在**主循环健康检查点**喂狗（避免主循环已死锁而定时器中断仍在盲目喂狗）。

### 7.2 仓库原始参考例程索引

| 例程目录（`Example/LH32M0G3x/`） | 验证场景 | 核心参考价值 |
| :--- | :--- | :--- |
| `IWDG` | 4 秒周期看门狗超时自动复位 | 停默认狗 → 设分频/重载 → 启动的基本流程 |
| `PWR_DeepSleep_IWDG` | DeepSleep2 下 10 秒看门狗与按键唤醒喂狗 | 验证 DeepSleep 期间 IWDG 持续计数与唤醒喂狗 |
| `RCC_Reset_Source` | 捕获 `IWDGReset` / `SFTReset` / `PINReset` / `PORReset` | 结合 RCC 识别看门狗复位源（注意其中 `IWDG_Prescaler_32` 大小写坑） |
| `Template_Minimal` | 最小启动模板 | `main()` 入口首行 `LHL_IWDG_Stop()` 标准约定 |
