// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "cpu_abi.h"
#include "gc_lan.h"

#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <string>

namespace kami {

namespace detail {

inline u32 rotr32(u32 x, unsigned n) { return (x >> n) | (x << (32u - n)); }

struct Sha256 {
    u32 h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    u8 buf[64] = {};
    u64 bytes = 0;

    void block(const u8* p) {
        static constexpr u32 k[64] = {
            0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u,
            0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u,
            0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
            0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u, 0x06ca6351u, 0x14292967u,
            0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
            0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
            0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu, 0x682e6ff3u,
            0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u, 0x90befffaU, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};
        u32 w[64];
        for (int i = 0; i < 16; ++i)
            w[i] = (u32(p[i * 4]) << 24) | (u32(p[i * 4 + 1]) << 16) | (u32(p[i * 4 + 2]) << 8) | u32(p[i * 4 + 3]);
        for (int i = 16; i < 64; ++i) {
            const u32 s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
            const u32 s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
            w[i] = w[i - 16] + s0 + w[i - 7] + s1;
        }
        u32 a = h[0], b = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
        for (int i = 0; i < 64; ++i) {
            const u32 S1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
            const u32 ch = (e & f) ^ ((~e) & g);
            const u32 t1 = hh + S1 + ch + k[i] + w[i];
            const u32 S0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
            const u32 maj = (a & b) ^ (a & c) ^ (b & c);
            const u32 t2 = S0 + maj;
            hh = g; g = f; f = e; e = d + t1;
            d = c; c = b; b = a; a = t1 + t2;
        }
        h[0] += a; h[1] += b; h[2] += c; h[3] += d;
        h[4] += e; h[5] += f; h[6] += g; h[7] += hh;
    }

    void update(const void* data, size_t n) {
        const auto* p = static_cast<const u8*>(data);
        size_t fill = size_t(bytes & 63u);
        bytes += n;
        if (fill && fill + n >= 64) {
            std::memcpy(buf + fill, p, 64 - fill);
            block(buf);
            p += 64 - fill;
            n -= 64 - fill;
            fill = 0;
        }
        while (n >= 64) {
            block(p);
            p += 64;
            n -= 64;
        }
        if (n) std::memcpy(buf + fill, p, n);
    }

    std::string hex() {
        const u64 bits = bytes * 8u;
        const u8 one = 0x80u, zero = 0u;
        update(&one, 1);
        while ((bytes & 63u) != 56u) update(&zero, 1);
        u8 len[8];
        for (int i = 0; i < 8; ++i) len[i] = u8(bits >> ((7 - i) * 8));
        update(len, 8);
        char out[65];
        for (int i = 0; i < 8; ++i) std::snprintf(out + i * 8, 9, "%08x", h[i]);
        out[64] = 0;
        return out;
    }
};

} // namespace detail

inline std::string sha256_hex(const void* data, size_t size) {
    detail::Sha256 s;
    if (size) s.update(data, size);
    return s.hex();
}

inline std::string file_sha256_hex(const std::string& path) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return {};
    detail::Sha256 s;
    std::array<u8, 65536> buf{};
    while (size_t n = std::fread(buf.data(), 1, buf.size(), f)) s.update(buf.data(), n);
    const bool bad = std::ferror(f) != 0;
    std::fclose(f);
    return bad ? std::string() : s.hex();
}

// Verified prebuilt 2.4 cross-platform core families (compiled prior to nimbus_core_build_id_v1).
// Every entry maps an exact, unmodified release binary SHA-256 and its module shape (entry PC and
// lifted function count) to its cross-platform family build ID; CoreIdentity::add still hashes the
// loaded module's full function-range and body-hash tables afterwards.
inline const char* approved_prebuilt_core_id(const NimbusModule& mod, const char* file_sha256) {
    if (!file_sha256 || std::strlen(file_sha256) != 64 || mod.module_version != 3 || mod.state_version != 4)
        return nullptr;
    static constexpr const char kFam1[] = "240001e9c7147fb0e66146c08000315400001457db2fa2952c29765000000001";
    static constexpr const char kFam2[] = "240002e99aae631c13da0bc28000524000001aa58563a648663018b900000002";
    static constexpr const char kFam3[] = "240003e93a5c63afc07adb8b80003100000026f1ee74e96793d9caf400000003";
    struct ApprovedCore {
        u32 entry;
        u32 function_count;
        const char* sha256;
        const char* family_id;
    };
    static constexpr ApprovedCore kApproved[] = {
        // Family 1 (entry 0x80003154, 5207 lifted functions)
        {0x80003154u, 5207u, "63f5285b0af44d626ac5a2cac347589923cda9a8da4f305ac08b8d8086450337", kFam1},
        {0x80003154u, 5207u, "c35d4735b0fca198578460badabe0f33fa2747d8819d71026959d58e29feaabe", kFam1},
        {0x80003154u, 5207u, "af5e334ff1fa1dc98f4ba9f9c20d7c68333b1db9ff458b3ddb77c71cf94ae195", kFam1},
        {0x80003154u, 5207u, "9f855335e4b52c77808033631c27a46cbc7580e6b7df1223b4c5db7f4bc6cbe7", kFam1},
        {0x80003154u, 5207u, "b47d1acf4a49d11024d79c95f50cee2398c37d5c28064e98fa06d0a545edc325", kFam1},
        {0x80003154u, 5207u, "7ffd82ce03a11589e18efa54ea1599395e3ae7cf1d9c954de8fd0ab4472921b4", kFam1},
        {0x80003154u, 5207u, "d1c4a3b829d2dfc7e738d3112656f2b26af18b7e09692aa9ab1a308ff61bc62d", kFam1},
        // Family 2 (entry 0x80005240, 6821 lifted functions)
        {0x80005240u, 6821u, "cd2e11f9e5a5663e56b30ba21c75bdb23cad8b70da18e49847048511abc85dd0", kFam2},
        {0x80005240u, 6821u, "563c8638966290bf4b9dd29b51240c06af2d1a12f00d579754cd3d6e8729eac2", kFam2},
        {0x80005240u, 6821u, "8108f00bc8644d04ccba2f83d05fa162203777ea3eea12f095c5ea6d49609acf", kFam2},
        {0x80005240u, 6821u, "401600e8cc8e2c83a427f5a74f6fd2138850dbc2d5a0dcad6d5c72fa639c64d8", kFam2},
        {0x80005240u, 6821u, "c9050921e93c53dbaaa987f7f8824d09b10c56e86f7ee550a1cd340025b8498d", kFam2},
        {0x80005240u, 6821u, "16b480d1806db21858ed5be23e471e5b07bdfb4a782daa3785977359371d93d2", kFam2},
        {0x80005240u, 6821u, "9a668da42f24e8018f0631097e29426663d47ed0c8bf77bb872e7086451343b2", kFam2},
        // Family 3 (entry 0x80003100, 9969 lifted functions)
        {0x80003100u, 9969u, "25c1395e8d755b5aa999a6fbde9ae344808fc5b5ab840e7663ba631ba3a4f2d5", kFam3},
        {0x80003100u, 9969u, "5b5973a149f4d28ea9330428d3a2b5e98d8b2df4d1607db3429e13a9bdc37ef7", kFam3},
        {0x80003100u, 9969u, "69fbb728688f5f44d231678ad2c656d02dd3c7322b00c7acbebf53c0a45ceb0b", kFam3},
        {0x80003100u, 9969u, "98938d500dd5f5978dc126783929d87ef88fc9b9c37d6086f0eb89104e5a4029", kFam3},
        {0x80003100u, 9969u, "de19029732679d5347e94cea53b4a8c62b21bbb7e41fc941b81cd2f2f0ac08f4", kFam3},
    };
    for (const auto& e : kApproved) {
        if (mod.entry == e.entry && mod.function_count == e.function_count && std::strcmp(file_sha256, e.sha256) == 0)
            return e.family_id;
    }
    return nullptr;
}

// Host wall-clock speed selector (EoP Performance -> Game speed / fast-forward).
// 0.0 means uncapped; LAN sessions always lock at 1.0 (100%) so lockstep peers stay in step.
inline double effective_target_speed(bool cli_uncapped, bool lan_on, double ctl_speed) {
    if (cli_uncapped) return 0.0;
    if (lan_on) return 1.0;
    if (!(ctl_speed >= 0.0)) return 1.0;
    return ctl_speed > 16.0 ? 16.0 : ctl_speed;
}

// Emulated CPU clock override (EoP Performance -> CPU clock, 256 = stock 100%).
// Locked to 256 during LAN lockstep so both peers charge identical guest cycles.
inline u32 cpu_clock_cycle_mul(bool lan_on, int frame_rate, int cpu_clock_pct, bool movie_streaming) {
    if (lan_on) return 256u;
    const bool fps60 = (frame_rate == 60);
    int pct = cpu_clock_pct;
    if (pct <= 0) pct = fps60 ? 500 : 100;
    if (fps60 && cpu_clock_pct <= 0 && movie_streaming) pct = 100;
    if (pct <= 100 || pct > 800) return 256u;
    return std::max<u32>(1u, 256u * 100u / u32(pct));
}

inline u64 charge_cycles(u64 cycles, u32 cycle_mul) {
    return cycle_mul == 256u ? cycles : std::max<u64>(1u, (cycles * u64(cycle_mul) + 255u) >> 8);
}

// One identifier for the semantic build across ELF and PE. Native addresses
// and code layout are deliberately absent. This is a compatibility check.
struct CoreIdentity {
    u64 value = lan_fingerprint("kami-core-v1", 12);

    bool add(const NimbusModule& mod, const char* build, u32 rel_id, u32 base, u32 bss, bool gx) {
        if (!build || !mod.function_count || !mod.functions || !mod.hashes) return false;
        for (unsigned i = 0; i < 64; ++i) {
            const char ch = build[i];
            if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f'))) return false;
        }
        if (build[64]) return false;
        const u32 meta[] = {mod.module_version, mod.state_version, mod.state_bytes, mod.entry,
                            mod.function_count, rel_id, base, bss, gx ? 1u : 0u};
        value = lan_fingerprint(mod.game, sizeof mod.game, value);
        value = lan_fingerprint(meta, sizeof meta, value);
        value = lan_fingerprint(build, 64, value);
        value = lan_fingerprint(mod.functions, sizeof(*mod.functions) * mod.function_count, value);
        value = lan_fingerprint(mod.hashes, sizeof(*mod.hashes) * mod.function_count, value);
        return true;
    }
};

} // namespace kami
