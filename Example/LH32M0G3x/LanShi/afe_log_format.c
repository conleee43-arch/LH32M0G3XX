#include "afe_log_format.h"

AFE_LogFixedMv_t AFE_Log_FormatMillivolts(float millivolts)
{
    AFE_LogFixedMv_t formatted;
    float absolute_millivolts;
    uint32_t scaled_millivolts;

    formatted.is_negative = (millivolts < 0.0f) ? 1u : 0u;
    absolute_millivolts = formatted.is_negative ? -millivolts : millivolts;

    /* Round to 3 decimal places so the fixed-point path matches %.3f output. */
    scaled_millivolts = (uint32_t)(absolute_millivolts * 1000.0f + 0.5f);
    formatted.integer_part = scaled_millivolts / 1000u;
    formatted.fractional_part = scaled_millivolts % 1000u;

    if (scaled_millivolts == 0u)
    {
        formatted.is_negative = 0u;
    }

    return formatted;
}
