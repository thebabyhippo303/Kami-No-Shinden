// SPDX-License-Identifier: GPL-3.0-only
// One voice through the AX frame: a steady level, the same through the voice's low-pass filter, and which programs count as AX.
#include "gc_ax.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static void check(bool ok, const char* msg) {
    if (ok) return;
    std::fprintf(stderr, "AX voice check failed: %s\n", msg);
    std::exit(1);
}

static std::vector<uint8_t> ram(0x10000), aram(0x10000);
static void put(uint32_t at, uint32_t v) { ram[at] = uint8_t(v >> 8); ram[at + 1] = uint8_t(v); }
static uint32_t get(uint32_t at) { return uint32_t(ram[at]) << 8 | ram[at + 1]; }
static int left(int i) { return int16_t(get(0x4000 + 4 * i + 2)); }

int main() {
    constexpr uint32_t list = 0x1000, pb = 0x2000;
    for (uint32_t i = 0; i < 0x4000; i += 2) { aram[i] = 0x20; aram[i + 1] = 0x00; } // PCM16, always 0x2000
    const uint32_t words[] = {0x00, 0, 0x3000, 0x02, 0, pb, 0x03, 0x0E, 0, 0x3800, 0, 0x4000, 0x0F};
    for (uint32_t i = 0; i < sizeof words / sizeof *words; ++i) put(list + 2 * i, words[i]);
    put(pb + 0x08, 2);       // no sample rate conversion
    put(pb + 0x0E, 1);       // running
    put(pb + 0x12, 0x8000);  // main left at full volume
    put(pb + 0x64, 0x8000);  // envelope at full volume
    put(pb + 0x6E, 1);       // looped, over the whole range
    put(pb + 0x70, 0x0A);    // PCM16
    put(pb + 0x78, 0x1FFF);
    tnrp::AxFrame ax;
    std::string error;
    const auto frame = [&] { check(ax.run(ram.data(), uint32_t(ram.size()), aram.data(), uint32_t(aram.size()), list, 64, error), error.c_str()); };
    frame();
    check(left(0) == 0x2000 && left(100) == 0x2000, "a steady level comes out as it is");

    put(pb + 0xBA, 1);       // the low-pass filter: half of the new sample, just under half of the last output
    put(pb + 0xBE, 0x4000);
    put(pb + 0xC0, 0x3FFF);
    frame();
    int want = 0;
    for (int i = 0; i < 160; ++i) {
        want = (0x2000 * 0x4000 + want * 0x3FFF) >> 15;
        check(left(i) == want, "the filtered voice rises to the level");
    }
    check(left(0) == 0x1000 && left(159) > 0x1FF0, "from half of it at once to all of it");
    check(get(pb + 0xBC) == uint32_t(want), "its last output is kept for the next frame");
    frame();
    check(left(0) == ((0x2000 * 0x4000 + want * 0x3FFF) >> 15), "and used there");

    std::vector<uint8_t> code(0x1EA0);
    check(!tnrp::is_ax_program(code.data(), uint32_t(code.size())), "an empty program is not AX");
    for (int i = 1; i < 8; ++i) { code[4 * i] = 0x02; code[4 * i + 1] = 0x9F; code[4 * i + 2] = 0x0E; }
    check(!tnrp::is_ax_program(code.data(), uint32_t(code.size())), "jump vectors alone do not make it AX");
}
