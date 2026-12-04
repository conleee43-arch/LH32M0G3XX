# High REF 3WRTD Implementation Plan

> **For Claude:** REQUIRED SUB-SKILL: Use superpowers:executing-plans to implement this plan task-by-task.

**Goal:** Add a single-channel high-side reference 3-wire RTD measurement example to `High_REF3WRTD`.

**Architecture:** Create a local `rtd` module for the high-side hardware topology and keep it independent from the Modbus/NVR layers in `2CH3WRTD_Modbus`. Reuse the PT100 resistance-to-temperature table, but replace the dual-channel low-side chopper flow with one fixed dual-IEXC route.

**Tech Stack:** LH32M0G3x LHL drivers, Keil uVision project XML, C host tests for pure RTD calculation logic.

---

### Task 1: Host Test for RTD Pure Logic

**Files:**
- Create: `Example/LH32M0G3x/High_REF3WRTD/tests/host/high_ref_rtd_measurement_test.c`
- Create: `Example/LH32M0G3x/High_REF3WRTD/tests/host/run_host_tests_clang.ps1`
- Create: `Example/LH32M0G3x/High_REF3WRTD/tests/host/lh32m0xx_lhl.h`
- Test target: `Example/LH32M0G3x/High_REF3WRTD/rtd/rtd_measurement.c`

**Step 1: Write failing tests**

Test:
- Channel count is one.
- Reference resistor is 2210 ohms.
- Full-scale positive bipolar code at PGA 1 maps to 2210 ohms.
- Half-scale positive bipolar code at PGA 1 maps to 1105 ohms.
- The fixed route is `IEXC0=AIN4`, `IEXC1=AIN5`, both `250uA`.

**Step 2: Run test to verify it fails**

Run: `powershell -ExecutionPolicy Bypass -File Example\LH32M0G3x\High_REF3WRTD\tests\host\run_host_tests_clang.ps1`

Expected: fail because `rtd_measurement.h/.c` do not exist yet.

### Task 2: RTD Module

**Files:**
- Create: `Example/LH32M0G3x/High_REF3WRTD/rtd/rtd_measurement.h`
- Create: `Example/LH32M0G3x/High_REF3WRTD/rtd/rtd_measurement.c`
- Create: `Example/LH32M0G3x/High_REF3WRTD/rtd/pt100.h`
- Create: `Example/LH32M0G3x/High_REF3WRTD/rtd/pt100.c`

**Implementation:**
- Fixed hardware route: ADC0 measures `AIN0 - AIN1`.
- Fixed excitation: `IEXC0=AIN4`, `IEXC1=AIN5`, both `EXC_CURRENT_250uA`.
- External reference: internal VREF/VDRIVE off, ADC reference `ADC_REF_REFP_to_REFN`.
- `RREF=2210.0f`; computed reference value `1105.0f`.
- Preserve startup extended settling and dummy read.
- Log normal measurement and fault details.

**Step 1:** Copy PT100 table and API from `2CH3WRTD_Modbus/rtd`.

**Step 2:** Implement high-side single-channel RTD init and polling.

**Step 3:** Run host tests and keep them green.

### Task 3: UART1 Log Module

**Files:**
- Create: `Example/LH32M0G3x/High_REF3WRTD/log/log.h`
- Create: `Example/LH32M0G3x/High_REF3WRTD/log/log.c`

**Implementation:**
- Configure UART1 at `115200-8N1`.
- RX: `P1.0` with `GPIO1_0_AF_SIN1`.
- TX: `P1.1` with `GPIO1_1_AF_SOUT1`.
- Send logs through `pUART1`.

### Task 4: Main Loop Integration

**Files:**
- Modify: `Example/LH32M0G3x/High_REF3WRTD/main.c`

**Implementation:**
- Remove template UART0 config and heartbeat prints.
- Initialize clock, LED, UART1 log, RTD measurement.
- Loop: `RtdMeasurement_Poll()`, toggle LED, delay.
- Leave analog pins unconfigured as digital GPIO.

### Task 5: Keil Project Integration

**Files:**
- Modify: `Example/LH32M0G3x/High_REF3WRTD/KEIL/High_REF3WRTD.uvprojx`

**Implementation:**
- Add project groups for `rtd` and `log`.
- Include `pt100.c`, `rtd_measurement.c`, and `log.c`.
- Keep include path `..\` so `rtd/...` and `log/...` headers resolve.

### Task 6: Verification

**Run:**
- `powershell -ExecutionPolicy Bypass -File Example\LH32M0G3x\High_REF3WRTD\tests\host\run_host_tests_clang.ps1`
- XML/file checks for Keil project membership and required route macros.

**Expected:**
- Host tests pass.
- Keil project lists the new RTD and log source files.
- Static checks find `ADC0_AINP_AIN0`, `ADC0_AINM_AIN1`, `EXC_CURRENT_AIN4`, `EXC_CURRENT_AIN5`, `EXC_CURRENT_250uA`, `pUART1`, `GPIO1_0_AF_SIN1`, and `GPIO1_1_AF_SOUT1`.
