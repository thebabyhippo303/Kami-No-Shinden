// SPDX-License-Identifier: GPL-3.0-only
// Save states of a core with matched C.
//
// Some cores run matched C in the place of lifted functions. When such a function calls back into the guest and the
// guest switches threads inside that call, the C function waits on a stack of its own in this PC's memory, and the guest
// holds only a token where the return address would be. No state can hold that stack. So a save first switches off the
// matched functions that make calls (from then on the guest runs the lifted code there), lets the waiting ones return,
// and saves as soon as nothing that can still run holds a token. The Nimbus 2.4 GameCube host saves the same way.
#ifndef KAMI_MATCHED_C_H
#define KAMI_MATCHED_C_H

#include <bitset>
#include <cstdint>
#include <vector>

#include "cpu_abi.h"

namespace kami {

constexpr uint32_t kTokenBase = 0xF1000000u, kTokens = 2048; // the cores' bridge has this many stacks
inline bool is_token(uint32_t w) { return w >= kTokenBase && w < kTokenBase + 4u * kTokens && !(w & 3u); }

// True when something that can still run holds a word `live` says yes to: a register, the saved context of a thread, or a
// thread's stack from its stack pointer up (below it are only remains of earlier calls). The SDK's layout: the list of
// threads at 0x800000DC, the running one at 0x800000E4; OSThread has its context first (0x2C8 bytes, r1 at 4), the next
// thread at 0x2FC and the upper end of its stack at 0x304.
template <class Live>
bool guest_holds(const NimbusCPU& cpu, const uint8_t* ram, uint32_t ram_size, Live live) {
    auto word = [&](uint32_t at) {
        return uint32_t(ram[at]) << 24 | uint32_t(ram[at + 1]) << 16 | uint32_t(ram[at + 2]) << 8 | ram[at + 3];
    };
    auto inside = [&](uint32_t address, uint32_t bytes, uint32_t& at) {
        at = address & 0x3FFFFFFFu;
        return address >= 0x80000000u && !(address & 3u) && at < ram_size && bytes <= ram_size - at;
    };
    for (uint32_t w : {cpu.pc, cpu.lr, cpu.ctr, cpu.srr0})
        if (live(w)) return true;
    for (uint32_t w : cpu.gpr)
        if (live(w)) return true;
    const uint32_t running = word(0xE4);
    uint32_t thread = word(0xDC), t = 0, s = 0;
    for (int i = 0; i < 64 && inside(thread, 0x310, t); ++i, thread = word(t + 0x2FC)) {
        for (uint32_t o = 0; o < 0x2C8; o += 4) // also the running thread's: an interrupt keeps its registers there
            if (live(word(t + o))) return true;
        const uint32_t low = thread == running ? cpu.gpr[1] : word(t + 4), high = word(t + 0x304);
        if (high <= low || high - low > 0x100000u || !inside(low, high - low, s)) continue;
        for (uint32_t o = 0; o + 4 <= high - low; o += 4)
            if (live(word(s + o))) return true;
    }
    return false;
}

class MatchedC {
  public:
    // The core's own exports. A core without one of them can't be waited for.
    uint32_t (*waits)(uint32_t token) = nullptr; // staticrecomp_is_continuation: a C function waits behind this token
    uint8_t* on = nullptr;                       // hy_enabled: one byte for each matched function, 0 = the lifted code runs
    const uint8_t* makes_calls = nullptr;        // sagas_hybrid_has_calls
    const unsigned* count = nullptr;             // hy_repl_count

    bool can_wait() const { return waits && on && makes_calls && count && *count; }

    enum class Save { Later, Now, GiveUp };
    // For a requested save, asked between two runs of the guest until it is no longer Later. After that, end_wait().
    Save wait(const NimbusCPU& cpu, const uint8_t* ram, uint32_t ram_size, uint64_t now, uint64_t second) {
        if (before_.empty()) {
            before_.assign(on, on + *count);
            for (unsigned i = 0; i < *count; ++i)
                if (makes_calls[i]) on[i] = 0;
            began_ = next_ = now;
        }
        if (now < next_) return Save::Later;
        next_ = now + second / 240;
        if (!guest_holds(cpu, ram, ram_size, [&](uint32_t w) { return is_token(w) && waits(w) && !lost_[slot(w)]; }))
            return Save::Now;
        return now - began_ > 5 * second ? Save::GiveUp : Save::Later;
    }
    bool waiting() const { return !before_.empty(); }
    uint64_t waited(uint64_t now) const { return waiting() ? now - began_ : 0; }
    void end_wait() {
        for (size_t i = 0; i < before_.size(); ++i) on[i] = before_[i];
        before_.clear();
    }

    // The C functions that wait while a state is loaded belong to the game from before: nothing returns to them again,
    // and what is left of their tokens in the loaded memory means nothing.
    void state_loaded() {
        if (!waits) return;
        for (uint32_t k = 0; k < kTokens; ++k)
            if (waits(kTokenBase + 4u * k)) lost_.set(k);
    }

  private:
    static uint32_t slot(uint32_t token) { return (token - kTokenBase) / 4u; }
    std::vector<uint8_t> before_; // `on` as it was, while a save waits
    uint64_t began_ = 0, next_ = 0;
    std::bitset<kTokens> lost_;
};

} // namespace kami

#endif // KAMI_MATCHED_C_H
