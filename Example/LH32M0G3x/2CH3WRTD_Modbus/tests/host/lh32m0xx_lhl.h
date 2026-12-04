/******************************************************************************
 * Host-only LHL stub extension.
 *
 * This header intentionally shadows the firmware lh32m0xx_lhl.h during host
 * tests. It reuses the existing NVR_HOST_TEST config stub from the project and
 * only appends the ADC/SysTick pieces needed by rtd_measurement host tests.
 ******************************************************************************/

#ifndef TESTS_HOST_LH32M0XX_LHL_H
#define TESTS_HOST_LH32M0XX_LHL_H

#include "../../lh32m0g3x_lhl_config.h"

#ifdef __cplusplus
extern "C" {
#endif

#ifndef __NOP
#define __NOP() ((void)0)
#endif

#ifndef LHL_TICK_PRIO_LOWEST
#define LHL_TICK_PRIO_LOWEST 0U
#endif

typedef FlagStatus ITStatus;

typedef enum {
    ADC_0 = 1u,
    ADC_1 = 2u
} ADC_ID_t;

typedef enum {
    REF_INTERNAL_2P5V = 0u,
    REF_INTERNAL_2P048V,
    REF_INTERNAL_1P25V,
    REF_INTERNAL_4P096V,
    REF_INTERNAL_OFF
} REF_VOLTAGE_t;

typedef struct {
    REF_VOLTAGE_t VREF;
    FunctionalState VREF_Boost;
    REF_VOLTAGE_t VDRIVE;
    FunctionalState VDRIVE_Boost;
} REF_InitTypeDef;

typedef enum {
    ADC_MODE_IDLE = 0u,
    ADC_MODE_CONTINUOUS_CONVERSION,
    ADC_MODE_SINGLE_CONVERSION
} ADC_MODE_t;

typedef enum {
    ADC_TRIGGER_SOFTWARE = 0u,
    ADC_TRIGGER_HARDWARE
} ADC_TRIGGER_t;

typedef enum {
    ADC_CODE_UNIPOLAR = 0u,
    ADC_CODE_BIPOLAR
} ADC_CODE_t;

typedef enum {
    ADC_REF_REFP_to_REFN = 0u,
    ADC_REF_EXTREFP_to_EXTREFN,
    ADC_REF_REFP_to_AVSS,
    ADC_REF_VDRIVE_to_AVSS
} ADC_REF_SELECT_t;

typedef enum {
    ADC_PGA_GAIN_1 = 0u,
    ADC_PGA_GAIN_2,
    ADC_PGA_GAIN_4,
    ADC_PGA_GAIN_8,
    ADC_PGA_GAIN_16,
    ADC_PGA_GAIN_32,
    ADC_PGA_GAIN_64,
    ADC_PGA_GAIN_128,
    ADC_PGA_BYPASS
} ADC_PGA_t;

typedef enum {
    ADC0_AINP_AIN0 = 0x00u,
    ADC0_AINP_AIN1,
    ADC0_AINP_AIN2,
    ADC0_AINP_AIN3,
    ADC0_AINP_AIN4,
    ADC0_AINP_AIN5,
    ADC0_AINP_AIN6,
    ADC0_AINP_AIN7,
    ADC0_AINP_AIN8
} ADC0_AINP_CHANNEL_t;

typedef enum {
    ADC0_AINM_AIN0 = 0x00u,
    ADC0_AINM_AIN1,
    ADC0_AINM_AIN2,
    ADC0_AINM_AIN3,
    ADC0_AINM_AIN4,
    ADC0_AINM_AIN5,
    ADC0_AINM_AIN6,
    ADC0_AINM_AIN7,
    ADC0_AINM_AIN8
} ADC0_AINM_CHANNEL_t;

typedef enum {
    ADC1_AINP_AIN0 = 0x00u,
    ADC1_AINP_AIN1,
    ADC1_AINP_AIN2,
    ADC1_AINP_AIN3,
    ADC1_AINP_AIN4,
    ADC1_AINP_AIN5,
    ADC1_AINP_AIN6,
    ADC1_AINP_AIN7,
    ADC1_AINP_AIN8,
    ADC1_AINP_AIN9,
    ADC1_AINP_AIN10
} ADC1_AINP_CHANNEL_t;

typedef enum {
    ADC1_AINM_AIN0 = 0x00u,
    ADC1_AINM_AIN1,
    ADC1_AINM_AIN2,
    ADC1_AINM_AIN3,
    ADC1_AINM_AIN4,
    ADC1_AINM_AIN5,
    ADC1_AINM_AIN6,
    ADC1_AINM_AIN7,
    ADC1_AINM_AIN8,
    ADC1_AINM_AIN9,
    ADC1_AINM_AIN10
} ADC1_AINM_CHANNEL_t;

typedef enum {
    ADC_SPS_7813 = 0u,
    ADC_SPS_3906,
    ADC_SPS_1953,
    ADC_SPS_977,
    ADC_SPS_488,
    ADC_SPS_244,
    ADC_SPS_122,
    ADC_SPS_61,
    ADC_SPS_60,
    ADC_SPS_30,
    ADC_SPS_15,
    ADC_SPS_50 = 16u,
    ADC_SPS_25,
    ADC_SPS_12P5
} ADC_DATA_RATE_t;

typedef struct {
    ADC_MODE_t Mode;
    ADC_TRIGGER_t Trigger;
    uint8_t AINP;
    uint8_t AINM;
    ADC_PGA_t PGA;
    ADC_DATA_RATE_t FS;
    ADC_CODE_t Code;
    ADC_REF_SELECT_t ReferenceSelect;
    FunctionalState REF_BUFP;
    FunctionalState REF_BUFM;
    FunctionalState REF_Precharge;
    uint8_t Reserved;
    float Reference;
} ADC_InitTypeDef;

typedef enum {
    EXC_CURRENT_0uA = 0u,
    EXC_CURRENT_50uA,
    EXC_CURRENT_100uA,
    EXC_CURRENT_150uA,
    EXC_CURRENT_200uA,
    EXC_CURRENT_250uA
} IEXC_RANGE_t;

typedef enum {
    EXC_CURRENT_SRC0 = 1u,
    EXC_CURRENT_SRC1 = 2u,
    EXC_CURRENT_DUAL = 3u
} IEXC_SOURCE_t;

typedef enum {
    EXC_CURRENT_AIN2 = 2u,
    EXC_CURRENT_AIN3 = 3u,
    EXC_CURRENT_AIN4 = 4u,
    EXC_CURRENT_AIN5 = 5u
} IEXC_CHANNEL_t;

typedef struct {
    volatile uint32_t ERROR_STATUS;
} ADC_SUBSYS_TypeDef;

extern ADC_SUBSYS_TypeDef* const pADC;

#define ADC1_ERROR_COMP_UV ((uint32_t)0x4000)
#define ADC1_ERROR_COMP_OV ((uint32_t)0x2000)
#define ADC1_ERROR_AINP_OV ((uint32_t)0x1000)
#define ADC1_ERROR_AINP_UV ((uint32_t)0x0800)
#define ADC1_ERROR_AINM_OV ((uint32_t)0x0400)
#define ADC1_ERROR_AINM_UV ((uint32_t)0x0200)
#define ADC1_ERROR_PGA_OV  ((uint32_t)0x0100)
#define ADC0_ERROR_COMP_UV ((uint32_t)0x0080)
#define ADC0_ERROR_COMP_OV ((uint32_t)0x0040)
#define ADC0_ERROR_AINP_OV ((uint32_t)0x0020)
#define ADC0_ERROR_AINP_UV ((uint32_t)0x0010)
#define ADC0_ERROR_AINM_OV ((uint32_t)0x0008)
#define ADC0_ERROR_AINM_UV ((uint32_t)0x0004)
#define ADC0_ERROR_PGA_OV  ((uint32_t)0x0002)
#define ADC_ERROR_MEM_CRC  ((uint32_t)0x0001)

LHL_StatusTypeDef LHL_SysTick_Init(uint32_t priority);
void LHL_Delay(uint32_t delay_ms);
LHL_StatusTypeDef LHL_REF_Init(REF_InitTypeDef* init);
LHL_StatusTypeDef LHL_ADC_Init(ADC_ID_t adc, ADC_InitTypeDef* init);
void LHL_ADC_DeInit(ADC_ID_t adc);
void LHL_ADC_ErrorConfig(uint32_t adc_errs, FunctionalState new_state);
void LHL_ADC_StopExcitationCurrent(IEXC_SOURCE_t source);
void LHL_ADC_StartExcitationCurrent(IEXC_SOURCE_t source, IEXC_RANGE_t range, IEXC_CHANNEL_t channel);
void LHL_ADC_Start(ADC_ID_t adc);
LHL_StatusTypeDef LHL_ADC_PollForConversion(ADC_ID_t adc, uint32_t timeout);
uint32_t LHL_ADC_GetData(ADC_ID_t adc);
float LHL_ADC_GetVoltage(uint32_t raw_data, ADC_InitTypeDef* init);

#ifdef __cplusplus
}
#endif

#endif /* TESTS_HOST_LH32M0XX_LHL_H */
