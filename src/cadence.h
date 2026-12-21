// Copyright (c) 2026 The Nimbus Project. All rights reserved.
// SPDX-License-Identifier: GPL-3.0-only
// Guest VI-field cadence detector for automatic native target-FPS reporting.
//
// Measures the number of guest VI fields between consecutive display copies
// (EFB -> XFB presents). Because VI fields advance in guest time rather than
// host wall time, this measurement is completely independent of host CPU/GPU
// speed: a 60 FPS game lagging at 50% host speed still presents every 1 guest
// VI field (target 60), while a 30 FPS game running at 100% or 300% speed
// still presents every 2 guest VI fields (target 30).
//
// Returns 0.0 whenever fewer than kMinSamples frames have been observed or
// the recent window is ambiguous/mixed, so the HUD can fall back to a plain
// neutral FPS number instead of guessing a target.
#pragma once

#include <cstdint>

namespace kami {

struct CadenceTracker {
    static constexpr unsigned kWindow = 24;
    static constexpr unsigned kMinSamples = 12;

    uint64_t last_field = 0;
    bool has_last = false;
    uint8_t ring[kWindow]{};
    unsigned head = 0;
    unsigned count = 0;

    void reset() {
        last_field = 0;
        has_last = false;
        head = 0;
        count = 0;
    }

    double current(double vi_hz) const {
        if (count < kMinSamples || vi_hz <= 0.0) return 0.0;
        unsigned c1 = 0, c2 = 0, c3 = 0;
        for (unsigned i = 0; i < count; ++i) {
            if (ring[i] == 1) ++c1;
            else if (ring[i] == 2) ++c2;
            else if (ring[i] == 3) ++c3;
        }
        // Require >= 75% agreement in the rolling window so single dropped
        // frames never flip a 60 FPS game to 30, and mixed cadences report 0.
        if (c1 * 4u >= count * 3u) return vi_hz;
        if (c2 * 4u >= count * 3u) return vi_hz / 2.0;
        if (c3 * 4u >= count * 3u) return vi_hz / 3.0;
        return 0.0;
    }

    double observe(uint64_t field, double vi_hz) {
        if (has_last && field > last_field) {
            const uint64_t d = field - last_field;
            if (d >= 1u && d <= 4u) {
                ring[head] = static_cast<uint8_t>(d);
                head = (head + 1u) % kWindow;
                if (count < kWindow) ++count;
            }
        }
        last_field = field;
        has_last = true;
        return current(vi_hz);
    }
};

} // namespace kami
