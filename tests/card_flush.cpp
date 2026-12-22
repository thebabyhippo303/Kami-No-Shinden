// SPDX-License-Identifier: GPL-3.0-only
#include "card_flush.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace {
std::vector<uint8_t> read_all(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return {};
    std::fseek(f, 0, SEEK_END);
    const long n = std::ftell(f);
    std::fseek(f, 0, SEEK_SET);
    std::vector<uint8_t> out(n > 0 ? static_cast<size_t>(n) : 0);
    if (!out.empty() && std::fread(out.data(), 1, out.size(), f) != out.size()) out.clear();
    std::fclose(f);
    return out;
}
}  // namespace

int main() {
    using Clock = kami::CardFlush::Clock;
    const auto t0 = Clock::now();
    const std::string path = "test_card_flush_tmp.raw";
    std::remove(path.c_str());

    std::vector<uint8_t> card(2u << 20, 0xFF);
    kami::CardFlush cf;

    // Initial full flush creates the file.
    cf.mark(0, card.size(), card.size(), t0);
    if (cf.due(t0 + std::chrono::milliseconds(199))) return 1;
    if (!cf.due(t0 + std::chrono::milliseconds(200))) return 2;
    if (!cf.flush(path, card)) return 3;
    if (cf.dirty) return 4;
    if (read_all(path) != card) return 5;

    // Rapid burst of 512 x 128-byte page writes (64 KiB) stays coalesced until settle.
    auto t = t0 + std::chrono::milliseconds(300);
    for (size_t i = 0; i < 512; ++i) {
        const size_t off = 0x10000u + i * 128u;
        std::memset(card.data() + off, static_cast<int>((i & 0x7Fu) + 1), 128);
        cf.mark(off, 128, card.size(), t);
        t += std::chrono::milliseconds(1);
        if (cf.due(t)) return 6;
    }
    if (!cf.dirty || cf.dirty_lo != 0x10000u || cf.dirty_hi != 0x20000u) return 7;
    if (!cf.flush_if_due(path, card, t + std::chrono::milliseconds(198))) return 8;
    if (!cf.dirty) return 9;  // must not flush before settle delay
    if (!cf.flush_if_due(path, card, t + std::chrono::milliseconds(199))) return 10;
    if (cf.dirty) return 11;
    if (read_all(path) != card) return 12;

    // Continuous writes longer than kMaxDelay still flush periodically.
    auto tc = t + std::chrono::milliseconds(500);
    card[0x200] = 0x42;
    cf.mark(0x200, 1, card.size(), tc);
    for (int i = 1; i <= 10; ++i) {
        tc += std::chrono::milliseconds(100);
        card[0x200 + static_cast<size_t>(i)] = static_cast<uint8_t>(0x42 + i);
        cf.mark(0x200 + static_cast<size_t>(i), 1, card.size(), tc);
    }
    if (!cf.due(tc)) return 13;
    if (!cf.flush_if_due(path, card, tc)) return 14;
    if (cf.dirty) return 15;
    if (read_all(path) != card) return 16;

    // Empty path (replay mode) never fails.
    cf.mark(0, 64, card.size(), tc);
    if (!cf.flush("", card)) return 17;

    std::remove(path.c_str());
    return 0;
}
