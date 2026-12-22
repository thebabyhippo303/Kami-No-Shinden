// SPDX-License-Identifier: GPL-3.0-only
#include "si_report.h"
#include <cstdio>
#include <cstdlib>

static void check(bool ok, const char* msg) {
    if (!ok) {
        std::fprintf(stderr, "SI report check failed: %s\n", msg);
        std::exit(1);
    }
}

int main() {
    // Neutral centred report: only PAD_USE_ORIGIN (0x0080) set, sticks at 0x80, triggers 0.
    u32 hi = 0, lo = 0;
    uint8_t raw[8]{};
    kami::si_pack_mode3_words(0, 0, 0, 0, 0, 0, 0, hi, lo);
    kami::si_pack_mode3_bytes(0, 0, 0, 0, 0, 0, 0, raw);
    check(hi == 0x00808080u && lo == 0x80800000u, "neutral words");
    check(raw[0] == 0x00 && raw[1] == 0x80 && raw[2] == 0x80 && raw[3] == 0x80, "neutral direct bytes hi");
    check(raw[4] == 0x80 && raw[5] == 0x80 && raw[6] == 0x00 && raw[7] == 0x00, "neutral direct bytes lo");

    // Verify every individual button bit matches 2.4 nimbushost.c (Z=0x10, R=0x20, L=0x40, A=0x100..Start=0x1000).
    const u32 all = kami::kSiPadLeft | kami::kSiPadRight | kami::kSiPadDown | kami::kSiPadUp |
                    kami::kSiPadZ | kami::kSiPadR | kami::kSiPadL |
                    kami::kSiPadA | kami::kSiPadB | kami::kSiPadX | kami::kSiPadY | kami::kSiPadStart;
    check(all == 0x1F7Fu, "full 12-button mask");
    kami::si_pack_mode3_bytes(kami::kSiPadZ, -128, 127, 40, -40, 200, 255, raw);
    check(raw[0] == 0x00 && raw[1] == (0x80u | 0x10u), "Z bit 0x0010 in direct 0x40 report");
    check(raw[2] == 0x00 && raw[3] == 0xFF, "main stick extremes");
    check(raw[4] == 168 && raw[5] == 88, "C-stick offsets");
    check(raw[6] == 200 && raw[7] == 255, "analog L/R triggers");

    kami::si_pack_mode3_bytes(kami::kSiPadR | kami::kSiPadA, 0, 0, 0, 0, 0, 255, raw);
    check(raw[0] == 0x01 && raw[1] == (0x80u | 0x20u) && raw[7] == 255, "R+A charge chord");

    // The analog modes, read back the way a game's PAD library reads them. C-stick 0xA8 / 0x58, L 0xC8, R 0x3F, A pressed.
    kami::si_pack_mode3_words(kami::kSiPadA, 0, 0, 40, -40, 200, 63, hi, lo);
    const auto word = [&](u32 mode) { return kami::si_analog_word(mode, lo, kami::kSiPadA); };
    check(word(3) == lo && lo == 0xA858C83Fu, "mode 3 is the full word");
    for (const u32 mode : {0u, 5u, 6u, 7u}) {
        const u32 w = word(mode);
        check(w >> 24 == 0xA8 && ((w >> 16) & 0xFF) == 0x58 && ((w >> 12) & 15) == 0xC && ((w >> 8) & 15) == 0x3 &&
                  ((w >> 4) & 15) == 0xF && (w & 15) == 0, "modes 0, 5, 6, 7: full C-stick, short triggers, short A and B");
    }
    check(word(1) == 0xA5C83FF0u, "mode 1: short C-stick, full triggers, short A and B");
    check(word(2) == 0xA5C3FF00u, "mode 2: short C-stick, short triggers, full A and B");
    check(word(4) == 0xA858FF00u, "mode 4: full C-stick, full A and B, no triggers");
}
