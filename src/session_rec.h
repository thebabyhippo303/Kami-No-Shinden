// SPDX-License-Identifier: GPL-3.0-only
// Deterministic GameCube play-session recorder and replayer (KREC v1).
//
// Captures the exact initial Slot A memory-card image at power-on, each VI
// field's latched 4-port pad state, and incremental 64-slice guest-RAM hashes
// so a play session recorded on one device (e.g. Retroid Pocket 5 arm64) can
// be replayed bit-exactly across Android arm64, Linux x86-64, and Windows x64
// for Clang IR PGO and BOLT training and regression verification.
#ifndef KAMI_SESSION_REC_H
#define KAMI_SESSION_REC_H

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace kami {

struct RecPad {
    uint16_t buttons = 0;
    int8_t x = 0, y = 0, cx = 0, cy = 0;
    uint8_t l = 0, r = 0;
};

// Header flags. Guest timing depends on them, so a replay runs the way it was recorded.
constexpr uint32_t kRecBase = 1u;       // always set
constexpr uint32_t kRecIdleSkip = 2u;   // the host found and skipped the SDK idle loop

class RollingRamHash {
  public:
    static constexpr uint64_t kSlices = 64;

    // Feeds slice ((field - 1) % 64) for 1-based `field`. Returns true and
    // writes `out_hash` every 64 fields (field == 64, 128, 192, ...).
    bool step(uint64_t field, const uint8_t* ram, size_t ram_size, uint64_t& out_hash) {
        if (field == 0) return false;
        const uint64_t k = (field - 1u) % kSlices;
        if (k == 0) acc_ = 0xcbf29ce484222325ull ^ field;
        const size_t slice = (ram_size + kSlices - 1u) / kSlices;
        const size_t a = std::min(ram_size, size_t(k) * slice);
        const size_t b = std::min(ram_size, a + slice);
        uint64_t h = acc_;
        for (size_t i = a; i + 8 <= b; i += 8) {
            const uint64_t w = uint64_t(ram[i]) | (uint64_t(ram[i + 1]) << 8) | (uint64_t(ram[i + 2]) << 16) |
                               (uint64_t(ram[i + 3]) << 24) | (uint64_t(ram[i + 4]) << 32) |
                               (uint64_t(ram[i + 5]) << 40) | (uint64_t(ram[i + 6]) << 48) |
                               (uint64_t(ram[i + 7]) << 56);
            h = (h ^ w) * 0x100000001b3ull;
            h ^= h >> 29;
        }
        acc_ = h;
        if (k == kSlices - 1u) {
            out_hash = h;
            return true;
        }
        return false;
    }

  private:
    uint64_t acc_ = 0;
};

namespace detail {
inline bool write_u32_le(FILE* f, uint32_t v) {
    const uint8_t b[4] = {uint8_t(v), uint8_t(v >> 8), uint8_t(v >> 16), uint8_t(v >> 24)};
    return std::fwrite(b, 1, 4, f) == 4;
}
inline bool write_u64_le(FILE* f, uint64_t v) {
    return write_u32_le(f, uint32_t(v)) && write_u32_le(f, uint32_t(v >> 32));
}
inline bool read_u32_le(FILE* f, uint32_t& v) {
    uint8_t b[4];
    if (std::fread(b, 1, 4, f) != 4) return false;
    v = uint32_t(b[0]) | (uint32_t(b[1]) << 8) | (uint32_t(b[2]) << 16) | (uint32_t(b[3]) << 24);
    return true;
}
inline bool read_u64_le(FILE* f, uint64_t& v) {
    uint32_t lo = 0, hi = 0;
    if (!read_u32_le(f, lo) || !read_u32_le(f, hi)) return false;
    v = uint64_t(lo) | (uint64_t(hi) << 32);
    return true;
}
} // namespace detail

class SessionRecorder {
  public:
    ~SessionRecorder() { close(); }

    bool open(const std::string& path, const std::string& game_id, const std::vector<uint8_t>& initial_card,
              std::string& error, uint32_t flags = kRecBase) {
        close();
        f_ = std::fopen(path.c_str(), "wb");
        if (!f_) {
            error = "cannot open session recording file for writing: " + path;
            return false;
        }
        static constexpr uint8_t kMagic[8] = {'K', 'R', 'E', 'C', 1, 0, 0, 0};
        uint8_t gid[8]{};
        std::memcpy(gid, game_id.data(), std::min<size_t>(game_id.size(), 8));
        if (std::fwrite(kMagic, 1, 8, f_) != 8 || std::fwrite(gid, 1, 8, f_) != 8 ||
            !detail::write_u32_le(f_, uint32_t(initial_card.size())) || !detail::write_u32_le(f_, flags | kRecBase) ||
            (!initial_card.empty() &&
             std::fwrite(initial_card.data(), 1, initial_card.size(), f_) != initial_card.size())) {
            error = "cannot write session recording header: " + path;
            close();
            return false;
        }
        std::fflush(f_);
        fields_ = 0;
        checkpoints_ = 0;
        hasher_ = RollingRamHash{};
        return true;
    }

    bool is_open() const { return f_ != nullptr; }
    uint64_t fields() const { return fields_; }
    uint64_t checkpoints() const { return checkpoints_; }

    bool record_field(uint64_t field, const uint8_t* ram, size_t ram_size, uint8_t connected_mask,
                      const RecPad pads[4], std::string& error) {
        if (!f_) return false;
        uint64_t h = 0;
        if (hasher_.step(field, ram, ram_size, h)) {
            const uint8_t tag = 0x02;
            if (std::fwrite(&tag, 1, 1, f_) != 1 || !detail::write_u64_le(f_, field) || !detail::write_u64_le(f_, h)) {
                error = "session recorder write error on RAM checkpoint";
                return false;
            }
            ++checkpoints_;
        }
        const uint8_t hdr[2] = {0x01, uint8_t(connected_mask & 0x0Fu)};
        if (std::fwrite(hdr, 1, 2, f_) != 2) {
            error = "session recorder write error on field pad header";
            return false;
        }
        for (int ch = 0; ch < 4; ++ch) {
            if (!(connected_mask & (1u << ch))) continue;
            const RecPad& p = pads[ch];
            const uint8_t b[8] = {uint8_t(p.buttons), uint8_t(p.buttons >> 8), uint8_t(p.x), uint8_t(p.y),
                                  uint8_t(p.cx),      uint8_t(p.cy),           p.l,          p.r};
            if (std::fwrite(b, 1, 8, f_) != 8) {
                error = "session recorder write error on pad state";
                return false;
            }
        }
        fields_ = field;
        if ((field & 63u) == 0) std::fflush(f_);
        return true;
    }

    void close() {
        if (f_) {
            std::fflush(f_);
            std::fclose(f_);
            f_ = nullptr;
        }
    }

  private:
    FILE* f_ = nullptr;
    uint64_t fields_ = 0;
    uint64_t checkpoints_ = 0;
    RollingRamHash hasher_{};
};

class SessionReplayer {
  public:
    ~SessionReplayer() { close(); }

    bool open(const std::string& path, const std::string& expected_game_id, std::vector<uint8_t>& out_card,
              std::string& error) {
        close();
        f_ = std::fopen(path.c_str(), "rb");
        if (!f_) {
            error = "cannot open session replay file: " + path;
            return false;
        }
        uint8_t magic[8]{}, gid[8]{};
        uint32_t card_bytes = 0, flags = 0;
        if (std::fread(magic, 1, 8, f_) != 8 || std::memcmp(magic, "KREC\x01\x00\x00\x00", 8) != 0 ||
            std::fread(gid, 1, 8, f_) != 8 || !detail::read_u32_le(f_, card_bytes) || !detail::read_u32_le(f_, flags)) {
            error = "invalid or unsupported KREC session header: " + path;
            close();
            return false;
        }
        if (flags & ~(kRecBase | kRecIdleSkip)) {
            error = "session recording was made by a newer Kami-No-Shinden: " + path;
            close();
            return false;
        }
        flags_ = flags;
        const size_t gid_len = strnlen(reinterpret_cast<const char*>(gid), 8);
        const std::string rec_gid(reinterpret_cast<const char*>(gid), gid_len);
        if (!expected_game_id.empty() && rec_gid != expected_game_id) {
            error = "session recording is for game '" + rec_gid + "', loaded disc is '" + expected_game_id + "'";
            close();
            return false;
        }
        if (card_bytes > (64u << 20)) {
            error = "session recording has unreasonable memory-card size";
            close();
            return false;
        }
        out_card.resize(card_bytes);
        if (card_bytes > 0 && std::fread(out_card.data(), 1, card_bytes, f_) != card_bytes) {
            error = "truncated memory-card image in session recording: " + path;
            close();
            return false;
        }
        game_id_ = rec_gid;
        fields_ = 0;
        checkpoints_ok_ = 0;
        checkpoints_bad_ = 0;
        hasher_ = RollingRamHash{};
        return true;
    }

    bool is_open() const { return f_ != nullptr; }
    const std::string& game_id() const { return game_id_; }
    uint32_t flags() const { return flags_; }
    uint64_t fields() const { return fields_; }
    uint64_t checkpoints_ok() const { return checkpoints_ok_; }
    uint64_t checkpoints_bad() const { return checkpoints_bad_; }

    enum class StepResult { kOk, kEof, kMismatch, kCorrupt };

    StepResult next_field(uint64_t field, const uint8_t* ram, size_t ram_size, bool strict_verify,
                          uint8_t& out_connected_mask, RecPad out_pads[4], std::string& error) {
        if (!f_) {
            error = "session replayer not open";
            return StepResult::kCorrupt;
        }
        uint64_t live_hash = 0;
        const bool have_live_hash = hasher_.step(field, ram, ram_size, live_hash);

        for (;;) {
            uint8_t tag = 0;
            const size_t got = std::fread(&tag, 1, 1, f_);
            if (got == 0) return StepResult::kEof;
            if (tag == 0x02) {
                uint64_t rec_field = 0, rec_hash = 0;
                if (!detail::read_u64_le(f_, rec_field) || !detail::read_u64_le(f_, rec_hash)) {
                    error = "truncated RAM checkpoint in session recording";
                    return StepResult::kCorrupt;
                }
                if (!have_live_hash || rec_field != field || rec_hash != live_hash) {
                    ++checkpoints_bad_;
                    char buf[192];
                    std::snprintf(buf, sizeof buf,
                                  "session replay RAM hash mismatch at field %llu (recorded field %llu hash %016llx vs live %016llx)",
                                  (unsigned long long)field, (unsigned long long)rec_field,
                                  (unsigned long long)rec_hash, (unsigned long long)live_hash);
                    error = buf;
                    if (strict_verify) return StepResult::kMismatch;
                } else {
                    ++checkpoints_ok_;
                }
                continue;
            }
            if (tag == 0x01) {
                uint8_t mask = 0;
                if (std::fread(&mask, 1, 1, f_) != 1) {
                    error = "truncated field record in session recording";
                    return StepResult::kCorrupt;
                }
                out_connected_mask = uint8_t(mask & 0x0Fu);
                for (int ch = 0; ch < 4; ++ch) {
                    out_pads[ch] = RecPad{};
                    if (!(out_connected_mask & (1u << ch))) continue;
                    uint8_t b[8]{};
                    if (std::fread(b, 1, 8, f_) != 8) {
                        error = "truncated pad state in session recording";
                        return StepResult::kCorrupt;
                    }
                    out_pads[ch].buttons = uint16_t(b[0]) | (uint16_t(b[1]) << 8);
                    out_pads[ch].x = int8_t(b[2]);
                    out_pads[ch].y = int8_t(b[3]);
                    out_pads[ch].cx = int8_t(b[4]);
                    out_pads[ch].cy = int8_t(b[5]);
                    out_pads[ch].l = b[6];
                    out_pads[ch].r = b[7];
                }
                fields_ = field;
                return StepResult::kOk;
            }
            error = "unknown record tag in session recording";
            return StepResult::kCorrupt;
        }
    }

    void close() {
        if (f_) {
            std::fclose(f_);
            f_ = nullptr;
        }
    }

  private:
    FILE* f_ = nullptr;
    std::string game_id_;
    uint32_t flags_ = 0;
    uint64_t fields_ = 0;
    uint64_t checkpoints_ok_ = 0;
    uint64_t checkpoints_bad_ = 0;
    RollingRamHash hasher_{};
};

} // namespace kami

#endif // KAMI_SESSION_REC_H
