// SPDX-License-Identifier: GPL-3.0-only
// The console counts time in seconds since the start of 2000, in local time: the owner of a GameCube sets its clock by hand.
#pragma once
#include <cstdint>
#include <ctime>

namespace kami {

// 0 for a computer whose clock is before 2000.
inline uint64_t seconds_since_2000(const std::tm& t) {
    const int64_t y = t.tm_year + 1900 - (t.tm_mon < 2), m = (t.tm_mon + 10) % 12;          // the year starts in March: leap days come last
    const int64_t days = 365 * y + y / 4 - y / 100 + y / 400 + (m * 306 + 5) / 10 + t.tm_mday - 1 - 730425;
    const int64_t s = days * 86400 + t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec;
    return s > 0 ? uint64_t(s) : 0;
}

inline uint64_t local_seconds_since_2000() {
    const std::time_t now = std::time(nullptr);
    std::tm t{};
#ifdef _WIN32
    localtime_s(&t, &now);
#else
    localtime_r(&now, &t);
#endif
    return seconds_since_2000(t);
}

} // namespace kami
