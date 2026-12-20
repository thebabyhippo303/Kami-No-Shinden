// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "cpu_abi.h"

namespace kami {

// A profile may name the first instruction of this side-effect-free PowerPC
// polling loop. Recognize the complete loop and the leaf getter. The registers
// and both displacements are read from the program, never assumed from its ID.
struct RetraceWait {
    u32 pc = 0;
    u32 getter = 0;
    u32 load_limit = 0;
    u32 subtract = 0;
    u32 load_count = 0;

    static u32 displacement(u32 word) {
        return ((word & 0xffffu) ^ 0x8000u) - 0x8000u;
    }

    template<class Read>
    static RetraceWait decode(u32 address, const Read& read) {
        if ((address & 3) || address < kRamBase || address > kRamBase + kRamSize - 24) return {};
        u32 w[6];
        for (unsigned i = 0; i < 6; ++i)
            if (!read(address + 4 * i, w[i])) return {};
        if ((w[0] & 0xfc000003u) != 0x48000001u ||  // bl getter (relative)
            (w[1] & 0xffe00003u) != 0x80800000u ||  // lwz r4, disp(rA)
            (w[2] & 0xffe0ffffu) != 0x7c601850u ||  // subf r3, rB, r3
            w[3] != 0x3804ffffu ||                   // addi r0, r4, -1
            w[4] != 0x7c030040u ||                   // cmplw r3, r0
            w[5] != 0x4180ffecu) return {};          // blt back to the call
        // The base pointer and the original count must survive the call and loop.
        if (((w[1] >> 16) & 31) < 13 || ((w[2] >> 16) & 31) < 14) return {};
        const u32 offset = ((w[0] & 0x03fffffcu) ^ 0x02000000u) - 0x02000000u;
        const u32 target = address + offset;
        if (target < kRamBase || target > kRamBase + kRamSize - 8) return {};
        u32 load, ret;
        if (!read(target, load) || !read(target + 4, ret) ||
            (load & 0xffff0003u) != 0x806d0000u || ret != 0x4e800020u) return {}; // lwz r3,disp(r13) / blr
        return {address, target, w[1], w[2], load};
    }

    template<class Read>
    bool waiting(const NimbusCPU& c, bool interrupt_pending, const Read& read) const {
        // Require an already executed, taken back edge. The first trip through
        // the loop and the exit always run in the lifted core.
        if (!pc || c.pc != pc || c.lr != pc + 4 || !(c.msr & kMsrEE) || interrupt_pending ||
            c.exception || c.program_exception || (c.cr >> 29) != 4) return false;
        // A state load, code relocation or DMA write must not leave a stale match.
        const RetraceWait live = decode(pc, read);
        if (live.getter != getter || live.load_limit != load_limit ||
            live.subtract != subtract || live.load_count != load_count) return false;
        const u32 counter = c.gpr[13] + displacement(load_count);
        const u32 period = c.gpr[(load_limit >> 16) & 31] + displacement(load_limit);
        u32 now, length;
        if ((counter | period) & 3u || !read(counter, now) || !read(period, length)) return false;
        const u32 elapsed = now - c.gpr[(subtract >> 16) & 31];  // VI counter wraps
        return length > 1 && elapsed < length - 1 && c.gpr[3] == elapsed &&
               c.gpr[4] == length && c.gpr[0] == length - 1;
    }
};

} // namespace kami
