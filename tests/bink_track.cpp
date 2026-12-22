// SPDX-License-Identifier: GPL-3.0-only
#include "bink_track.h"

#include <cstdio>
#include <cstdlib>

namespace {
void expect(bool ok, const char* why) { if (!ok) { std::fprintf(stderr, "Movie tracking: %s\n", why); std::exit(1); } }
void put(std::vector<u8>& r, u32 o, u32 v) { v = __builtin_bswap32(v); std::memcpy(r.data() + o, &v, 4); }
}

int main() {
    kami::BinkMovie m{"op.bik", 1000, 9000};
    u8 h[32] = {'B', 'I', 'K', 'i'};
    h[8] = 0x2C; h[9] = 1; h[20] = 0x80; h[21] = 2; h[24] = 0xE0; h[25] = 1;   // 300 frames of 640 x 480
    expect(m.header(h) && m.frames == 300 && m.width == 640 && m.height == 480, "header");
    h[0] = 'X';
    expect(!kami::BinkMovie{}.header(h), "took another file for a movie");
    kami::BinkTracker t;
    t.movies = {m, {"b.bik", 9000, 9900, 320, 240, 10}};
    std::vector<u8> ram(0x10000);
    int f = 7;
    expect(!t.step(ram.data(), u32(ram.size()), 1, f), "a movie before any was read");
    expect(!t.disc_read(500, 1), "a read outside every movie");
    const auto* s = t.disc_read(1000, 2);
    expect(s && s->name == "op.bik" && !t.disc_read(2000, 3), "the start of a movie is told once");
    expect(!t.step(ram.data(), u32(ram.size()), 4, f), "a frame without Bink's structure");
    put(ram, 0x400, 640); put(ram, 0x404, 480); put(ram, 0x408, 300); put(ram, 0x40C, 1);
    expect(t.step(ram.data(), u32(ram.size()), 12, f) && f == 0, "frame 0");
    expect(!t.step(ram.data(), u32(ram.size()), 13, f), "the same frame told twice");
    put(ram, 0x40C, 120);
    expect(t.step(ram.data(), u32(ram.size()), 200, f) && f == 119, "a frame after the reads stopped (Bink reads ahead)");
    expect(!t.step(ram.data(), u32(ram.size()), 215, f), "ended too soon");
    expect(t.step(ram.data(), u32(ram.size()), 221, f) && f == -1, "the end of a movie");
    expect(!t.step(ram.data(), u32(ram.size()), 222, f), "the end told twice");
    put(ram, 0x40C, 4000);
    expect(!t.step(ram.data(), u32(ram.size()), 230, f), "a frame past the movie's length");
    std::puts("Movie tracking: ok");
    return 0;
}
