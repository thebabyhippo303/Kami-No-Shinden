// Copyright (c) 2026 The Nimbus Project. All rights reserved.
// SPDX-License-Identifier: GPL-3.0-only
#include "cadence.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

namespace {
void check(bool ok, const char* msg) {
    if (!ok) {
        std::fprintf(stderr, "FAIL: %s\n", msg);
        std::exit(1);
    }
}
bool approx(double a, double b) { return std::fabs(a - b) < 1e-6; }
} // namespace

int main() {
    // 1. Steady 60 FPS game (1 VI field per flip) — stays 60 even if host lags!
    {
        kami::CadenceTracker t;
        double fps = 0.0;
        for (uint64_t f = 1; f <= 12; ++f) fps = t.observe(f, 60.0);
        check(approx(fps, 0.0), "too few samples before 12 deltas");
        fps = t.observe(13, 60.0);
        check(approx(fps, 60.0), "steady 60 FPS locks at 60");
    }

    // 2. 60 FPS game with occasional hardware-authentic 2-field guest drops (1 in 6 -> 83% 1-field)
    {
        kami::CadenceTracker t;
        uint64_t f = 0;
        double fps = 0.0;
        for (int i = 0; i < 40; ++i) {
            f += (i % 6 == 5) ? 2u : 1u;
            fps = t.observe(f, 60.0);
        }
        check(approx(fps, 60.0), "60 FPS with occasional drops stays 60");
    }

    // 3. Steady 30 FPS game (2 VI fields per flip) — locks at 30 regardless of host speed
    {
        kami::CadenceTracker t;
        double fps = 0.0;
        for (int i = 0; i < 30; ++i) fps = t.observe(uint64_t(i) * 2u, 60.0);
        check(approx(fps, 30.0), "steady 30 FPS locks at 30");
    }

    // 4. 30 FPS game with occasional 1-field or 3-field transition glitches stays 30
    {
        kami::CadenceTracker t;
        uint64_t f = 0;
        double fps = 0.0;
        for (int i = 0; i < 40; ++i) {
            f += (i == 10) ? 1u : (i == 25) ? 3u : 2u;
            fps = t.observe(f, 60.0);
        }
        check(approx(fps, 30.0), "30 FPS with occasional glitch stays 30");
    }

    // 5. Scene switch: 60 FPS gameplay -> 30 FPS cutscene -> back to 60 FPS gameplay
    {
        kami::CadenceTracker t;
        uint64_t f = 0;
        double fps = 0.0;
        for (int i = 0; i < 30; ++i) fps = t.observe(++f, 60.0);
        check(approx(fps, 60.0), "starts at 60 FPS");
        bool saw_neutral = false;
        for (int i = 0; i < 24; ++i) {
            f += 2u;
            fps = t.observe(f, 60.0);
            if (approx(fps, 0.0)) saw_neutral = true;
        }
        check(saw_neutral, "transition passes cleanly through neutral 0.0");
        check(approx(fps, 30.0), "locks to 30 FPS in 30 FPS scene");
        for (int i = 0; i < 24; ++i) fps = t.observe(++f, 60.0);
        check(approx(fps, 60.0), "returns to 60 FPS in 60 FPS scene");
    }

    // 6. 20 FPS cutscene / game (3 VI fields per flip)
    {
        kami::CadenceTracker t;
        double fps = 0.0;
        for (int i = 0; i < 20; ++i) fps = t.observe(uint64_t(i) * 3u, 60.0);
        check(approx(fps, 20.0), "steady 20 FPS locks at 20");
    }

    // 7. Ambiguous alternating 1/2 cadence returns 0.0 (never guesses!)
    {
        kami::CadenceTracker t;
        uint64_t f = 0;
        double fps = 0.0;
        for (int i = 0; i < 30; ++i) {
            f += (i & 1) ? 1u : 2u;
            fps = t.observe(f, 60.0);
        }
        check(approx(fps, 0.0), "ambiguous mixed cadence reports 0.0");
    }

    // 8. Large loading gap (>4 fields) does not corrupt an established cadence; reset clears it
    {
        kami::CadenceTracker t;
        uint64_t f = 0;
        double fps = 0.0;
        for (int i = 0; i < 24; ++i) { f += 2u; fps = t.observe(f, 60.0); }
        check(approx(fps, 30.0), "established 30 FPS");
        f += 180u; // 3-second loading screen
        fps = t.observe(f, 60.0);
        check(approx(fps, 30.0), "loading gap ignored");
        t.reset();
        check(approx(t.current(60.0), 0.0), "reset returns to 0.0");
    }

    std::printf("cadence tests passed\n");
    return 0;
}
