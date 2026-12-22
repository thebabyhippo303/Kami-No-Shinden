// SPDX-License-Identifier: GPL-3.0-only
// What a core did during a session replay, written down so that two cores can be compared (--proof FILE).
//
// A core that computes something wrong can still play a recording to its end. It can even leave the same guest RAM
// behind, when the wrong value was only drawn or was overwritten later. So the file holds running numbers over
// everything that leaves the core, one line every 64 fields (about a second of the game):
//
//   field  cycles  ram=…  cpu=…  gx=…/records/bytes  io=…/accesses
//
//   cycles  guest time
//   ram     guest RAM, a 64th of it in each of the 64 fields (RollingRamHash)
//   cpu     the guest's registers at the end of every field so far
//   gx      everything sent to the renderer so far: each record with its data, display lists with their bytes
//   io      every device access so far: direction, address, size, value and guest time
//
// Cores built from the same lifted source write the same file. The first line that differs says when they part, and
// the column says where. The last line is "end FIELDS CYCLES" when the recording was played to its end.
#ifndef KAMI_REPLAY_PROOF_H
#define KAMI_REPLAY_PROOF_H

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "cpu_abi.h"
#include "gx_abi.h"
#include "session_rec.h"

namespace kami {

// A running number that depends on every value and on their order.
struct ProofSum {
    uint64_t h = 0x9ae16a3b2f90404full;
    void add(uint64_t v) {
        h = (h ^ v) * 0x9e3779b97f4a7c15ull;
        h ^= h >> 32;
    }
    void add_bytes(const void* data, size_t n) {
        const uint8_t* p = static_cast<const uint8_t*>(data);
        uint64_t v;
        for (; n >= 8; p += 8, n -= 8) {
            std::memcpy(&v, p, 8);
            add(v);
        }
        v = n;
        if (n) std::memcpy(&v, p, n); // a short tail; its length is part of what the caller adds
        add(v);
    }
};

class ReplayProof {
  public:
    ~ReplayProof() { close(false, 0, 0); }

    bool open(const std::string& path, const std::string& game_id, std::string& error) {
        f_ = std::fopen(path.c_str(), "wb");
        if (!f_) {
            error = "cannot write the proof file: " + path;
            return false;
        }
        std::fprintf(f_, "kami proof 1 %s\n", game_id.c_str());
        return true;
    }
    bool on() const { return f_ != nullptr; }

    // One record as the renderer gets it. Only the fields its type sets are looked at: the others, and the padding
    // behind a draw's vertices, hold whatever was there before. xf: the XF registers after this record.
    void gx(const tnrp::NimbusGxCmd& c, const uint32_t* words, const uint32_t* xf, const uint8_t* ram, uint32_t ram_bytes) {
        gx_bytes_ += c.fifo_delta;
        if (c.type == tnrp::kGxNop) return; // only accounts for bytes, and where one stands depends on the batches
        ++gx_records_;
        gx_.add(c.type);
        switch (c.type) {
        case tnrp::kGxBp:
        case tnrp::kGxCp:
            gx_.add(uint64_t(c.a) << 32 | c.b);
            break;
        case tnrp::kGxXf:
            gx_.add(uint64_t(c.a) << 32 | c.d);
            gx_.add_bytes(words + c.e, size_t(c.d) * 4u);
            break;
        case tnrp::kGxXfIndexed: { // the words come out of guest RAM
            const uint32_t addr = c.b & 0xFFFu, n = ((c.b >> 12) & 0xFu) + 1u;
            gx_.add(uint64_t(c.a) << 32 | c.b);
            if (xf && addr + n <= 0x1100u) gx_.add_bytes(xf + addr, size_t(n) * 4u);
            break;
        }
        case tnrp::kGxDraw:
            gx_.add(uint64_t(c.a) << 32 | c.b);
            gx_.add(c.c);
            gx_.add_bytes(words + c.e, c.b);
            break;
        case tnrp::kGxCallDl: { // the list's bytes stay in guest RAM too
            const uint32_t at = c.a & 0x01FFFFFFu;
            gx_.add(uint64_t(c.a) << 32 | c.b);
            if (ram && uint64_t(at) + c.b <= ram_bytes) gx_.add_bytes(ram + at, c.b);
            break;
        }
        case tnrp::kGxFifoBytes:
            gx_.add(c.a);
            gx_.add_bytes(words + c.e, c.a);
            break;
        default: break;
        }
    }

    void io(bool write, uint32_t addr, uint32_t size, uint64_t value, uint64_t cycles) {
        ++io_accesses_;
        io_.add(uint64_t(addr) << 8 | size << 1 | (write ? 1u : 0u));
        io_.add(value);
        io_.add(cycles);
    }

    // The end of a field, after everything it drew was handed over.
    void field(uint64_t field, uint64_t cycles, const NimbusCPU& cpu, const uint8_t* ram, size_t ram_size) {
        if (!f_) return;
        cpu_.add_bytes(cpu.gpr, sizeof cpu.gpr);
        cpu_.add_bytes(cpu.fpr, sizeof cpu.fpr);
        cpu_.add_bytes(cpu.ps1, sizeof cpu.ps1);
        const uint32_t rest[] = {cpu.pc, cpu.lr, cpu.ctr, cpu.cr, cpu.xer, cpu.fpscr, cpu.msr, cpu.srr0, cpu.srr1};
        cpu_.add_bytes(rest, sizeof rest);
        cpu_.add_bytes(cpu.gqr, sizeof cpu.gqr);
        uint64_t r = 0;
        if (!ram_.step(field, ram, ram_size, r)) return;
        std::fprintf(f_, "%llu %llu ram=%016llx cpu=%016llx gx=%016llx/%llu/%llu io=%016llx/%llu\n", ull(field), ull(cycles), ull(r),
                     ull(cpu_.h), ull(gx_.h), ull(gx_records_), ull(gx_bytes_), ull(io_.h), ull(io_accesses_));
    }

    // whole: the recording was played to its end. False when the file could not be written completely.
    bool close(bool whole, uint64_t fields, uint64_t cycles) {
        if (!f_) return true;
        std::fprintf(f_, "%s %llu %llu cpu=%016llx gx=%016llx/%llu/%llu io=%016llx/%llu\n", whole ? "end" : "stopped", ull(fields),
                     ull(cycles), ull(cpu_.h), ull(gx_.h), ull(gx_records_), ull(gx_bytes_), ull(io_.h), ull(io_accesses_));
        const bool bad = std::ferror(f_) != 0, closed = std::fclose(f_) == 0;
        f_ = nullptr;
        return !bad && closed;
    }

  private:
    static unsigned long long ull(uint64_t v) { return v; }
    FILE* f_ = nullptr;
    RollingRamHash ram_;
    ProofSum cpu_, gx_, io_;
    uint64_t gx_records_ = 0, gx_bytes_ = 0, io_accesses_ = 0;
};

} // namespace kami

#endif // KAMI_REPLAY_PROOF_H
