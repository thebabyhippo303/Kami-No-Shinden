// SPDX-License-Identifier: GPL-3.0-only
// Copyright (c) 2026 The SMS GC TNRP contributors.
//
// The GameCube's sound processor, running the program a game brings along, instruction by instruction.
//
// A game uploads the program that mixes its sound. For the common ones the host does the work itself (gc_ax, JAudio in gc_host), which is
// faster. Any other program runs here, as it is on the disc. The chip has 4K words of program memory, 4K words of data memory, two
// accumulators of 40 bits, a multiplier, hardware loops, and registers that reach the main memory, the sound memory and the CPU.
//
// The chip also has a ROM with a start program and a few mixing routines. Nothing of that ROM is in here. What the start program does is
// done by the host. A program that calls one of the mixing routines, or an instruction nobody has described, stops with its reason.
//
// The instructions follow the public description of the chip. Where it leaves something open, two programs that Kami also knows by heart
// (JAudio of Super Mario Sunshine and of Four Swords Adventures) decided it: their results are known, sample for sample.
#ifndef TNRP_GC_DSP_H
#define TNRP_GC_DSP_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <utility>

namespace tnrp {

class GcDsp {
  public:
    struct Wires { // what the chip is connected to
        uint8_t* ram;
        uint32_t ram_size;
        uint8_t* aram;
        uint32_t aram_size;
    };
    struct Program { // what the start program in the ROM is told: bytes in main memory, words in the chip
        uint32_t code_from = 0, code_bytes = 0;
        uint16_t code_to = 0;
        uint32_t data_from = 0, data_bytes = 0;
        uint16_t data_to = 0, start = 0;
    };

    // Load a program and start it. False (and error()) when it doesn't fit.
    bool start(const Wires& w, const Program& p);

    // Run for so many of the chip's cycles (81 MHz, a sixth of the CPU's). Comes back early when the program has told the CPU something
    // (interrupt), when it can only wait now (asleep), when it left for the ROM, or on an error. Returns the cycles that went by.
    uint64_t run(const Wires& w, uint64_t cycles);

    // The CPU's side: two mailboxes and a bell.
    void mail_from_cpu(uint32_t mail);                      // 0xCC005000/2
    uint32_t mail_to_chip() const;                          // bit 31: the program has not read it yet
    uint32_t mail_to_cpu() const;                           // bit 31: the CPU has not read it yet
    void cpu_took_mail();                                   // the CPU read 0xCC005006
    void ring();                                            // DSPCR bit 1
    bool ringing() const { return s.bell; }
    bool take_interrupt() { const bool i = s.interrupt; s.interrupt = false; return i; } // the program raised the CPU's interrupt

    bool asleep() const { return s.asleep; }                // waits for the CPU: running on would change nothing
    bool left_for_rom() const { return s.to_rom; }          // jumped to the ROM's first word: a new program is to be uploaded
    const std::string& error() const { return error_; }

    // Everything the chip knows, for save states. Plain data.
    struct State {
        uint16_t code[0x1000], data[0x1000], io[0x100];
        int64_t ac[2];                                      // 40 bits, kept sign-extended
        uint16_t ar[4], ix[4], wr[4], axl[2], axh[2];
        uint16_t prod_l, prod_m1, prod_h, prod_m2;          // the product is the sum of its parts
        uint16_t cr, sr, pc;
        uint16_t top[4], below[4][32];                      // four stacks: calls, data, loop ends, loop counts
        uint8_t depth[4];
        bool bell, asleep, to_rom, interrupt, chip_mail, cpu_mail;
        uint32_t from_cpu, to_cpu;
        uint64_t steps, effects;                            // effects: writes, and reads that change something
        uint64_t seen_effects;                              // at the last jump back, and what the registers were then
        uint16_t seen_pc;
        bool seen_state;
        struct Seen { int64_t ac[2]; uint16_t regs[24]; } seen;
    } s{};

  private:
    std::string error_;
    struct Ops;
};

struct GcDsp::Ops {
    using u8 = uint8_t;
    using u16 = uint16_t;
    using u32 = uint32_t;
    using u64 = uint64_t;
    using s16 = int16_t;
    using s32 = int32_t;
    using s64 = int64_t;

    // status register
    static constexpr u16 kCarry = 0x0001, kOver = 0x0002, kZero = 0x0004, kMinus = 0x0008, kWide = 0x0010, kTopSame = 0x0020, kLogicZero = 0x0040,
                         kOverStays = 0x0080, kEndOn = 0x0200, kBellOn = 0x0800, kNoDouble = 0x2000, kFull40 = 0x4000, kUnsigned = 0x8000;
    // hardware registers, at 0xFF00 in data memory
    enum : u8 {
        COEF = 0xA0, DSCR = 0xC9, DSBL = 0xCB, DSPA = 0xCD, DSMAH = 0xCE, DSMAL = 0xCF, FORMAT = 0xD1, RAW = 0xD3, ACSAH = 0xD4, ACSAL = 0xD5,
        ACEAH = 0xD6, ACEAL = 0xD7, ACCAH = 0xD8, ACCAL = 0xD9, SCALE = 0xDA, YN1 = 0xDB, YN2 = 0xDC, SAMPLE = 0xDD, GAIN = 0xDE, DIRQ = 0xFB,
        DMBH = 0xFC, DMBL = 0xFD, CMBH = 0xFE, CMBL = 0xFF
    };
    enum { kCalls, kData, kLoopEnd, kLoopCount };
    static constexpr u32 kPlace = 0x0FFFFFFF;                          // in sound memory. The bits above it say read or write

    static s64 s40(s64 v) { return s64(u64(v) << 24) >> 24; }
    static s64 rounded(s64 v) { return s40((v & 0x10000 ? v + 0x8000 : v + 0x7FFF) & ~s64(0xFFFF)); }
    static bool two_words(u16 op) {
        return (op >= 0x0060 && op < 0x00A0) || (op >= 0x00C0 && op < 0x0100) || ((op & 0xFE1F) == 0x0200) || (op & 0xFFF0) == 0x0290 ||
               (op & 0xFFF0) == 0x02B0 || (op & 0xFF00) == 0x1100 || (op & 0xFF00) == 0x1600;
    }

    GcDsp& d;
    State& s;
    const Wires& w;
    char why[160] = "";
    bool look = true;       // something other than the next instruction may be due

    bool failed() const { return why[0] != 0; }
    void fail(const char* what, u32 detail) {
        if (!failed()) std::snprintf(why, sizeof why, "the sound program: %s %04x at %04x", what, detail, s.pc);
        look = true;
    }

    // ---------------------------------------------------------------- registers
    void push(int k, u16 v) {
        if (s.depth[k] >= 32) return fail("a stack is full, number", u32(k));
        s.below[k][s.depth[k]++] = s.top[k];
        s.top[k] = v;
    }
    u16 pop(int k) {
        const u16 v = s.top[k];
        if (!s.depth[k]) { fail("a stack is empty, number", u32(k)); return v; }
        s.top[k] = s.below[k][--s.depth[k]];
        return v;
    }
    u16 mid(int i) const { return u16(s.ac[i] >> 16); }
    void set_mid(int i, u16 v) { s.ac[i] = (s.ac[i] & ~s64(0xFFFF0000)) | s64(u64(v) << 16); }
    s32 ax(int i) const { return s32(u32(s.axh[i]) << 16 | s.axl[i]); }

    u16 read(int r) {
        switch (r >> 2) {
        case 0: return s.ar[r];
        case 1: return s.ix[r & 3];
        case 2: return s.wr[r & 3];
        case 3: return pop(r & 3);
        case 4: return r < 18 ? u16(s.ac[r & 1] >> 32) : r == 18 ? s.cr : s.sr;
        case 5: return r == 20 ? s.prod_l : r == 21 ? s.prod_m1 : r == 22 ? s.prod_h : s.prod_m2;
        case 6: return r < 26 ? s.axl[r & 1] : s.axh[r & 1];
        default: return r < 30 ? u16(s.ac[r & 1]) : mid(r & 1);
        }
    }
    // Stored or moved in the 40-bit mode, the middle of an accumulator is held to what 32 bits can say.
    u16 read_held(int r) {
        if (r >= 30 && (s.sr & kFull40)) {
            const s64 v = s.ac[r & 1];
            if (v != s32(v)) return v > 0 ? 0x7FFF : 0x8000;
        }
        return read(r);
    }
    void write(int r, u16 v) {
        switch (r >> 2) {
        case 0: s.ar[r] = v; break;
        case 1: s.ix[r & 3] = v; break;
        case 2: s.wr[r & 3] = v; break;
        case 3: push(r & 3, v); break;
        case 4:
            if (r < 18) s.ac[r & 1] = s64(int8_t(v)) * (s64(1) << 32) | (s.ac[r & 1] & 0xFFFFFFFF);
            else if (r == 18) s.cr = v & 0xFF;
            else { s.sr = v; look = true; }
            break;
        case 5: (r == 20 ? s.prod_l : r == 21 ? s.prod_m1 : r == 22 ? s.prod_h : s.prod_m2) = r == 22 ? v & 0xFF : v; break;
        case 6: (r < 26 ? s.axl[r & 1] : s.axh[r & 1]) = v; break;
        default:
            if (r < 30) s.ac[r & 1] = (s.ac[r & 1] & ~s64(0xFFFF)) | v;
            else set_mid(r & 1, v);
        }
    }
    // Loaded in the 40-bit mode, the middle of an accumulator sets the whole of it.
    void load(int r, u16 v) {
        if (r >= 30 && (s.sr & kFull40)) s.ac[r & 1] = s64(s16(v)) * 65536;
        else write(r, v);
    }

    // The address registers go around in a buffer of wr + 1 words that starts at a multiple of the next power of two.
    static u16 step(u16 a, u16 wr, s32 by) {
        if (wr == 0xFFFF) return u16(a + by);
        u32 mask = wr;
        mask |= mask >> 1; mask |= mask >> 2; mask |= mask >> 4; mask |= mask >> 8;
        s32 at = s32(a & mask) + by;
        if (at > s32(wr)) at -= s32(wr) + 1;
        else if (at < 0) at += s32(wr) + 1;
        return u16((a & ~mask) + u32(at));
    }
    void move(int i, s32 by) { s.ar[i] = step(s.ar[i], s.wr[i], by); }

    // ---------------------------------------------------------------- memory
    u8 sound(u32 a) const { return a < w.aram_size ? w.aram[a] : 0; }
    u32 io32(u8 high) const { return u32(s.io[high]) << 16 | s.io[high + 1]; }
    void set_io32(u8 high, u32 v) { s.io[high] = u16(v >> 16); s.io[high + 1] = u16(v); }
    // One step through sound memory. At the end it goes back to the start, and the program can have an interrupt for that.
    void advance(u32 by) {
        u32 at = (io32(ACCAH) & kPlace) + by;
        if (at == (io32(ACEAH) & kPlace)) {
            at = io32(ACSAH) & kPlace;
            end_reached = look = true;
        }
        set_io32(ACCAH, at | (io32(ACCAH) & ~kPlace));
    }
    bool end_reached = false;
    u16 raw() {
        const u32 at = io32(ACCAH) & kPlace;
        u16 v = 0;
        switch (s.io[FORMAT] & 3) {
        case 0: v = at & 1 ? sound(at >> 1) & 15 : sound(at >> 1) >> 4; break;
        case 1: v = sound(at); break;
        case 2: v = u16(sound(at * 2) << 8 | sound(at * 2 + 1)); break;
        default: fail("sound memory in an unknown format", s.io[FORMAT]);
        }
        advance(1);
        return v;
    }
    // A sample, worked out by the chip's own decoder: DSP-ADPCM in frames of 16 half bytes, or plain ones with a gain.
    u16 sample() {
        const u16 format = s.io[FORMAT];
        s32 in = 0;
        if ((format & 3) == 0) {
            const u32 at = io32(ACCAH) & kPlace;
            if ((at & 15) == 0) { // a frame opens with its header
                s.io[SCALE] = sound(at >> 1);
                advance(2);
            }
            in = raw();
            if (in & 8) in -= 16;
            in = in * (1 << (s.io[SCALE] & 15)) * 2048;
        } else {
            in = raw();
            in = (format & 3) == 1 ? s32(int8_t(in)) : s32(s16(in));
            const int k = format >> 4 & 3;
            if (k == 3) fail("samples with an unknown gain", format);
            in = s32(std::clamp<s64>(s64(in) * s16(s.io[GAIN]) * (k == 1 ? 2048 : 1) / (k == 2 ? 32 : 1), INT32_MIN, INT32_MAX));
        }
        const int c = (s.io[SCALE] >> 4 & 7) * 2;
        const s64 sum = s64(in) + s64(s16(s.io[COEF + c])) * s16(s.io[YN1]) + s64(s16(s.io[COEF + c + 1])) * s16(s.io[YN2]);
        const s16 out = s16(std::clamp<s64>((sum + ((format & 3) == 0 ? 1024 : 0)) >> 11, -32768, 32767));
        s.io[YN2] = s.io[YN1];
        s.io[YN1] = u16(out);
        return u16(out);
    }
    void transfer(u32 bytes) {
        const u16 control = s.io[DSCR];
        u16* const mem = control & 2 ? s.code : s.data;
        const u32 from = (io32(DSMAH) & 0x03FFFFFF) & ~1u, words = bytes / 2;
        u32 at = s.io[DSPA];
        if (u64(from) + bytes > w.ram_size) return fail("a transfer outside the main memory, words", words);
        u8* p = w.ram + from;
        for (u32 i = 0; i < words; ++i, p += 2, ++at) {
            if (at > 0xFFF) return fail("a transfer outside the chip's memory, to", at);
            if (control & 1) { p[0] = u8(mem[at] >> 8); p[1] = u8(mem[at]); }
            else mem[at] = u16(p[0] << 8 | p[1]);
        }
    }

    u16 get(u16 a) {
        if (a < 0x1000) return s.data[a];
        if (a < 0xFF00) { fail("a table of the ROM", a); return 0; }
        switch (a & 0xFF) {
        case CMBH: return u16(s.from_cpu >> 16 | (s.chip_mail ? 0x8000 : 0));
        case CMBL:
            if (s.chip_mail) ++s.effects;
            s.chip_mail = false;
            return u16(s.from_cpu);
        case DMBH: return u16((s.to_cpu >> 16 & 0x7FFF) | (s.cpu_mail ? 0x8000 : 0));
        case DMBL: return u16(s.to_cpu);
        case DSCR: return s.io[DSCR] & 3;                       // a transfer is over at once
        case RAW: ++s.effects; return raw();
        case SAMPLE: ++s.effects; return sample();
        default: return s.io[a & 0xFF];
        }
    }
    void put(u16 a, u16 v) {
        ++s.effects;
        if (a < 0x1000) { s.data[a] = v; return; }
        if (a < 0xFF00) return fail("a write to the ROM", a);
        s.io[a & 0xFF] = v;
        switch (a & 0xFF) {
        case DMBH: s.to_cpu = u32(v) << 16 | (s.to_cpu & 0xFFFF); break;
        case DMBL: s.to_cpu = (s.to_cpu & 0xFFFF0000) | v; s.cpu_mail = true; break;
        case DIRQ: s.interrupt = s.interrupt || (v & 1); look = true; break;
        case DSBL: transfer(v); break;
        case RAW: { // sound memory, two bytes at a time
            const u32 at = (io32(ACCAH) & kPlace) * 2;
            if (at + 1 < w.aram_size) { w.aram[at] = u8(v >> 8); w.aram[at + 1] = u8(v); }
            advance(1);
            break;
        }
        default: break;
        }
    }
    u16 code_at(u16 a) { return a < 0x1000 ? s.code[a] : 0; }

    // ---------------------------------------------------------------- arithmetic
    void flags(s64 v, bool carry = false, bool over = false) {
        u16 f = s.sr & ~0x3F;
        const u32 top = u32(v) >> 30;
        if (carry) f |= kCarry;
        if (over) f |= kOver | kOverStays;
        if (v == 0) f |= kZero;
        if (v < 0) f |= kMinus;
        if (v != s32(v)) f |= kWide;
        if (top == 0 || top == 3) f |= kTopSame;
        s.sr = f;
    }
    void flags16(u16 v, bool wide) {
        u16 f = s.sr & ~0x3F;
        if (v == 0) f |= kZero;
        if (v & 0x8000) f |= kMinus;
        if (wide) f |= kWide;
        if (v >> 14 == 0 || v >> 14 == 3) f |= kTopSame;
        s.sr = f;
    }
    s64 plus(s64 a, s64 b) {
        const s64 r = s40(a + b);
        flags(r, u64(a) > u64(r), ((a ^ r) & (b ^ r)) < 0);
        return r;
    }
    s64 minus(s64 a, s64 b) {
        const s64 r = s40(a - b);
        flags(r, u64(a) >= u64(r), ((a ^ r) & (-b ^ r)) < 0);
        return r;
    }
    s64 product() const { return s40(s64(int8_t(s.prod_h)) * (s64(1) << 32) + ((s64(s.prod_m1) + s.prod_m2) << 16) + s.prod_l); }
    void set_product(s64 v) {
        s.prod_l = u16(v);
        s.prod_m1 = u16(v >> 16);
        s.prod_h = u16(v >> 32) & 0xFF;
        s.prod_m2 = 0;
    }
    s64 times(s64 a, s64 b) const { return s.sr & kNoDouble ? a * b : a * b * 2; }
    s64 mul(u16 a, u16 b) const { return times(s16(a), s16(b)); }
    // ax0 by ax1. In the unsigned mode a low half has no sign.
    s64 mulx(bool ha, bool hb) const {
        const u16 a = ha ? s.axh[0] : s.axl[0], b = hb ? s.axh[1] : s.axl[1];
        const bool u = (s.sr & kUnsigned) != 0;
        return times(u && !ha ? s64(a) : s64(s16(a)), u && !hb ? s64(b) : s64(s16(b)));
    }
    // By a register: 7 bits with a sign.
    static int amount(u16 v) { return (v & 0x3F) == 0 ? 0 : v & 0x40 ? int(v & 0x3F) - 0x40 : int(v & 0x3F); }
    static s64 left(s64 v, int by, bool sign) {
        if (by >= 0) return s40(s64(u64(v) << by));
        return sign ? v >> -by : s40(s64((u64(v) & 0xFFFFFFFFFFull) >> -by));
    }
    void shift(int i, int by, bool sign) { s.ac[i] = left(s.ac[i], by, sign); flags(s.ac[i]); }

    bool is(int cc) const {
        const bool less = ((s.sr & kOver) != 0) != ((s.sr & kMinus) != 0), zero = (s.sr & kZero) != 0;
        bool r;
        switch (cc >> 1) {
        case 0: r = !less; break;
        case 1: r = !less && !zero; break;
        case 2: r = !zero; break;
        case 3: r = !(s.sr & kCarry); break;
        case 4: r = !(s.sr & kWide); break;
        case 5: r = (s.sr & (kWide | kTopSame)) && !zero; break;
        case 6: r = !(s.sr & kLogicZero); break;
        default: return cc == 15 || (s.sr & kOver);
        }
        return (cc & 1) ? !r : r;
    }

    // ---------------------------------------------------------------- the second half of an instruction: moves beside the arithmetic
    int later = 0, later_reg[2] = {};
    u16 later_value[2] = {};
    void after(int r, u16 v) { later_reg[later] = r; later_value[later++] = v; }
    template <int X> void beside() {
        constexpr u8 x = u8(X);
        if (x < 0x10) {
            if (const int k = x >> 2) move(x & 3, k == 1 ? -1 : k == 2 ? 1 : s16(s.ix[x & 3]));
        } else if (x < 0x20) {
            after(24 + (x >> 2 & 3), read_held(28 + (x & 3)));
        } else if (x < 0x40) {
            const int i = x & 3;
            put(s.ar[i], read_held(28 + (x >> 3 & 3)));
            move(i, x & 4 ? s16(s.ix[i]) : 1);
        } else if (x < 0x80) {
            const int i = x & 3;
            after(24 + (x >> 3 & 7), get(s.ar[i]));
            move(i, x & 4 ? s16(s.ix[i]) : 1);
        } else if (x < 0xC0) { // one load and one store, through ar0 and ar3
            const int from = x & 2 ? 3 : 0, to = 3 - from;
            const u16 v = get(s.ar[from]);
            put(s.ar[to], read_held(30 + (x & 1)));
            after(24 + (x >> 4 & 3), v);
            move(0, x & 4 ? s16(s.ix[0]) : 1);
            move(3, x & 8 ? s16(s.ix[3]) : 1);
        } else { // two loads, the second through ar3
            const bool both = (x & 3) == 3;
            const int i = both ? x >> 5 & 1 : x & 3;
            const u16 a = get(s.ar[i]), b = get(s.ar[3]);
            if (both) {
                after(26 + (x >> 4 & 1), a);
                after(24 + (x >> 4 & 1), b);
            } else {
                after(x & 0x20 ? 26 : 24, a);
                after(x & 0x10 ? 27 : 25, b);
            }
            move(i, x & 4 ? s16(s.ix[i]) : 1);
            move(3, x & 8 ? s16(s.ix[3]) : 1);
        }
    }

    // ---------------------------------------------------------------- instructions with a second half
    template <int High> void arithmetic() { // everything but the second half is in the upper 9 bits
        constexpr u16 op = u16(High << 7);
        constexpr int D = op >> 8 & 1;
        s64& a = s.ac[D];
        switch (op >> 12) {
        case 3: {
            const int S = op >> 9 & 1, k = op >> 10 & 3;
            if (!(op & 0x80)) {
                const u16 v = mid(D), b = k == 3 ? mid(1 - D) : s.axh[S];
                const u16 r = k == 0 ? v ^ b : k == 1 || (k == 3 && !S) ? v & b : v | b;
                set_mid(D, r);
                flags16(r, a != s32(a));
            } else if (k == 0) {
                const u16 r = S ? u16(~mid(D)) : u16(mid(D) ^ mid(1 - D));
                set_mid(D, r);
                flags16(r, a != s32(a));
            } else if (k == 3) shift(D, amount(mid(1 - D)), S);
            else shift(D, amount(s.axh[S]), k == 2);
            break;
        }
        case 4: case 5: case 6: {
            const int k = op >> 9 & 7;
            const s64 b = k < 4 ? s64(s16(read(24 + k))) * 65536 : k < 6 ? s64(ax(k & 1)) : k == 6 ? s.ac[1 - D] : product();
            if (op >> 12 == 4) a = plus(a, b);
            else if (op >> 12 == 5) a = minus(a, b);
            else { a = b; flags(a); }
            break;
        }
        case 7:
            switch (op >> 9 & 7) {
            case 0: case 1: a = plus(a, s.axl[op >> 9 & 1]); break;
            case 2: a = plus(a, 0x10000); break;
            case 3: a = plus(a, 1); break;
            case 4: a = minus(a, 0x10000); break;
            case 5: a = minus(a, 1); break;
            case 6: a = minus(0, a); break;
            default: a = s40(-product()); flags(a);
            }
            break;
        case 8:
            switch (op >> 8 & 15) {
            case 0: case 8: break;
            case 1: case 9: s.ac[op >> 11 & 1] = 0; flags(0); break;
            case 2: minus(s.ac[0], s.ac[1]); break;
            case 3: set_product(mul(s.axh[0], s.axh[0])); break;
            case 4: s.prod_l = 0; s.prod_m1 = 0xFFF0; s.prod_h = 0xFF; s.prod_m2 = 0x0010; break; // its parts add up to 0
            case 5: flags(product()); break;
            case 6: case 7: flags16(s.axh[D], false); break;
            case 10: s.sr &= ~kNoDouble; break;
            case 11: s.sr |= kNoDouble; break;
            case 12: s.sr &= ~kUnsigned; break;
            case 13: s.sr |= kUnsigned; break;
            case 14: s.sr &= ~kFull40; break;
            case 15: s.sr |= kFull40; break;
            }
            break;
        case 9: case 10: case 11: case 12: case 13: {
            const int k = op >> 8 & 7, t = op >> 11 & 1;
            if (k == 1) {
                if (op >> 12 == 9) { s.ac[t] >>= 16; flags(s.ac[t]); }
                else if (op >> 12 == 10) { if (s.ac[t] < 0) s.ac[t] = s40(-s.ac[t]); flags(s.ac[t]); }
                else if (op >> 12 == 11) flags(s.ac[t]);
                else minus(s.ac[t], s64(s16(s.axh[op >> 12 & 1])) * 65536);
                break;
            }
            const s64 p = op >> 12 == 9 ? mul(s.axl[t], s.axh[t]) : op >> 12 < 12 ? mulx(op >> 12 & 1, t) : mul(mid(op >> 12 & 1), s.axh[t]);
            if (k) { // the product so far goes to an accumulator first
                a = k < 4 ? rounded(product()) : k < 6 ? s40(a + product()) : product();
                flags(a);
            }
            set_product(p);
            break;
        }
        case 14: {
            const bool x = op >> 9 & 1, y = op >> 8 & 1, sub = op >> 10 & 1;
            const s64 p = op & 0x800 ? mul(mid(x), s.axh[y]) : mul(x ? s.axh[0] : s.axl[0], y ? s.axh[1] : s.axl[1]);
            set_product(sub ? product() - p : product() + p);
            break;
        }
        default:
            switch (op >> 9 & 7) {
            case 0: shift(D, 16, false); break;
            case 1: set_product(product() + mul(s.axl[D], s.axh[D])); break;
            case 2: shift(D, -16, false); break;
            case 3: set_product(product() - mul(s.axl[D], s.axh[D])); break;
            case 4: case 5: {
                const s64 before = product();
                a = s40(rounded(before) + (s64(ax(op >> 9 & 1)) & ~s64(0xFFFF)));
                flags(a, u64(before) > u64(a), false);
                break;
            }
            case 6: a = rounded(a); flags(a); break;
            default: a = rounded(product()); flags(a);
            }
        }
    }

    // ---------------------------------------------------------------- everything else
    void begin_loop(u16 count, u16 last) {
        push(kCalls, s.pc);
        push(kLoopEnd, last);
        push(kLoopCount, count);
    }
    void skip() { s.pc = u16(s.pc + (two_words(code_at(s.pc)) ? 2 : 1)); }
    void loop_next(u16 count) { // the next instruction so many times
        if (count) begin_loop(count, u16(s.pc + two_words(code_at(s.pc))));
        else skip();
    }
    void block_loop(u16 count, u16 last) {
        if (count) begin_loop(count, last);
        else { s.pc = last; skip(); }
    }
    void jump(u16 to) {
        const u16 from = s.pc;
        s.pc = to;
        if (to >= from) return;
        // Back to where it was before, and nothing has changed since: the program waits, and only the CPU can end that.
        if (s.seen_pc != to || s.seen_effects != s.effects) {
            s.seen_pc = to;
            s.seen_effects = s.effects;
            s.seen_state = false;
            return;
        }
        State::Seen now;
        now.ac[0] = s.ac[0]; now.ac[1] = s.ac[1];
        std::memcpy(now.regs, s.ar, 8); std::memcpy(now.regs + 4, s.ix, 8); std::memcpy(now.regs + 8, s.wr, 8);
        std::memcpy(now.regs + 12, s.axl, 4); std::memcpy(now.regs + 14, s.axh, 4);
        now.regs[16] = s.prod_l; now.regs[17] = s.prod_m1; now.regs[18] = s.prod_h; now.regs[19] = s.prod_m2;
        now.regs[20] = s.cr; now.regs[21] = s.sr; now.regs[22] = s.top[kLoopCount]; now.regs[23] = s.depth[kCalls];
        if (s.seen_state && !std::memcmp(&now, &s.seen, sizeof now)) s.asleep = look = true;
        s.seen = now;
        s.seen_state = true;
    }
    u16 next() { return code_at(s.pc++); }

    void other(u16 op) {
        const int D = op >> 8 & 1;
        s64& a = s.ac[D];
        if (op >= 0x2000) { // one page of data memory, picked by cr
            const u16 at = u16(s.cr << 8 | (op & 0xFF));
            if (op < 0x2800) load(24 + (op >> 8 & 7), get(at));
            else if (op < 0x2A00) put(at, read(16 + D));
            else if (op >= 0x2C00) put(at, read_held(28 + (op >> 8 & 3)));
            else fail("an unknown instruction", op);
            return;
        }
        if (op >= 0x1C00) { load(op >> 5 & 31, read_held(op & 31)); return; }
        if (op >= 0x1800) {
            const int i = op >> 5 & 3, r = op & 31, k = op >> 7 & 3;
            if (op & 0x200) put(s.ar[i], read_held(r));
            else load(r, get(s.ar[i]));
            if (k) move(i, k == 1 ? -1 : k == 2 ? 1 : s16(s.ix[i]));
            return;
        }
        if (op >= 0x1000) {
            switch (op >> 8 & 15) {
            case 0: loop_next(op & 0xFF); return;
            case 1: { const u16 last = next(); block_loop(op & 0xFF, last); return; }
            case 2: s.sr &= u16(~(1u << (6 + (op & 7)))); return;
            case 3: s.sr |= u16(1u << (6 + (op & 7))); look = true; return;
            case 4: case 5: {
                const int n = op & 0x3F, k = op >> 6 & 3;
                shift(D, k & 1 ? (n ? n - 64 : 0) : n, k > 1);
                return;
            }
            case 6: { const u16 v = next(); put(u16(int8_t(op)), v); return; }
            case 7:
                if (op & 0x10) { if (is(op & 15)) { push(kCalls, s.pc); s.pc = read(op >> 5 & 7); } }
                else if (is(op & 15)) jump(read(op >> 5 & 7));
                return;
            default: return fail("an unknown instruction", op);
            }
        }
        if (op >= 0x0800) { load(24 + (op >> 8 & 7), u16(int8_t(op))); return; }
        if (op >= 0x0600) { minus(a, s64(int8_t(op)) * 65536); return; }
        if (op >= 0x0400) { a = plus(a, s64(int8_t(op)) * 65536); return; }
        if (op >= 0x0200) {
            if ((op & 0xF0) == 0x10) { // program memory as data
                const int i = op & 3, k = op >> 2 & 3;
                load(30 + D, code_at(s.ar[i]));
                if (k) move(i, k == 1 ? -1 : k == 2 ? 1 : s16(s.ix[i]));
                return;
            }
            if (!(op & 0x1F)) {
                const u16 v = next(), m = mid(D);
                switch (op >> 5 & 7) {
                case 0: a = plus(a, s64(s16(v)) * 65536); return;
                case 1: set_mid(D, m ^ v); break;
                case 2: set_mid(D, m & v); break;
                case 3: set_mid(D, m | v); break;
                case 4: minus(a, s64(s16(v)) * 65536); return;
                case 5: s.sr = u16((m & v) == 0 ? s.sr | kLogicZero : s.sr & ~kLogicZero); return;
                case 6: s.sr = u16((m & v) == v ? s.sr | kLogicZero : s.sr & ~kLogicZero); return;
                default: return fail("an unknown instruction", op);
                }
                flags16(mid(D), a != s32(a));
                return;
            }
            const int cc = op & 15;
            switch (op & 0xFFF0) {
            case 0x0270: if (!is(cc)) skip(); return;
            case 0x0290: { const u16 to = next(); if (is(cc)) jump(to); return; }
            case 0x02B0: { const u16 to = next(); if (is(cc)) { push(kCalls, s.pc); s.pc = to; } return; }
            case 0x02D0: if (is(cc)) s.pc = pop(kCalls); return;
            case 0x02F0: if (is(cc)) { s.sr = pop(kData); s.pc = pop(kCalls); look = true; } return;
            case 0x02C0:
                if (op == 0x02CA || op == 0x02CB) { shift(0, -amount(mid(1)), op & 1); return; }
                [[fallthrough]];
            default: return fail("an unknown instruction", op);
            }
        }
        if (op >= 0x00C0) { const u16 at = next(); if (op < 0x00E0) load(op & 31, get(at)); else put(at, read_held(op & 31)); return; }
        if (op >= 0x0080 && op < 0x00A0) { load(op & 31, next()); return; }
        if (op >= 0x0060 && op < 0x0080) { const u16 last = next(); block_loop(read(op & 31), last); return; }
        if (op >= 0x0040 && op < 0x0060) { loop_next(read(op & 31)); return; }
        if (op >= 0x0004 && op < 0x0020) {
            const int i = op & 3;
            if (op >= 0x0010) move(i, s16(s.ix[op >> 2 & 3]));
            else move(i, op < 8 ? -1 : op < 12 ? 1 : -s32(s16(s.ix[i])));
            return;
        }
        if (op == 0x0000) return;
        if (op == 0x0021) { --s.pc; s.asleep = look = true; return; }
        fail("an unknown instruction", op);
    }

    // ---------------------------------------------------------------- the ROM's start program
    bool copy_in(u16* mem, u32 from, u32 bytes, u32 to) {
        from &= 0x03FFFFFF;
        if (u64(from) + bytes > w.ram_size || to + bytes / 2 > 0x1000) return false;
        for (u32 i = 0; i < bytes / 2; ++i) mem[to + i] = u16(w.ram[from + 2 * i] << 8 | w.ram[from + 2 * i + 1]);
        return true;
    }
    void rom(u16 at) {
        if (at == 0x8000) { s.to_rom = true; return; }
        if (at == 0x80B5) { // another program: where it is and where it goes is in the registers
            if (!copy_in(s.code, u32(s.ix[0]) << 16 | s.ix[1], s.ix[3], s.ix[2]) || !copy_in(s.data, u32(s.axh[0]) << 16 | s.axl[0], s.axl[1], s.axh[1]))
                return fail("the next program doesn't fit, words", s.ix[3] / 2u);
            ++s.effects;
            s.pc = s.ar[0];
            return;
        }
        fail("a routine of the ROM", at);
    }

    // One ready-made function for every kind of instruction.
    using Fn = void (*)(Ops&);
    template <int... I> static constexpr std::array<Fn, sizeof...(I)> make_arithmetic(std::integer_sequence<int, I...>) {
        return {{[](Ops& o) { o.template arithmetic<I>(); }...}};
    }
    template <int... I> static constexpr std::array<Fn, sizeof...(I)> make_beside(std::integer_sequence<int, I...>) {
        return {{[](Ops& o) { o.template beside<I>(); }...}};
    }

    void interrupted(u16 enable, u16 vector) {
        push(kCalls, s.pc);
        push(kData, s.sr);
        s.sr &= u16(~enable);
        s.pc = vector;
        ++s.effects;
    }
    void go(u64 until) {
        static constexpr auto kArithmetic = make_arithmetic(std::make_integer_sequence<int, 512>{});
        static constexpr auto kBeside = make_beside(std::make_integer_sequence<int, 256>{});
        for (;;) {
            if (s.steps >= until) return;
            if (look) { // the CPU rang, a sample ended, or the program stops here for now
                look = false;
                if (failed()) return;
                if (end_reached) {
                    end_reached = false;
                    if (s.sr & kEndOn) interrupted(kEndOn, 0x000A);
                }
                if (s.asleep || s.interrupt) return;
                if (s.bell && (s.sr & kBellOn)) { s.bell = false; interrupted(kBellOn, 0x000E); }
            }
            if (s.pc >= 0x1000) {
                if (s.pc < 0x8000) fail("a jump out of the program to", s.pc);
                else rom(s.pc);
                if (failed() || s.to_rom) return;
                continue;
            }
            const u16 op = s.code[s.pc++];
            ++s.steps;
            if (op < 0x3000) other(op);
            else {
                const u8 x = u8(op < 0x4000 ? op & 0x7F : op);
                if (x) kBeside[x](*this);
                kArithmetic[op >> 7](*this);
                if (later) {
                    load(later_reg[0], later_value[0]);
                    if (later > 1) load(later_reg[1], later_value[1]);
                    later = 0;
                }
            }
            if (u16(s.pc - 1) == s.top[kLoopEnd] && s.top[kLoopCount] && s.depth[kLoopCount]) {
                if (--s.top[kLoopCount]) s.pc = s.top[kCalls];
                else { pop(kCalls); pop(kLoopEnd); pop(kLoopCount); }
            }
        }
    }
};

inline bool GcDsp::start(const Wires& w, const Program& p) {
    s = State{};
    error_.clear();
    for (uint16_t& v : s.wr) v = 0xFFFF;
    s.cr = 0xFF;
    s.seen_pc = 0xFFFF;
    Ops o{*this, s, w};
    if (!o.copy_in(s.code, p.code_from, p.code_bytes, p.code_to) || !o.copy_in(s.data, p.data_from, p.data_bytes, p.data_to)) {
        error_ = "the sound program doesn't fit into the chip";
        return false;
    }
    s.pc = p.start;
    return true;
}

inline uint64_t GcDsp::run(const Wires& w, uint64_t cycles) {
    const uint64_t from = s.steps;
    Ops o{*this, s, w};
    o.go(from + cycles);
    if (o.failed()) error_ = o.why;
    return s.steps - from;
}

inline void GcDsp::mail_from_cpu(uint32_t mail) {
    s.from_cpu = mail & 0x7FFFFFFF;
    s.chip_mail = true;
    s.asleep = false;
}
inline uint32_t GcDsp::mail_to_chip() const { return s.from_cpu | (s.chip_mail ? 0x80000000u : 0); }
inline uint32_t GcDsp::mail_to_cpu() const { return (s.to_cpu & 0x7FFFFFFF) | (s.cpu_mail ? 0x80000000u : 0); }
inline void GcDsp::cpu_took_mail() {
    s.cpu_mail = false;
    s.asleep = false;
}
inline void GcDsp::ring() {
    s.bell = true;
    s.asleep = false;
}

} // namespace tnrp

#endif // TNRP_GC_DSP_H
