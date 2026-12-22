// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include "cpu_abi.h"

#include <cstring>

namespace kami {

// A display list being recorded: with the CP link off, gather-pipe stores go to guest RAM at the CPU FIFO's write
// pointer in 32-byte bursts that wrap from the FIFO's end to its base, as the console's processor interface does.
// A game that builds its lists while it plays (Skies of Arcadia) stores some 16,000 words a field this way.
// Returns false (nothing more is written) when a byte would fall outside RAM.
inline bool gp_record(u8* ram, u32 ram_size, u32 base, u32 end, u32& wptr, u32& burst, u64 value, u32 size) {
    const u32 at = (wptr + burst) & 0x01FFFFFFu;
    if (burst + size <= 32u && at <= ram_size - size) { // the whole store lies in this burst
        if (size == 4) {
            const u32 v = __builtin_bswap32(u32(value));
            std::memcpy(ram + at, &v, 4);
        } else if (size == 2) {
            const u16 v = __builtin_bswap16(u16(value));
            std::memcpy(ram + at, &v, 2);
        } else if (size == 1) {
            ram[at] = u8(value);
        } else {
            for (u32 i = 0; i < size; ++i) ram[at + i] = u8(value >> (8 * (size - 1 - i)));
        }
        burst += size;
        if (burst == 32u) {
            burst = 0;
            wptr = wptr == end ? base : wptr + 32u;
        }
        return true;
    }
    for (u32 i = size; i-- > 0;) {
        const u32 a = (wptr + burst) & 0x01FFFFFFu;
        if (a >= ram_size) return false;
        ram[a] = u8(value >> (8 * i));
        if (++burst == 32u) {
            burst = 0;
            wptr = wptr == end ? base : wptr + 32u;
        }
    }
    return true;
}

} // namespace kami
