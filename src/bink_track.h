// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Which frame of a Bink movie the game is showing, for the renderer's HD movie replacement. The guest is only read.
//
// While a movie streams, Bink's own structure is found in guest RAM by the (width, height, frames) the file's header
// gives - it starts with Width, Height, Frames, FrameNum, big-endian words - and FrameNum (1-based) is read every field.

#include "cpu_abi.h"

#include <cstring>
#include <string>
#include <vector>

namespace kami {

struct BinkMovie {
    std::string name;      // the file's own name ("ch01_1.bik")
    u64 first = 0, last = 0;   // its bytes on the disc
    u32 width = 0, height = 0, frames = 0;

    // From the file's first 32 bytes (little-endian). Returns false when it is not a Bink movie.
    bool header(const u8* h) {
        const auto le = [&](u32 o) { return u32(h[o]) | (u32(h[o + 1]) << 8) | (u32(h[o + 2]) << 16) | (u32(h[o + 3]) << 24); };
        if (std::memcmp(h, "BIK", 3) != 0) return false;
        frames = le(8);
        width = le(20);
        height = le(24);
        return frames && width && height && width <= 4096 && height <= 4096;
    }
};

class BinkTracker {
  public:
    std::vector<BinkMovie> movies;

    // The game reads the disc at `off`. Returns the movie when it is a different one from the last (its decoder can start).
    const BinkMovie* disc_read(u64 off, u64 field) {
        for (size_t i = 0; i < movies.size(); ++i)
            if (off >= movies[i].first && off < movies[i].last) {
                read_field_ = field;
                reading_ = true;
                if (int(i) == cur_) return nullptr;
                cur_ = int(i);
                addr_ = 0;
                searched_ = 0;
                last_frame_ = -1;
                return &movies[i];
            }
        return nullptr;
    }

    // Once per video field. True when what is on screen changed: `frame` >= 0 of `movie()`, or -1 for no movie.
    // A movie is on while its frame number advances. It ends 20 fields after that stops (finished, skipped, or a stale
    // structure left in RAM), not when the disc reads stop: Bink reads ahead of playback.
    bool step(const u8* ram, u32 ram_size, u64 field, int& frame) {
        if (cur_ < 0) return false;
        const BinkMovie& m = movies[size_t(cur_)];
        const bool streaming = reading_ && field < read_field_ + 90;
        if (addr_ && !matches(ram, addr_ - 1, m)) addr_ = 0;
        if (!addr_ && streaming && (!searched_ || field >= searched_ + 8)) {
            searched_ = field;
            for (u32 o = 0; o + 16 <= ram_size; o += 4)
                if (matches(ram, o, m)) { addr_ = o + 1; break; }   // + 1: 0 means not found
        }
        if (addr_) {
            const int f = int(be(ram + addr_ - 1 + 12)) - 1;
            if (f != last_frame_ && f >= 0 && u32(f) < m.frames) {
                last_frame_ = f;
                changed_ = field;
                shown_ = true;
                frame = f;
                return true;
            }
        }
        if (shown_ && field > changed_ + 20) {
            shown_ = false;
            frame = -1;
            return true;
        }
        if (!streaming && !shown_) reading_ = false;
        return false;
    }
    const BinkMovie& movie() const { return movies[size_t(cur_)]; }

  private:
    static u32 be(const u8* p) { u32 v; std::memcpy(&v, p, 4); return __builtin_bswap32(v); }
    static bool matches(const u8* ram, u32 o, const BinkMovie& m) {
        return be(ram + o) == m.width && be(ram + o + 4) == m.height && be(ram + o + 8) == m.frames;
    }
    int cur_ = -1, last_frame_ = -1;
    u32 addr_ = 0;
    u64 read_field_ = 0, searched_ = 0, changed_ = 0;
    bool shown_ = false, reading_ = false;
};

} // namespace kami
