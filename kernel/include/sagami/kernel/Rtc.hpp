#pragma once

#include <stdint.h>

namespace sagami::kernel {

struct DateTime {
    uint16_t year = 2000;
    uint8_t month = 1;
    uint8_t day = 1;
    uint8_t hour = 0;
    uint8_t minute = 0;
    uint8_t second = 0;
};

DateTime readRtcDateTime();
void formatDateTime(const DateTime& date_time, char* out, uint32_t capacity);

} // namespace sagami::kernel
