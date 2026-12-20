// SPDX-License-Identifier: GPL-3.0-only
#include "gx_preload.h"
#include <array>
#include <cstdio>
#include <cstdlib>

namespace {
void check(bool ok, const char* label) {
    if (!ok) {
        std::fprintf(stderr, "TMEM: %s\n", label);
        std::exit(1);
    }
}
} // namespace

int main() {
    using kami::GxPreload;
    constexpr uint32_t line = GxPreload::line, size = GxPreload::size;
    std::array<uint8_t, 8 * line> ram{};
    for (unsigned i = 0; i < ram.size(); ++i) ram[i] = uint8_t(i + 1);
    GxPreload snapshot;
    snapshot.capture(ram.data(), ram.size(), 0, 0, 0, 0);
    snapshot.capture(ram.data(), ram.size(), 8, 0, 0, 2);
    check(snapshot.bytes.empty(), "no allocation for zero-length or unmapped preloads");

    snapshot.capture(ram.data(), ram.size(), 1, 3, 0, 2);
    check(snapshot.bytes.size() == size && snapshot.bytes[3 * line] == 33 &&
          snapshot.bytes[5 * line - 1] == 96, "two successive lines");
    snapshot.capture(ram.data(), ram.size(), 2, 4, 5, 1);
    check(snapshot.bytes[3 * line] == 33 && snapshot.bytes[4 * line] == 65, "partial updates preserve prior data");
    snapshot.capture(ram.data(), ram.size(), 0, 0x7fff, 0, 4);
    check(snapshot.bytes.back() == 32, "clip at the final line");
    snapshot.capture(ram.data(), ram.size() - 4, 7, 10, 0, 1);
    check(snapshot.bytes[11 * line - 5] == 252 && !snapshot.bytes[11 * line - 4], "bounded source read");

    snapshot.capture(ram.data(), ram.size(), 0, 21, 100, 0x18002);
    check(snapshot.bytes[21 * line] == 1 && snapshot.bytes[100 * line] == 33 &&
          snapshot.bytes[22 * line] == 65 && snapshot.bytes[101 * line] == 97, "alternating RGBA8 banks");
    snapshot.capture(ram.data(), ram.size(), 7, 21, 100, 0x18002);
    check(snapshot.bytes[21 * line] == 1 && snapshot.bytes[100 * line] == 33, "no partial RGBA8 tiles");
    ram.fill(0);
    check(snapshot.bytes[22 * line] == 65, "source can be reused before a save");

    // Fill every byte, including the transfer boundary, then feed the saved
    // image through the very same typed preload sequence as a cold restore.
    for (uint32_t i = 0; i < size; ++i) snapshot.bytes[i] = uint8_t(i * 37u + i / 1021u);
    GxPreload restored;
    std::array<uint32_t, 4> regs{};
    unsigned commands = 0;
    GxPreload::replay([&](uint32_t reg, uint32_t value) {
        check(reg == 0x60u + commands % 4u, "unexpected BP action");
        regs[reg - 0x60u] = value;
        if (reg == 0x63)
            restored.capture(snapshot.bytes.data(), size, regs[0], regs[1], regs[2], regs[3]);
        ++commands;
    });
    check(commands == 8 && restored.bytes == snapshot.bytes, "full 1 MiB round trip");
}
