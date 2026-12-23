// SPDX-License-Identifier: GPL-3.0-only
// The sound processor (gc_dsp) with small programs written for this test. What each has to give is worked out here a second time, in C++.
#include "gc_dsp.h"

#include <algorithm>
#include <cstdio>
#include <initializer_list>
#include <vector>

using tnrp::GcDsp;
using Words = std::vector<uint16_t>;
static int bad = 0;
#define CHECK(x) do { if (!(x)) { std::printf("line %d: %s\n", __LINE__, #x); ++bad; } } while (0)

struct Chip {
    std::vector<uint8_t> ram = std::vector<uint8_t>(1 << 20), aram = std::vector<uint8_t>(1 << 16);
    GcDsp dsp;
    GcDsp::Wires wires() { return {ram.data(), uint32_t(ram.size()), aram.data(), uint32_t(aram.size())}; }
    void words(uint32_t at, const Words& w) { for (uint16_t v : w) { ram[at++] = uint8_t(v >> 8); ram[at++] = uint8_t(v); } }
    // main goes to 0x0010, bell to 0x0100. The chip then stands ready at main.
    bool load(const Words& main, const Words& bell = {0x02ff}) {
        Words code(0x200, 0x0021);
        code[0x000e] = 0x029f; code[0x000f] = 0x0100;
        std::copy(main.begin(), main.end(), code.begin() + 0x10);
        std::copy(bell.begin(), bell.end(), code.begin() + 0x100);
        words(0x8000, code);
        GcDsp::Program p;
        p.code_from = 0x80008000; p.code_bytes = uint32_t(code.size() * 2); p.start = 0x0010;
        return dsp.start(wires(), p);
    }
    uint64_t run(uint64_t n = 100000) { return dsp.run(wires(), n); }
    uint16_t data(int at) const { return dsp.s.data[at]; }
};

static void mails_and_bell() {
    Chip c;
    // enable the bell, wait for a mail, answer with the same number plus 1 and an interrupt, and again
    CHECK(c.load({0x0092, 0x00ff, 0x1305, 0x26fe, 0x02c0, 0x8000, 0x029c, 0x0013, 0x27ff, 0x7500, 0x16fc, 0x1234, 0x2ffd, 0x16fb, 0x0001, 0x029f, 0x0013},
                 {0x00de, 0x0100, 0x7400, 0x00fe, 0x0100, 0x02ff})); // bell: count at 0x0100
    c.run();
    CHECK(c.dsp.asleep());                              // nothing to do: it notices that it only waits
    CHECK(c.run() == 0);
    c.dsp.mail_from_cpu(0x80000041);
    CHECK(!c.dsp.asleep() && c.dsp.mail_to_chip() == 0x80000041);
    c.run();
    CHECK(c.dsp.take_interrupt() && !c.dsp.take_interrupt());
    CHECK(c.dsp.mail_to_cpu() == 0x92340042);           // bit 31: not read yet
    CHECK(c.dsp.mail_to_chip() == 0x00000041);          // taken
    c.dsp.cpu_took_mail();
    CHECK(c.dsp.mail_to_cpu() == 0x12340042);
    c.run();
    CHECK(c.dsp.asleep());
    for (int i = 0; i < 2; ++i) { c.dsp.ring(); CHECK(c.dsp.ringing()); c.run(); CHECK(!c.dsp.ringing()); }
    CHECK(c.data(0x100) == 2 && c.dsp.asleep() && c.dsp.error().empty());
}

static void products() {
    // eight products added up, with two loads beside every multiplication. Once as they are (m0), once doubled (m2)
    int64_t sum = 0;
    Words x, y;
    uint32_t r = 12345;
    for (int i = 0; i < 9; ++i) {
        r = r * 1103515245 + 12345; x.push_back(uint16_t(r >> 16));
        r = r * 1103515245 + 12345; y.push_back(uint16_t(r >> 16));
        if (i < 8) sum += int64_t(int16_t(x[i])) * int16_t(y[i]);
    }
    for (const bool doubled : {false, true}) {
        Chip c;
        CHECK(c.load({uint16_t(doubled ? 0x8a00 : 0x8b00), 0x8400, 0x0080, 0x0200, 0x0083, 0x0300, 0x80c0, 0x1007, 0xe0c0, 0xe000, 0x6e00,
                      0x00f0, 0x0400, 0x00fe, 0x0401, 0x00fc, 0x0402, 0x0021}));
        std::copy(x.begin(), x.end(), c.dsp.s.data + 0x200);
        std::copy(y.begin(), y.end(), c.dsp.s.data + 0x300);
        c.run();
        const int64_t want = doubled ? sum * 2 : sum, got = int64_t(int8_t(c.data(0x400))) * (int64_t(1) << 32) + (int64_t(c.data(0x401)) << 16) + c.data(0x402);
        CHECK(got == want);
    }
}

static void widths_shifts_loops() {
    Chip c;
    CHECK(c.load({
        0x8f00, 0x009e, 0x7fff, 0x0200, 0x7fff, 0x00fe, 0x0200,         // 40-bit mode: what doesn't fit 32 bits is held when stored
        0x8e00, 0x00fe, 0x0201,                                          // 16-bit mode: stored as it is
        0x8100, 0x1103, 0x0021, 0x1105, 0x001f, 0x7400, 0x0000, 0x0000, 0x00fe, 0x0202, // 3 times 5 times one more
        0x8100, 0x8900, 0x009e, 0x8001, 0x009f, 0x0003, 0x02ca, 0x00fe, 0x0203,          // lsrn: a positive number goes right
        0x8100, 0x009e, 0x8001, 0x0090, 0x0000, 0x3c80, 0x00fe, 0x0204,          // lsrnr: a positive number goes left
        0x8100, 0x009e, 0x8000, 0x0090, 0x00ff, 0x14fc, 0x00fe, 0x0205,  // asr by 4
        0x0080, 0x0010, 0x0088, 0x0002, 0x0008, 0x0008, 0x00e0, 0x0206, 0x0008, 0x00e0, 0x0207, 0x0004, 0x00e0, 0x0208, // a buffer of 3 words
        0x0021}));
    c.run();
    CHECK(c.dsp.error().empty());
    CHECK(c.data(0x200) == 0x7fff && c.data(0x201) == 0xfffe);
    CHECK(c.data(0x202) == 15);
    CHECK(c.data(0x203) == 0x8001 >> 3);
    CHECK(c.data(0x204) == uint16_t(0x8001 << 3));
    CHECK(c.data(0x205) == 0xf800);
    CHECK(c.data(0x206) == 0x12 && c.data(0x207) == 0x10 && c.data(0x208) == 0x12);
}

static void transfers() {
    Chip c;
    // 8 words from main memory to 0x0200, then back to another place
    CHECK(c.load({0x0092, 0x00ff, 0x16c9, 0x0000, 0x16cd, 0x0200, 0x16ce, 0x0001, 0x16cf, 0x0000, 0x16cb, 0x0010,
                  0x16c9, 0x0001, 0x16cd, 0x0204, 0x16ce, 0x0001, 0x16cf, 0x0100, 0x16cb, 0x0008, 0x0021}));
    c.words(0x10000, {1, 0x8002, 3, 4, 0x5005, 6, 7, 8});
    c.run();
    CHECK(c.data(0x200) == 1 && c.data(0x201) == 0x8002 && c.data(0x207) == 8);
    CHECK(c.ram[0x10100] == 0x50 && c.ram[0x10101] == 0x05 && c.ram[0x10107] == 8 && c.ram[0x10108] == 0);
}

static void samples() {
    // two frames of DSP-ADPCM through the chip's own decoder
    Chip c;
    const uint8_t frames[16] = {0x23, 0x17, 0xf2, 0x88, 0x01, 0x7e, 0x39, 0xc4, 0x15, 0x70, 0x0f, 0xa1, 0x66, 0x5d, 0x02, 0xeb};
    std::copy(frames, frames + 16, c.aram.begin() + 0x100);
    const int16_t coef[16] = {0, 0, 1234, -567, 2048, -1024, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
    CHECK(c.load({0x0092, 0x00ff, 0x16d1, 0x0000, 0x16d4, 0x0000, 0x16d5, 0x0200, 0x16d6, 0x0000, 0x16d7, 0x1000, 0x16d8, 0x0000, 0x16d9, 0x0200,
                  0x16db, 0x0000, 0x16dc, 0x0000, 0x0080, 0x0200, 0x111c, 0x0029, 0x26dd, 0x1b1e, 0x0021}));
    for (int i = 0; i < 16; ++i) c.dsp.s.io[0xA0 + i] = uint16_t(coef[i]);
    c.run();
    int y1 = 0, y2 = 0, at = 0;
    for (int f = 0; f < 2; ++f)
        for (int i = 0; i < 14; ++i, ++at) {
            const uint8_t head = frames[8 * f], b = frames[8 * f + 1 + i / 2];
            int n = i & 1 ? b & 15 : b >> 4;
            if (n & 8) n -= 16;
            const int k = (head >> 4) * 2, v = std::clamp((((n << (head & 15)) << 11) + 1024 + coef[k] * y1 + coef[k + 1] * y2) >> 11, -32768, 32767);
            y2 = y1; y1 = v;
            CHECK(c.data(0x200 + at) == uint16_t(v));
        }
}

static void what_it_can_not_do() {
    Chip c;
    CHECK(c.load({0x02bf, 0x8644}));                    // a mixing routine of the ROM
    c.run();
    CHECK(c.dsp.error().find("ROM") != std::string::npos && c.dsp.error().find("8644") != std::string::npos);
    CHECK(c.load({0x029f, 0x8000}) && c.dsp.error().empty());
    c.run();
    CHECK(c.dsp.left_for_rom());                        // back to the start program
    CHECK(c.load({0x0022}));
    c.run();
    CHECK(!c.dsp.error().empty());
}

int main() {
    mails_and_bell();
    products();
    widths_shifts_loops();
    transfers();
    samples();
    what_it_can_not_do();
    std::printf(bad ? "%d checks failed\n" : "all good\n", bad);
    return bad != 0;
}
