// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

namespace kami {

// Coalesces GameCube memory-card writes onto disk.
// Real games erase 8 KiB sectors and program 128-byte pages in rapid bursts
// (hundreds of EXI commands per save). Rewriting the full multi-MiB image on
// every EXI completion stalls the host thread for seconds on Windows; this
// tracker records the dirty byte span and writes only that span once writes
// settle (or at most kMaxDelay after the first dirty byte), with an immediate
// flush on pause, save-state, and shutdown.
struct CardFlush {
    using Clock = std::chrono::steady_clock;
    using TimePoint = Clock::time_point;

    static constexpr std::chrono::milliseconds kSettleDelay{200};
    static constexpr std::chrono::milliseconds kMaxDelay{1000};

    bool dirty = false;
    size_t dirty_lo = 0;
    size_t dirty_hi = 0;
    TimePoint first_dirty{};
    TimePoint last_dirty{};

    void reset() {
        dirty = false;
        dirty_lo = 0;
        dirty_hi = 0;
    }

    void mark(size_t offset, size_t len, size_t card_size, TimePoint now = Clock::now()) {
        if (card_size == 0 || len == 0 || offset >= card_size) return;
        const size_t hi = std::min(card_size, offset + len);
        if (!dirty) {
            dirty = true;
            dirty_lo = offset;
            dirty_hi = hi;
            first_dirty = now;
        } else {
            dirty_lo = std::min(dirty_lo, offset);
            dirty_hi = std::max(dirty_hi, hi);
        }
        last_dirty = now;
    }

    bool due(TimePoint now) const {
        if (!dirty) return false;
        return (now - last_dirty) >= kSettleDelay || (now - first_dirty) >= kMaxDelay;
    }

    bool flush(const std::string& path, const std::vector<uint8_t>& card) {
        if (!dirty || path.empty() || card.empty()) return true;
        const size_t lo = std::min(dirty_lo, card.size());
        const size_t hi = std::min(dirty_hi, card.size());
        if (hi <= lo) {
            reset();
            return true;
        }

        bool ok = false;
        bool need_full = true;
        if (FILE* f = std::fopen(path.c_str(), "r+b")) {
            long cur_size = -1;
            if (std::fseek(f, 0, SEEK_END) == 0) cur_size = std::ftell(f);
            if (cur_size == static_cast<long>(card.size())) {
                need_full = false;
                const size_t n = hi - lo;
                ok = (std::fseek(f, static_cast<long>(lo), SEEK_SET) == 0) &&
                     (std::fwrite(card.data() + lo, 1, n, f) == n);
            }
            if (std::fclose(f) != 0) ok = false;
        }
        if (need_full) {
            if (FILE* f = std::fopen(path.c_str(), "wb")) {
                ok = (std::fwrite(card.data(), 1, card.size(), f) == card.size());
                if (std::fclose(f) != 0) ok = false;
            }
        }
        if (ok) reset();
        return ok;
    }

    bool flush_if_due(const std::string& path, const std::vector<uint8_t>& card, TimePoint now = Clock::now()) {
        if (!due(now)) return true;
        return flush(path, card);
    }
};

}  // namespace kami
