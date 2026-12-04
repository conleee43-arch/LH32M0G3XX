#ifndef __AFE_LOG_FORMAT_H
#define __AFE_LOG_FORMAT_H

#include <stdint.h>

typedef struct AFE_LogFixedMv_s {
    uint8_t is_negative;
    uint32_t integer_part;
    uint32_t fractional_part;
} AFE_LogFixedMv_t;

AFE_LogFixedMv_t AFE_Log_FormatMillivolts(float millivolts);

#endif
