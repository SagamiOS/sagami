#include "sagami/kernel/Rtc.hpp"

#include "sagami/kernel/Acpi.hpp"
#include "sagami/kernel/Io.hpp"

namespace sagami::kernel {

namespace {

enum CmosRegister : uint8_t {
    Seconds = 0x00,
    Minutes = 0x02,
    Hours = 0x04,
    Day = 0x07,
    Month = 0x08,
    Year = 0x09,
    StatusA = 0x0A,
    StatusB = 0x0B,
};

uint8_t readCmos(uint8_t reg) {
    out8(0x70, reg);
    ioWait();
    return in8(0x71);
}

bool updateInProgress() {
    return (readCmos(StatusA) & 0x80) != 0;
}

uint8_t bcdToBinary(uint8_t value) {
    return static_cast<uint8_t>((value & 0x0F) + ((value >> 4) * 10));
}

void waitStableRtc() {
    // Bounded: with no RTC (or a floating CMOS port reading 0xFF)
    // the update-in-progress bit never clears, and an unbounded
    // wait here would freeze the desktop clock path forever.
    for (uint32_t spin = 0; spin < 100000; ++spin) {
        if (!updateInProgress()) {
            return;
        }
        ioWait();
    }
}

bool sameTime(const DateTime& a, const DateTime& b) {
    return a.year == b.year &&
           a.month == b.month &&
           a.day == b.day &&
           a.hour == b.hour &&
           a.minute == b.minute &&
           a.second == b.second;
}

DateTime readRawRtc() {
    DateTime date_time;
    waitStableRtc();
    date_time.second = readCmos(Seconds);
    date_time.minute = readCmos(Minutes);
    date_time.hour = readCmos(Hours);
    date_time.day = readCmos(Day);
    date_time.month = readCmos(Month);
    date_time.year = readCmos(Year);
    return date_time;
}

void appendChar(char* out, uint32_t capacity, uint32_t& index, char c) {
    if (index + 1 >= capacity) {
        return;
    }
    out[index++] = c;
    out[index] = '\0';
}

void append2(char* out, uint32_t capacity, uint32_t& index, uint32_t value) {
    appendChar(out, capacity, index, static_cast<char>('0' + (value / 10) % 10));
    appendChar(out, capacity, index, static_cast<char>('0' + value % 10));
}

void append4(char* out, uint32_t capacity, uint32_t& index, uint32_t value) {
    appendChar(out, capacity, index, static_cast<char>('0' + (value / 1000) % 10));
    appendChar(out, capacity, index, static_cast<char>('0' + (value / 100) % 10));
    appendChar(out, capacity, index, static_cast<char>('0' + (value / 10) % 10));
    appendChar(out, capacity, index, static_cast<char>('0' + value % 10));
}

int daysInMonth(uint16_t year, uint8_t month) {
    switch (month) {
        case 4: case 6: case 9: case 11:
            return 30;
        case 2:
            if ((year % 4 == 0 && year % 100 != 0) || (year % 400 == 0)) {
                return 29;
            }
            return 28;
        default:
            return 31;
    }
}

void addHours(DateTime& dt, int hours) {
    int new_hour = dt.hour + hours;
    if (new_hour >= 0 && new_hour < 24) {
        dt.hour = static_cast<uint8_t>(new_hour);
        return;
    }

    if (new_hour >= 24) {
        dt.hour = static_cast<uint8_t>(new_hour % 24);
        int days_to_add = new_hour / 24;
        while (days_to_add > 0) {
            int dim = daysInMonth(dt.year, dt.month);
            if (dt.day + 1 <= dim) {
                dt.day++;
            } else {
                dt.day = 1;
                if (dt.month + 1 <= 12) {
                    dt.month++;
                } else {
                    dt.month = 1;
                    dt.year++;
                }
            }
            days_to_add--;
        }
    } else {
        int days_to_sub = (-new_hour + 23) / 24;
        dt.hour = static_cast<uint8_t>((new_hour + days_to_sub * 24) % 24);
        while (days_to_sub > 0) {
            if (dt.day > 1) {
                dt.day--;
            } else {
                if (dt.month > 1) {
                    dt.month--;
                } else {
                    dt.month = 12;
                    dt.year--;
                }
                dt.day = static_cast<uint8_t>(daysInMonth(dt.year, dt.month));
            }
            days_to_sub--;
        }
    }
}

} // namespace

DateTime readRtcDateTime() {
    if (acpiHwReduced() ||
        (acpiBootArchKnown() &&
         (acpiBootArchFlags() & kAcpiBootArchNoRtc) != 0)) {
        return {2026, 1, 1, 0, 0, 0};
    }
    DateTime first = readRawRtc();
    DateTime second = readRawRtc();
    for (uint32_t tries = 0; tries < 16 && !sameTime(first, second);
         ++tries) {
        first = second;
        second = readRawRtc();
    }

    const uint8_t status_b = readCmos(StatusB);
    const bool binary = (status_b & 0x04) != 0;
    const bool twenty_four_hour = (status_b & 0x02) != 0;
    const bool pm = (second.hour & 0x80) != 0;

    if (!binary) {
        second.second = bcdToBinary(second.second);
        second.minute = bcdToBinary(second.minute);
        second.hour = bcdToBinary(static_cast<uint8_t>(second.hour & 0x7F));
        second.day = bcdToBinary(second.day);
        second.month = bcdToBinary(second.month);
        second.year = bcdToBinary(static_cast<uint8_t>(second.year));
    }

    if (!twenty_four_hour && pm && second.hour < 12) {
        second.hour = static_cast<uint8_t>(second.hour + 12);
    }

    if (second.month < 1 || second.month > 12 || second.day < 1 ||
        second.day > 31 || second.hour > 23 || second.minute > 59 ||
        second.second > 60) {
        return {2026, 1, 1, 0, 0, 0};
    }
    second.year = static_cast<uint16_t>(2000 + second.year);
    addHours(second, 9); // Convert UTC to JST (UTC+9)
    return second;
}

void formatDateTime(const DateTime& date_time, char* out, uint32_t capacity) {
    if (capacity == 0) {
        return;
    }
    out[0] = '\0';
    uint32_t index = 0;
    append4(out, capacity, index, date_time.year);
    appendChar(out, capacity, index, '-');
    append2(out, capacity, index, date_time.month);
    appendChar(out, capacity, index, '-');
    append2(out, capacity, index, date_time.day);
    appendChar(out, capacity, index, ' ');
    append2(out, capacity, index, date_time.hour);
    appendChar(out, capacity, index, ':');
    append2(out, capacity, index, date_time.minute);
    appendChar(out, capacity, index, ':');
    append2(out, capacity, index, date_time.second);
}

} // namespace sagami::kernel
