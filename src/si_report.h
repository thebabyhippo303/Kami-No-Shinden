// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "cpu_abi.h"

#include <algorithm>
#include <cstdint>

namespace kami {

// Standard GameCube controller mode-3 button bits (upper 16 bits of SICxINBUFH / direct 0x40 report).
constexpr u32 kSiPadRight = 0x0002u;
constexpr u32 kSiPadLeft = 0x0001u;
constexpr u32 kSiPadDown = 0x0004u;
constexpr u32 kSiPadUp = 0x0008u;
constexpr u32 kSiPadZ = 0x0010u;
constexpr u32 kSiPadR = 0x0020u;
constexpr u32 kSiPadL = 0x0040u;
constexpr u32 kSiPadUseOrigin = 0x0080u;
constexpr u32 kSiPadA = 0x0100u;
constexpr u32 kSiPadB = 0x0200u;
constexpr u32 kSiPadX = 0x0400u;
constexpr u32 kSiPadY = 0x0800u;
constexpr u32 kSiPadStart = 0x1000u;

inline void si_pack_mode3_words(u32 buttons, int32_t x, int32_t y, int32_t cx, int32_t cy, int32_t l, int32_t r,
                                u32& hi, u32& lo) {
    auto axis = [](int32_t v) { return u32(std::clamp<int32_t>(v, -128, 127) + 128); };
    hi = (((buttons & 0x1F7Fu) | kSiPadUseOrigin) << 16) | (axis(x) << 8) | axis(y);
    lo = (axis(cx) << 24) | (axis(cy) << 16) |
         (u32(std::clamp<int32_t>(l, 0, 255)) << 8) | u32(std::clamp<int32_t>(r, 0, 255));
}

inline void si_pack_mode3_bytes(u32 buttons, int32_t x, int32_t y, int32_t cx, int32_t cy, int32_t l, int32_t r,
                                uint8_t out[8]) {
    u32 hi = 0, lo = 0;
    si_pack_mode3_words(buttons, x, y, cx, cy, l, r, hi, lo);
    out[0] = uint8_t(hi >> 24);
    out[1] = uint8_t(hi >> 16);
    out[2] = uint8_t(hi >> 8);
    out[3] = uint8_t(hi);
    out[4] = uint8_t(lo >> 24);
    out[5] = uint8_t(lo >> 16);
    out[6] = uint8_t(lo >> 8);
    out[7] = uint8_t(lo);
}

} // namespace kami
