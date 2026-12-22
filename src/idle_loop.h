// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "cpu_abi.h"

#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>
#include <vector>

namespace kami {

// The SDK's SelectThread waits for a runnable thread with
//     bl OSEnableInterrupts
//     loop: lwz rD,RunQueueBits(r13); cmplwi rD,0; beq loop
//     bl OSDisableInterrupts
// While it spins with interrupts on and an empty run queue nothing can change before the next device event, so the
// host may move guest time straight to that event.
struct IdleLoop {
    u32 pc = 0;    // the lwz
    s32 sda = 0;   // RunQueueBits' offset from r13
    explicit operator bool() const { return pc != 0; }
    bool operator==(const IdleLoop& o) const { return pc == o.pc && sda == o.sda; }

    // The three-instruction loop alone, at `at`.
    template<class Read>
    static IdleLoop decode(u32 at, const Read& read) {
        u32 w0, w1, w2;
        if ((at & 3) || !read(at, w0) || !read(at + 4, w1) || !read(at + 8, w2)) return {};
        const u32 rd = (w0 >> 21) & 31;
        if ((w0 & 0xFC1F0000u) != 0x800D0000u || w1 != (0x28000000u | (rd << 16)) || w2 != 0x4182FFF8u) return {};
        return {at, s32(s16(w0 & 0xFFFFu))};
    }

    // Finds the one such loop in the program's code whose neighbours call OSEnableInterrupts and OSDisableInterrupts
    // (known by their first three instructions). Other loops of the same shape wait on other things: they are not
    // taken, and neither is any loop when two qualify.
    template<class Read>
    static IdleLoop find(const std::vector<std::pair<u32, u32>>& text, const Read& read) {
        static constexpr u32 enable[3] = {0x7C6000A6u, 0x60648000u, 0x7C800124u};   // mfmsr r3; ori r4,r3,0x8000; mtmsr r4
        static constexpr u32 disable[3] = {0x7C6000A6u, 0x5464045Eu, 0x7C800124u};  // mfmsr r3; rlwinm r4,r3,0,17,15; mtmsr r4
        IdleLoop hit;
        for (const auto& [first, last] : text)
            for (u32 a = first + 4; a + 16 <= last; a += 4) {
                const IdleLoop l = decode(a, read);
                if (!l || !calls(a - 4, enable, read) || !calls(a + 12, disable, read)) continue;
                if (hit) return {};
                hit = l;
            }
        return hit;
    }

    // "ADDR:SDA", the form --idle takes.
    static bool parse(const std::string& s, IdleLoop& out) {
        const size_t c = s.find(':');
        if (c == std::string::npos) return false;
        out.pc = u32(std::strtoul(s.substr(0, c).c_str(), nullptr, 0));
        out.sda = s32(std::strtol(s.substr(c + 1).c_str(), nullptr, 0));
        return out.pc != 0;
    }
    std::string text() const {
        char b[40];
        std::snprintf(b, sizeof b, "0x%08X:%d", pc, sda);
        return b;
    }

  private:
    template<class Read>
    static bool calls(u32 at, const u32 (&first)[3], const Read& read) {
        u32 w;
        if (!read(at, w) || (w & 0xFC000003u) != 0x48000001u) return false;   // bl
        const u32 to = at + (((w & 0x03FFFFFCu) ^ 0x02000000u) - 0x02000000u);
        for (u32 i = 0; i < 3; ++i) {
            u32 v;
            if (!read(to + 4 * i, v) || v != first[i]) return false;
        }
        return true;
    }
};

} // namespace kami
