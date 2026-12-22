// SPDX-License-Identifier: GPL-3.0-only
#include "console_clock.h"

#include <cstdio>

int main() {
    const auto at = [](int y, int mo, int d, int h = 0, int mi = 0, int s = 0) {
        std::tm t{};
        t.tm_year = y - 1900; t.tm_mon = mo - 1; t.tm_mday = d; t.tm_hour = h; t.tm_min = mi; t.tm_sec = s;
        return kami::seconds_since_2000(t);
    };
    int bad = 0;
    const auto check = [&](const char* what, uint64_t got, uint64_t want) {
        if (got != want) { std::printf("%s: %llu, not %llu\n", what, (unsigned long long)got, (unsigned long long)want); ++bad; }
    };
    check("the first second", at(2000, 1, 1), 0);
    check("after a leap day", at(2000, 3, 1), 60 * 86400);
    check("a leap day", at(2024, 2, 29, 23, 59, 59), 762566399);
    check("the day after it", at(2024, 3, 1), 762566400);
    check("2026-12-22 12:02:06", at(2026, 12, 22, 12, 2, 6), 851256126);
    check("2100 is not a leap year", at(2100, 3, 1) - at(2100, 2, 28), 86400);
    check("a computer without a clock", at(1970, 1, 1), 0);
    uint64_t last = at(2000, 1, 1);
    for (int y = 2000; y < 2060; ++y)                       // every day follows the one before it
        for (int mo = 1; mo <= 12; ++mo) {
            const int days[] = {31, y % 4 == 0 ? 29 : 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
            for (int d = 1; d <= days[mo - 1]; ++d) {
                const uint64_t now = at(y, mo, d);
                if (last) check("one day later", now, last + 86400);
                last = now;
            }
        }
    check("this computer's clock is read", kami::local_seconds_since_2000() > at(2026, 1, 1), 1);
    return bad ? 1 : 0;
}
