// SPDX-License-Identifier: GPL-3.0-only
#include "retrace_wait.h"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
void expect(bool ok, const char* why) {
    if (!ok) {
        std::fprintf(stderr, "Retrace wait: %s\n", why);
        std::exit(1);
    }
}
constexpr u32 poll = kRamBase + 0x100, getter = kRamBase + 0x80;
constexpr u32 counter = kRamBase + 0x240, period = kRamBase + 0x260;
struct Memory {
    std::array<u32, 256> words{};
    u32& at(u32 address) { return words.at((address - kRamBase) / 4); }
    bool operator()(u32 address, u32& word) const {
        const u32 off = address - kRamBase;
        if ((off & 3) || off / 4 >= words.size()) return false;
        word = words[off / 4];
        return true;
    }
};
} // namespace

int main() {
    Memory m;
    // Synthetic loop with a backwards call, r18 as object, r30 as start and
    // a negative counter displacement. The register numbers are part of the test.
    m.at(poll)      = 0x48000001u | ((getter - poll) & 0x03fffffcu);
    m.at(poll + 4)  = 0x80800020u | (18u << 16);
    m.at(poll + 8)  = 0x7c601850u | (30u << 16);
    m.at(poll + 12) = 0x3804ffffu;
    m.at(poll + 16) = 0x7c030040u;
    m.at(poll + 20) = 0x4180ffecu;
    m.at(getter)    = 0x806dfff0u;
    m.at(getter+4)  = 0x4e800020u;
    const auto wait = kami::RetraceWait::decode(poll, m);
    expect(wait.pc == poll && wait.getter == getter, "relative call");
    expect(!kami::RetraceWait::decode(poll + 1, m).pc, "misaligned PC");
    expect(!kami::RetraceWait::decode(0xfffffffcu, m).pc, "PC outside RAM");

    NimbusCPU c{};
    c.pc = poll;
    c.lr = poll + 4;
    c.msr = kMsrEE;
    c.cr = 0x90000000; // CR0 LT and summary overflow
    c.gpr[13] = counter + 16;
    c.gpr[18] = period - 32;
    for (u32 start : {0u, 1024u, 0xfffffffeu, 0xffffffffu}) {
        for (u32 n = 0; n <= 8; ++n) {
            for (u32 d = 0; d <= 10; ++d) {
                c.gpr[30] = start;
                m.at(counter) = start + d;
                m.at(period) = c.gpr[4] = n;
                c.gpr[0] = n - 1;
                c.gpr[3] = d;
                expect(wait.waiting(c, false, m) == (n > 1 && d < n - 1), "unsigned threshold or wrapping counter");
            }
        }
    }
    m.at(counter) = c.gpr[30] = 73;
    m.at(period) = c.gpr[4] = 2;
    c.gpr[3] = 0;
    c.gpr[0] = 1;
    expect(wait.waiting(c, false, m), "ordinary wait");
    expect(!wait.waiting(c, true, m), "pending interrupt");
    for (u32* state : {&c.pc, &c.lr, &c.msr, &c.cr, &c.gpr[0], &c.gpr[3], &c.gpr[4], &c.gpr[13], &c.gpr[18]}) {
        const u32 save = *state;
        *state = 0xffffffffu;
        if (state == &c.msr) *state = 0;
        expect(!wait.waiting(c, false, m), "invalid register state");
        *state = save;
    }
    ++m.at(counter);
    expect(!wait.waiting(c, false, m), "counter advanced");
    --m.at(counter);
    ++m.at(period);
    expect(!wait.waiting(c, false, m), "period changed");
    --m.at(period);
    for (u32 address : {poll, poll+4, poll+8, poll+12, poll+16, poll+20, getter, getter+4}) {
        const u32 saved = m.at(address);
        for (unsigned bit = 0; bit < 32; ++bit) {
            m.at(address) = saved ^ (1u << bit);
            expect(!wait.waiting(c, false, m), "modified loop or getter");
        }
        m.at(address) = saved;
    }
    expect(wait.waiting(c, false, m), "restored instructions");
    c.exception = 1;
    expect(!wait.waiting(c, false, m), "processor exception");
    c.exception = 0;
    c.program_exception = 1;
    expect(!wait.waiting(c, false, m), "program exception");
    c.program_exception = 0;

    // Forward call to a different getter, with distinct base registers.
    const u32 forward = poll + 0x80;
    m.at(forward) = m.at(getter);
    m.at(forward + 4) = m.at(getter + 4);
    m.at(poll) = 0x48000001u | (forward - poll);
    m.at(poll + 4) = 0x8080fffcu | (25u << 16);
    m.at(poll + 8) = 0x7c601850u | (22u << 16);
    c.gpr[25] = period + 4;
    c.gpr[22] = 73;
    expect(kami::RetraceWait::decode(poll, m).waiting(c, false, m), "forward call");
    m.at(poll + 4) = 0x80830004u; // pointer aliases the getter result
    expect(!kami::RetraceWait::decode(poll, m).pc, "volatile base register");
    m.at(poll + 4) = 0x8080fffcu | (25u << 16);
    m.at(poll + 8) = 0x7c601850u | (4u << 16);
    expect(!kami::RetraceWait::decode(poll, m).pc, "start aliases length");
}
