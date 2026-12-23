// SPDX-License-Identifier: GPL-3.0-only
#include "matched_c.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

namespace {
uint32_t g_live_token = 0;
uint32_t fake_waits(uint32_t tok) { return tok == g_live_token ? 1u : 0u; }

void wr32(std::vector<uint8_t>& ram, uint32_t addr, uint32_t val) {
    const uint32_t off = addr & 0x3FFFFFFFu;
    ram[off] = uint8_t(val >> 24);
    ram[off + 1] = uint8_t(val >> 16);
    ram[off + 2] = uint8_t(val >> 8);
    ram[off + 3] = uint8_t(val);
}

void check(bool ok, const char* msg) {
    if (!ok) {
        std::fprintf(stderr, "matched_c test FAILED: %s\n", msg);
        std::exit(1);
    }
}
} // namespace

int main() {
    constexpr uint32_t kRam = 24u << 20;
    std::vector<uint8_t> ram(kRam, 0);
    NimbusCPU cpu{};
    const uint32_t tok0 = kami::kTokenBase + 16;
    const uint32_t tok1 = kami::kTokenBase + 32;

    check(kami::is_token(tok0), "token in range");
    check(!kami::is_token(tok0 + 1), "unaligned token rejected");
    check(!kami::is_token(0x80003100u), "normal PC rejected");

    // 1. Token in register detected
    cpu.lr = tok0;
    check(kami::guest_holds(cpu, ram.data(), kRam, kami::is_token), "token in LR");
    cpu.lr = 0;
    check(!kami::guest_holds(cpu, ram.data(), kRam, kami::is_token), "clean state");

    // 2. Active thread stack: above r1 is live, below r1 is ignored
    const uint32_t th_run = 0x80100000u;
    const uint32_t stack_top = 0x80200000u;
    wr32(ram, 0x800000DCu, th_run);
    wr32(ram, 0x800000E4u, th_run);
    wr32(ram, th_run + 0x304, stack_top);
    cpu.gpr[1] = stack_top - 0x40;
    wr32(ram, stack_top - 0x80, tok0); // below SP -> dead frame
    check(!kami::guest_holds(cpu, ram.data(), kRam, kami::is_token), "below SP ignored");
    wr32(ram, stack_top - 0x10, tok0); // above SP -> live frame
    check(kami::guest_holds(cpu, ram.data(), kRam, kami::is_token), "above SP detected");
    wr32(ram, stack_top - 0x10, 0);

    // 3. Inactive thread saved context
    const uint32_t th_wait = 0x80101000u;
    wr32(ram, th_run + 0x2FC, th_wait);
    wr32(ram, th_wait + 0x198, tok1); // saved LR in OSContext
    check(kami::guest_holds(cpu, ram.data(), kRam, kami::is_token), "inactive thread context detected");

    // 4. MatchedC wait lifecycle
    uint8_t on[3] = {1, 1, 1};
    const uint8_t calls[3] = {0, 1, 0};
    const unsigned cnt = 3;
    kami::MatchedC mc;
    mc.waits = fake_waits;
    mc.on = on;
    mc.makes_calls = calls;
    mc.count = &cnt;
    check(mc.can_wait(), "can_wait");

    g_live_token = tok1;
    const uint64_t hz = 486000000ull;
    check(mc.wait(cpu, ram.data(), kRam, 1000, hz) == kami::MatchedC::Save::Later, "waits while token live");
    check(on[0] == 1 && on[1] == 0 && on[2] == 1, "only makes_calls disabled during wait");
    check(mc.waiting(), "waiting flag set");
    check(mc.wait(cpu, ram.data(), kRam, 1000 + 6 * hz, hz) == kami::MatchedC::Save::GiveUp, "gives up after 5s");
    mc.end_wait();
    check(on[0] == 1 && on[1] == 1 && on[2] == 1 && !mc.waiting(), "end_wait restores flags");

    // Token clears -> Now
    wr32(ram, th_wait + 0x198, 0);
    check(mc.wait(cpu, ram.data(), kRam, 2000, hz) == kami::MatchedC::Save::Now, "returns Now when clear");
    mc.end_wait();

    // state_loaded ignores leaked tokens from pre-load
    wr32(ram, th_wait + 0x198, tok1);
    mc.state_loaded();
    check(mc.wait(cpu, ram.data(), kRam, 3000, hz) == kami::MatchedC::Save::Now, "lost token ignored after load");
    mc.end_wait();

    std::puts("matched_c: ok");
    return 0;
}
