#ifndef HOST_LH32M0XX_LHL_H
#define HOST_LH32M0XX_LHL_H

#include <stdint.h>

#define GPIO_PIN_0 ((uint32_t)0x0001U)
#define GPIO_PIN_1 ((uint32_t)0x0002U)

#define GPIO_MODE_INPUT 0U
#define GPIO_MODE_OUTPUT_PP 1U
#define GPIO_CURRENT_4mA 0U
#define GPIO_NOPULL 0U
#define GPIOx_AF_GPIO 0U
#define GPIO1_0_AF_SIN1 5U
#define GPIO1_1_AF_SOUT1 5U

#define LHL_OK 0U
#define LHL_ERROR 1U
#define LHL_TIMEOUT 2U
#define LHL_MAX_TIMEOUT 6000000UL
#define LHL_TICK_PRIO_LOWEST 0U

#define ADC_ERROR_MEM_CRC ((uint32_t)0x0001U)
#define ADC0_ERROR_PGA_OV ((uint32_t)0x0002U)
#define ADC0_ERROR_AINM_UV ((uint32_t)0x0004U)
#define ADC0_ERROR_AINM_OV ((uint32_t)0x0008U)
#define ADC0_ERROR_AINP_UV ((uint32_t)0x0010U)
#define ADC0_ERROR_AINP_OV ((uint32_t)0x0020U)

typedef uint32_t LHL_StatusTypeDef;
typedef enum { DISABLE = 0U, ENABLE = 1U } FunctionalState;

typedef enum {
    ADC_0 = 1U,
    ADC_1 = 2U
} ADC_ID_t;

typedef enum {
    REF_INTERNAL_2P5V = 0U,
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
    ADC_MODE_IDLE = 0U,
    ADC_MODE_CONTINUOUS_CONVERSION,
    ADC_MODE_SINGLE_CONVERSION
} ADC_MODE_t;

typedef enum {
    ADC_TRIGGER_SOFTWARE = 0U,
    ADC_TRIGGER_HARDWARE
} ADC_TRIGGER_t;

typedef enum {
    ADC_CODE_UNIPOLAR = 0U,
    ADC_CODE_BIPOLAR
} ADC_CODE_t;

typedef enum {
    ADC_REF_REFP_to_REFN = 0U,
    ADC_REF_EXTREFP_to_EXTREFN,
    ADC_REF_REFP_to_AVSS,
    ADC_REF_VDRIVE_to_AVSS
} ADC_REF_SELECT_t;

typedef enum {
    ADC_PGA_GAIN_1 = 0U,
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
    ADC0_AINP_AIN0 = 0x00U,
    ADC0_AINP_AIN1,
    ADC0_AINP_AIN2,
    ADC0_AINP_AIN3,
    ADC0_AINP_AIN4,
    ADC0_AINP_AIN5,
    ADC0_AINP_AIN6,
    ADC0_AINP_AIN7,
    ADC0_AINP_AIN8,
    ADC0_AINP_AIN9,
    ADC0_AINP_AIN10,
    ADC0_AINP_AIN11,
    ADC0_AINP_AVSS = 0x10U,
    ADC0_AINP_REFP
} ADC0_AINP_CHANNEL_t;

typedef enum {
    ADC0_AINM_AIN0 = 0x00U,
    ADC0_AINM_AIN1,
    ADC0_AINM_AIN2,
    ADC0_AINM_AIN3,
    ADC0_AINM_AIN4,
    ADC0_AINM_AIN5,
    ADC0_AINM_AIN6,
    ADC0_AINM_AIN7,
    ADC0_AINM_AIN8,
    ADC0_AINM_AIN9,
    ADC0_AINM_AIN10,
    ADC0_AINM_AIN11,
    ADC0_AINM_AVSS = 0x10U,
    ADC0_AINM_REFP
} ADC0_AINM_CHANNEL_t;

typedef enum {
    ADC_SPS_7813 = 0U,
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
    ADC_SPS_50 = 16U,
    ADC_SPS_25,
    ADC_SPS_12P5,
    ADC_SPS_10 = 24U,
    ADC_SPS_5,
    ADC_SPS_2P5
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
    EXC_CURRENT_0uA = 0U,
    EXC_CURRENT_50uA,
    EXC_CURRENT_100uA,
    EXC_CURRENT_150uA,
    EXC_CURRENT_200uA,
    EXC_CURRENT_250uA,
    EXC_CURRENT_300uA,
    EXC_CURRENT_350uA,
    EXC_CURRENT_400uA,
    EXC_CURRENT_450uA,
    EXC_CURRENT_500uA,
    EXC_CURRENT_600uA,
    EXC_CURRENT_700uA,
    EXC_CURRENT_800uA,
    EXC_CURRENT_900uA,
    EXC_CURRENT_1000uA
} IEXC_RANGE_t;

typedef enum {
    EXC_CURRENT_SRC0 = 1U,
    EXC_CURRENT_SRC1 = 2U,
    EXC_CURRENT_DUAL = 3U
} IEXC_SOURCE_t;

typedef enum {
    EXC_CURRENT_AIN2 = 2U,
    EXC_CURRENT_AIN3 = 3U,
    EXC_CURRENT_AIN4 = 4U,
    EXC_CURRENT_AIN5 = 5U,
    EXC_CURRENT_AIN7 = 7U,
    EXC_CURRENT_AIN8 = 8U,
    EXC_CURRENT_AIN10 = 10U,
    EXC_CURRENT_AIN11 = 11U
} IEXC_CHANNEL_t;

typedef struct {
    uint32_t Pin;
    uint32_t Mode;
    uint32_t Current;
    uint32_t Pull;
    FunctionalState SchmittTrigger;
    uint32_t Alternate;
} GPIO_InitTypeDef;

typedef struct {
    uint32_t UART_BaudRate;
    uint32_t UART_WordLength;
    uint32_t UART_StopBits;
    uint32_t UART_Parity;
} UART_InitTypeDef;

typedef struct {
    uint32_t ERROR_STATUS;
} ADC_TypeDef;

typedef struct {
    uint32_t dummy;
} GPIO_TypeDef;

typedef struct {
    uint32_t dummy;
} UART_TypeDef;

extern ADC_TypeDef* const pADC;
extern GPIO_TypeDef* const pGPIO1;
extern UART_TypeDef* const pUART1;

LHL_StatusTypeDef LHL_REF_Init(REF_InitTypeDef* init);
LHL_StatusTypeDef LHL_ADC_Init(ADC_ID_t adc, ADC_InitTypeDef* init);
void LHL_ADC_DeInit(ADC_ID_t adc);
void LHL_ADC_ErrorConfig(uint32_t errors, FunctionalState state);
void LHL_ADC_StartExcitationCurrent(IEXC_SOURCE_t source, IEXC_RANGE_t range, IEXC_CHANNEL_t channel);
void LHL_ADC_StopExcitationCurrent(IEXC_SOURCE_t source);
void LHL_ADC_Start(ADC_ID_t adc);
LHL_StatusTypeDef LHL_ADC_PollForConversion(ADC_ID_t adc, uint32_t timeout);
uint32_t LHL_ADC_GetData(ADC_ID_t adc);
float LHL_ADC_GetVoltage(const uint32_t raw_data, ADC_InitTypeDef* init);
LHL_StatusTypeDef LHL_SysTick_Init(uint32_t priority);
void LHL_Delay(uint32_t ms);
void LHL_Delay_uS(uint32_t us);
void LHL_IWDG_Stop(void);
void LHL_GPIO_Init(GPIO_TypeDef* gpio, GPIO_InitTypeDef* init);
void LHL_GPIO_SetPins(GPIO_TypeDef* gpio, uint32_t pins);
void LHL_GPIO_TogglePin(GPIO_TypeDef* gpio, uint32_t pins);
void LHL_UART_SendData(UART_TypeDef* uart, uint8_t data);
LHL_StatusTypeDef LHL_UART_Init(UART_TypeDef* uart, UART_InitTypeDef* init);

#endif
