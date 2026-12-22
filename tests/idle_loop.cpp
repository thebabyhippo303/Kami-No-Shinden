// SPDX-License-Identifier: GPL-3.0-only
#include "idle_loop.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
void expect(bool ok, const char* why) {
    if (!ok) { std::fprintf(stderr, "Idle loop: %s\n", why); std::exit(1); }
}
constexpr u32 base = kRamBase + 0x3000, enable = base + 0x400, disable = base + 0x480;
struct Memory {
    std::array<u32, 512> w{};
    u32& at(u32 a) { return w.at((a - base) / 4); }
    bool operator()(u32 a, u32& v) const {
        const u32 off = a - base;
        if ((off & 3) || off / 4 >= w.size()) return false;
        v = w[off / 4];
        return true;
    }
    void bl(u32 from, u32 to) { at(from) = 0x48000001u | ((to - from) & 0x03FFFFFCu); }
    void loop(u32 a, u32 reg, s16 sda) {
        at(a) = 0x800D0000u | (reg << 21) | u16(sda);
        at(a + 4) = 0x28000000u | (reg << 16);
        at(a + 8) = 0x4182FFF8u;
    }
    void select_thread(u32 a, u32 reg, s16 sda) { bl(a - 4, enable); loop(a, reg, sda); bl(a + 12, disable); }
};
Memory program() {
    Memory m;
    const u32 e[3] = {0x7C6000A6u, 0x60648000u, 0x7C800124u}, d[3] = {0x7C6000A6u, 0x5464045Eu, 0x7C800124u};
    for (u32 i = 0; i < 3; ++i) { m.at(enable + 4 * i) = e[i]; m.at(disable + 4 * i) = d[i]; }
    return m;
}
} // namespace

int main() {
    const std::vector<std::pair<u32, u32>> text{{base, base + 0x800}};
    Memory m = program();
    expect(!kami::IdleLoop::find(text, m), "found a loop in a program without one");
    m.loop(base + 0x200, 0, -26928);                       // same shape, no interrupt calls around it
    expect(!kami::IdleLoop::find(text, m), "took a loop that waits on something else");
    m.select_thread(base + 0x100, 0, -28064);
    auto l = kami::IdleLoop::find(text, m);
    expect(l.pc == base + 0x100 && l.sda == -28064, "missed SelectThread's loop");
    kami::IdleLoop back;
    expect(kami::IdleLoop::parse(l.text(), back) && back == l, "ADDR:SDA does not survive a round trip");
    expect(!kami::IdleLoop::parse("0x80001000", back), "accepted an address without an offset");
    Memory other = m;
    other.select_thread(base + 0x300, 5, 64);
    expect(!kami::IdleLoop::find(text, other), "chose between two candidates");
    Memory swapped = m;
    swapped.bl(base + 0x100 - 4, disable);
    expect(!kami::IdleLoop::find(text, swapped), "accepted a loop with interrupts off");
    Memory wrong = m;
    wrong.at(base + 0x104) = 0x28050000u;                  // compares another register
    expect(!kami::IdleLoop::find(text, wrong), "accepted a compare of another register");
    std::puts("Idle loop: ok");
    return 0;
}
