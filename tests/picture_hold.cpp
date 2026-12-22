// SPDX-License-Identifier: GPL-3.0-only
#include "picture_hold.h"

#include <cstdio>

int main() {
    int bad = 0;
    const auto check = [&](const char* what, bool ok) { if (!ok) { std::printf("%s\n", what); ++bad; } };
    // Fields until a picture is shown again after a load, for a game that makes a display copy every `every` fields.
    const auto fields_held = [](unsigned every, uint64_t field0 = 1000, uint64_t copies0 = 400) {
        kami::PictureHold h;
        h.state_loaded(copies0, field0);
        unsigned n = 0;
        uint64_t copies = copies0;
        for (uint64_t f = field0 + 1; h.holds(copies, f); ++f) {
            ++n;
            if (every && n % every == 0) ++copies;
            if (n > 1000) break;
        }
        return n;
    };
    check("nothing is held without a load", !kami::PictureHold{}.holds(0, 0) && !kami::PictureHold{}.holds(77, 1234));
    check("60 pictures a second: three", fields_held(1) == 3);
    check("30 pictures a second: three", fields_held(2) == 6);
    check("20 pictures a second: three", fields_held(3) == 9);
    check("a movie without display copies comes back", fields_held(0) == 11);
    kami::PictureHold h;
    h.state_loaded(10, 100);
    check("the cut picture is not shown", h.holds(11, 102));
    check("the first whole one is not shown while it is drawn", h.holds(12, 104));
    check("then it is", !h.holds(13, 106));
    check("and it stays that way", !h.holds(13, 107) && !h.holds(10, 100));
    h.state_loaded(13, 108);
    check("a second load holds again", h.holds(13, 109) && h.holds(15, 112) && !h.holds(16, 114));
    if (!bad) std::printf("picture_hold: all right\n");
    return bad != 0;
}
