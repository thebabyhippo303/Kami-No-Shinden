// SPDX-License-Identifier: GPL-3.0-only
// Whole-store recording against the byte-by-byte rule it replaces: same RAM, same pointer, for every size and offset.
#include "gp_record.h"

#include <cstdio>
#include <cstdlib>
#include <vector>

int main() {
    constexpr u32 size = 0x8000;
    std::vector<u8> a(size, 0xEE), b = a;
    const u32 base = 0x80001000u, end = 0x80001000u + 96u;
    u32 wa = base, ba = 0, wb = base, bb = 0, x = 1;
    for (int n = 0; n < 200000; ++n) {
        x = x * 1664525u + 1013904223u;
        const u32 bytes = (x >> 28) & 1 ? 4 : (x >> 27) & 1 ? 2 : (x >> 26) & 1 ? 1 : 8;
        const u64 v = (u64(x) << 32) ^ (x * 2654435761u);
        if ((x >> 8) % 997 == 0) wa = wb = base + ((x >> 12) % 4) * 32u, ba = bb = (x >> 16) % 32u;
        for (int i = int(bytes) - 1; i >= 0; --i) {
            a[(wa + ba) & 0x01FFFFFFu] = u8(v >> (8 * i));
            if (++ba == 32u) { ba = 0; wa = wa == end ? base : wa + 32u; }
        }
        if (!kami::gp_record(b.data(), size, base, end, wb, bb, v, bytes) || wa != wb || ba != bb) {
            std::fprintf(stderr, "Display-list recording: pointer differs at store %d\n", n);
            return 1;
        }
    }
    if (a != b) { std::fprintf(stderr, "Display-list recording: RAM differs\n"); return 1; }
    u32 w = 0x80000000u + size - 2, z = 0;
    if (kami::gp_record(b.data(), size, base, end, w, z, 1, 4)) { std::fprintf(stderr, "Display-list recording: wrote past RAM\n"); return 1; }
    std::puts("Display-list recording: ok");
    return 0;
}
