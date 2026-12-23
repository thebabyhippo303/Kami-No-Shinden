// SPDX-License-Identifier: GPL-3.0-only
#include "place.h"

#include <cstdio>
#include <cstdlib>

namespace {
void expect(bool ok, const char* why) {
    if (!ok) { std::fprintf(stderr, "Placement: %s\n", why); std::exit(1); }
}
} // namespace

int main() {
    using namespace kami::place;
    // PC: 6 performance cores with SMT, the CPU thread on cpu 1 (sibling 2)
    const std::vector<int> perf = {1, 2, 3, 4, 0, 5, 6, 7, 8, 9, 10, 11};
    expect(gx_cpus(perf, {1, 2, 1}) == std::vector<int>({3, 4, 0, 5, 6, 7, 8, 9, 10, 11}), "the GX thread shares the CPU thread's core");
    expect(gx_cpus(perf, {}) == perf, "an unpinned CPU thread takes cores away from the GX thread");
    expect(gx_cpus({0, 1}, {0, 1}).empty(), "a single performance core was given to both threads");
    expect(gx_cpus({0, 1}, {0}).empty(), "one CPU is not enough for the GX thread");

    // 4 small, 3 big, 1 fastest
    Plan p = plan({250, 250, 250, 250, 780, 780, 780, 1024});
    expect(p.active && p.cpu == 0x80 && p.workers == 0x70 && p.helpers == 0x7F && p.others == 0x0F, "1+3+4 device");
    expect(mask_for(p, "sagas-gx", "SDLThread") == 0x70, "GX thread off the big cores");
    expect(mask_for(p, "sagas-decode2", "SDLThread") == 0x70, "decode worker off the big cores");
    expect(mask_for(p, "mali-cmar-backe", "SDLThread") == 0x70, "driver submit thread off the big cores");
    expect(mask_for(p, "mali-utility", "SDLThread") == 0x7F, "driver helper");
    expect(mask_for(p, "SDLThread", "SDLThread") == 0x7F, "a helper with the CPU thread's name");
    expect(mask_for(p, "AudioTrack", "SDLThread") == 0x0F, "any other thread off the small cores");
    // two equally fast cores: the higher-numbered one, the other is the only big core left
    p = plan({300, 300, 300, 300, 300, 300, 1024, 1024});
    expect(p.active && p.cpu == 0x80 && p.workers == 0x7F && p.others == 0x3F, "2+6 device");
    expect(!plan({1024, 1024, 1024, 1024}).active, "equal cores were separated");
    expect(!plan({}).active, "no CPU list");
    expect(!plan({250, 250, 1024}).active, "no big core beside the fastest");

    Follow f;
    expect(!f.step(70, 99) && !f.swapped, "one busy step swapped the threads");
    expect(!f.step(90, 99) && !f.step(70, 99) && !f.swapped, "a broken streak counted");
    expect(f.step(70, 99) && f.swapped, "a full GX thread did not get the fastest core");
    expect(!f.step(95, 70) && f.step(95, 70) && !f.swapped, "the CPU thread did not get the fastest core back");
    std::puts("Placement: ok");
}
