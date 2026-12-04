$ErrorActionPreference = 'Stop'

$mainFile = Join-Path $PSScriptRoot 'main.c'
$headerFile = Join-Path $PSScriptRoot 'adc_chopper_measure.h'
$moduleFile = Join-Path $PSScriptRoot 'adc_chopper_measure.c'
$projectFile = Join-Path $PSScriptRoot 'KEIL\2CH3WRTD.uvprojx'

foreach ($file in @($mainFile, $headerFile, $moduleFile, $projectFile)) {
    if (-not (Test-Path $file)) {
        throw "required file not found: $file"
    }
}

$mainContent = Get-Content $mainFile -Raw
$headerContent = Get-Content $headerFile -Raw
$moduleContent = Get-Content $moduleFile -Raw
$projectContent = Get-Content $projectFile -Raw

$checks = @(
    @{ Name = 'main includes adc chopper measure header'; Target = 'main'; Pattern = '#include\s+"adc_chopper_measure\.h"' },
    @{ Name = 'main calls module init'; Target = 'main'; Pattern = 'ADC_ChopperMeasure_Init\s*\(\s*\)' },
    @{ Name = 'main polls calibrated module once per sample'; Target = 'main'; Pattern = 'ADC_ChopperMeasure_PollAllCalibrated\s*\(\s*sample_index\s*\)' },
    @{ Name = 'main keeps sample counter'; Target = 'main'; Pattern = '\+\+sample_index\s*;' },
    @{ Name = 'main still toggles status LED'; Target = 'main'; Pattern = 'LHL_GPIO_TogglePin\s*\(\s*APP_LED_PORT\s*,\s*APP_LED_PIN\s*\)' },
    @{ Name = 'main no longer owns RTD channel count macro'; Target = 'main'; Pattern = '#define\s+APP_RTD_CHANNEL_COUNT'; ShouldMatch = $false },
    @{ Name = 'main no longer owns measurement status enum'; Target = 'main'; Pattern = 'App_MeasureStatus_t'; ShouldMatch = $false },
    @{ Name = 'main no longer owns RTD channel struct'; Target = 'main'; Pattern = 'App_RtdChannel_t'; ShouldMatch = $false },
    @{ Name = 'main no longer owns RTD measurement struct'; Target = 'main'; Pattern = 'App_RtdMeasurement_t'; ShouldMatch = $false },
    @{ Name = 'main no longer owns RTD measure helper'; Target = 'main'; Pattern = 'APP_MeasureRtdChannel\s*\('; ShouldMatch = $false },
    @{ Name = 'main no longer owns RTD log helpers'; Target = 'main'; Pattern = 'APP_LogMeasurement\s*\(|APP_LogFailure\s*\('; ShouldMatch = $false },
    @{ Name = 'header declares module init'; Target = 'header'; Pattern = 'uint8_t\s+ADC_ChopperMeasure_Init\s*\(\s*void\s*\)' },
    @{ Name = 'header declares calibrated module poll'; Target = 'header'; Pattern = 'void\s+ADC_ChopperMeasure_PollAllCalibrated\s*\(\s*uint32_t\s+sample_index\s*\)' },
    @{ Name = 'project includes pt100 source file'; Target = 'project'; Pattern = '<FileName>pt100\.c</FileName>[\s\S]*<FilePath>\.\.\\pt100\.c</FilePath>' },
    @{ Name = 'module defines RTD channel count'; Target = 'module'; Pattern = '#define\s+APP_RTD_CHANNEL_COUNT\s+2U' },
    @{ Name = 'module defines combined ADC error mask'; Target = 'module'; Pattern = '#define\s+APP_ADC_ALL_ERROR_MASK' },
    @{ Name = 'module owns measurement status enum'; Target = 'module'; Pattern = 'typedef\s+enum\s*\{[\s\S]*APP_MEASURE_OK[\s\S]*APP_MEASURE_STEP1_TIMEOUT[\s\S]*APP_MEASURE_STEP2_TIMEOUT[\s\S]*APP_MEASURE_STEP1_ERROR[\s\S]*APP_MEASURE_STEP2_ERROR[\s\S]*\}\s*App_MeasureStatus_t\s*;' },
    @{ Name = 'module includes PT100 header'; Target = 'module'; Pattern = '#include\s+"PT100\.h"' },
    @{ Name = 'module owns RTD channel struct'; Target = 'module'; Pattern = 'typedef\s+struct\s*\{[\s\S]*const\s+char\s*\*\s*name\s*;[\s\S]*ADC_ID_t\s+adc_id\s*;[\s\S]*ADC_InitTypeDef\s+adc_init\s*;[\s\S]*step1_src0_channel[\s\S]*step2_src1_channel[\s\S]*error_mask[\s\S]*\}\s*App_RtdChannel_t\s*;' },
    @{ Name = 'module owns RTD measurement struct with temperature field'; Target = 'module'; Pattern = 'typedef\s+struct\s*\{[\s\S]*code1_raw[\s\S]*code2_raw[\s\S]*averaged_code[\s\S]*resistance_ohms[\s\S]*temperature_celsius[\s\S]*\}\s*App_RtdMeasurement_t\s*;' },
    @{ Name = 'module owns channel table'; Target = 'module'; Pattern = 'static\s+App_RtdChannel_t\s+g_rtd_channels\s*\[\s*APP_RTD_CHANNEL_COUNT\s*\]\s*=' },
    @{ Name = 'module exports init function'; Target = 'module'; Pattern = 'uint8_t\s+ADC_ChopperMeasure_Init\s*\(\s*void\s*\)' },
    @{ Name = 'module exports calibrated poll function'; Target = 'module'; Pattern = 'void\s+ADC_ChopperMeasure_PollAllCalibrated\s*\(\s*uint32_t\s+sample_index\s*\)' },
    @{ Name = 'module prints startup summary'; Target = 'module'; Pattern = 'Dual-IEXC Chopper Bring-up' },
    @{ Name = 'module initializes external reference'; Target = 'module'; Pattern = 'REF_InitStructure\.VREF\s*=\s*REF_INTERNAL_OFF\s*;[\s\S]*REF_InitStructure\.VDRIVE\s*=\s*REF_INTERNAL_OFF\s*;' },
    @{ Name = 'module deinitializes both ADCs'; Target = 'module'; Pattern = 'LHL_ADC_DeInit\s*\(\s*ADC_0\s*\)\s*;[\s\S]*LHL_ADC_DeInit\s*\(\s*ADC_1\s*\)\s*;' },
    @{ Name = 'module enables combined ADC error mask'; Target = 'module'; Pattern = 'LHL_ADC_ErrorConfig\s*\(\s*APP_ADC_ALL_ERROR_MASK\s*,\s*ENABLE\s*\)\s*;' },
    @{ Name = 'module measures all configured channels'; Target = 'module'; Pattern = 'for\s*\(\s*channel_index\s*=\s*0U\s*;\s*channel_index\s*<\s*APP_RTD_CHANNEL_COUNT\s*;\s*\+\+channel_index\s*\)' },
    @{ Name = 'module converts calibrated resistance to PT100 temperature'; Target = 'module'; Pattern = 'measurement->temperature_celsius\s*=\s*CalTemByRes\s*\(\s*measurement->resistance_ohms\s*\)' },
    @{ Name = 'module keeps raw calibrated and temperature success log format'; Target = 'module'; Pattern = 'CH=%s  RTD=%s%lu.%03luohm CAL_RTD=%s%lu.%03luohm TEMP=' },
    @{ Name = 'module no longer prints detailed success log fields by default'; Target = 'module'; Pattern = 'CH=%s C1=%08lx C2=%08lx AVG=%ld ERR=%08lx/%08lx'; ShouldMatch = $false },
    @{ Name = 'module keeps failure log format'; Target = 'module'; Pattern = 'ADC poll timeout|ADC error=%08lx' }
)

$missing = @()
foreach ($check in $checks) {
    $content = switch ($check.Target) {
        'main' { $mainContent }
        'header' { $headerContent }
        'module' { $moduleContent }
        'project' { $projectContent }
        default { throw "unknown target: $($check.Target)" }
    }

    $shouldMatch = $true
    if ($check.ContainsKey('ShouldMatch')) {
        $shouldMatch = [bool]$check.ShouldMatch
    }

    $isMatch = $content -match $check.Pattern
    if ($isMatch -ne $shouldMatch) {
        $missing += $check.Name
    }
}

if ($missing.Count -gt 0) {
    Write-Output 'CONFIG CHECK FAILED'
    foreach ($name in $missing) {
        Write-Output ("MISMATCH: {0}" -f $name)
    }
    exit 1
}

Write-Output 'CONFIG CHECK PASSED'
exit 0