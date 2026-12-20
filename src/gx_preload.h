// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace kami {

// The game can reuse its transfer buffer as soon as the preload has finished.
// A register snapshot alone cannot recover old texture bytes from guest RAM.
struct GxPreload {
    static constexpr uint32_t line = 32, size = 1u << 20;
    std::vector<uint8_t> bytes;

    void capture(const uint8_t* ram, uint32_t length, uint32_t source, uint32_t even,
                 uint32_t odd, uint32_t mode) {
        const uint32_t start = (source & 0x1fffffu) * line;
        const uint32_t lines = mode & 0x7fffu;
        if (!ram || !lines || start >= length) return;
        even = (even & 0x7fffu) * line;
        odd = (odd & 0x7fffu) * line;
        const uint8_t* from = ram + start;
        if (bytes.empty()) bytes.resize(size);
        if (((mode >> 15) & 3u) != 3u) {
            const uint32_t n = std::min({lines * line, size - even, length - start});
            std::memcpy(bytes.data() + even, from, n);
            return;
        }
        // RGBA8 alternates even and odd bank lines within each tile.
        const uint32_t tiles = std::min({lines, (length - start) / (2 * line),
                                         (size - even) / line, (size - odd) / line});
        for (uint32_t i = 0; i < tiles; ++i) {
            std::memcpy(bytes.data() + even + i * line, from + 2 * i * line, line);
            std::memcpy(bytes.data() + odd + i * line, from + (2 * i + 1) * line, line);
        }
    }

    // The saved bytes are already in TMEM order. Each of the two contiguous
    // transfers fits the 15-bit line count. No copy, draw, IRQ or token action.
    template<class Put>
    static void replay(const Put& bp) {
        constexpr uint32_t half = size / (2 * line);
        for (uint32_t first : {0u, half}) {
            bp(0x60, first);
            bp(0x61, first);
            bp(0x62, 0);
            bp(0x63, half);
        }
    }
};

} // namespace kami
