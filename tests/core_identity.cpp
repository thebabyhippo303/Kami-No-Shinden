// SPDX-License-Identifier: GPL-3.0-only
#include "core_identity.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

static void check(bool pass, const char* label) {
    if (!pass) {
        std::fprintf(stderr, "Identity check failed: %s\n", label);
        std::exit(1);
    }
}

int main() {
    // 1. SHA-256 vectors.
    check(kami::sha256_hex("", 0) == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855",
          "sha256 empty");
    check(kami::sha256_hex("abc", 3) == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad",
          "sha256 abc");
    const std::string long_msg(1000, 'a');
    check(kami::sha256_hex(long_msg.data(), long_msg.size()) ==
              "41edece42d63e8d9bf515a9ba6932e1c20cbc9f5a5d134645adb5db1b9737ea3",
          "sha256 multi-block");

    // 2. DIY build-ID CoreIdentity checks.
    NimbusCodeRange functions[] = {{0x80001000, 0x80001008}, {0x80001008, 0x80001010}};
    u64 hashes[] = {19, 23};
    NimbusModule module{};
    module.module_version = 3;
    module.state_version = 4;
    module.state_bytes = 352;
    module.entry = functions[0].begin;
    module.function_count = 2;
    module.functions = functions;
    module.hashes = hashes;
    std::memcpy(module.game, "TEST01", 6);
    const std::string a(64, 'a'), b(64, 'b');

    kami::CoreIdentity first;
    check(!first.add(module, nullptr, 0, 0, 0, true), "missing ID");
    check(!first.add(module, "abc", 0, 0, 0, true), "truncated ID");
    check(!first.add(module, std::string(64, 'z').c_str(), 0, 0, 0, true), "invalid ID");
    check(first.add(module, a.c_str(), 0, 0, 0, true), "valid ID");
    auto fingerprint = [&](const std::string& id) {
        kami::CoreIdentity x;
        check(x.add(module, id.c_str(), 0, 0, 0, true), "second build");
        return x.value;
    };
    kami::LanIdentity host{}, peer{};
    host.core = first.value;
    u64 copy[] = {19, 23};
    module.hashes = copy;
    peer.core = fingerprint(a);
    check(!kami::lan_refusal(host, peer), "matching cores");
    peer.core = fingerprint(b);
    const char* reason = kami::lan_refusal(host, peer);
    check(reason && std::strstr(reason, "core") && std::strlen(reason) <= 96, "recipe mismatch");
    copy[1] ^= 1;
    check(fingerprint(a) != host.core, "different function body");
    copy[1] ^= 1;
    ++functions[1].limit;
    check(fingerprint(a) != host.core, "different function bounds");
    --functions[1].limit;
    auto second = first, third = first;
    check(second.add(module, a.c_str(), 2, 0x80300000, 0, true), "REL image");
    check(third.add(module, a.c_str(), 2, 0x80400000, 0, true), "alternate placement");
    check(second.value != first.value && second.value != third.value, "image count and placement");
    module.hashes = nullptr;
    check(!first.add(module, a.c_str(), 0, 0, 0, true), "missing hash array");
    peer = host;
    ++peer.options;
    check(kami::lan_refusal(host, peer), "options");
    peer = host;
    ++peer.disc;
    check(kami::lan_refusal(host, peer), "disc");

    // 3. Verified prebuilt 2.4 cross-platform core pairing & loud-stop rejection.
    auto check_family = [](u32 entry, u32 nfn, const char* linux_v3, const char* linux_base, const char* win_zip,
                           const char* win_fb, const char* android_so) {
        std::vector<NimbusCodeRange> fns(nfn, {entry, entry + 4});
        std::vector<u64> hs(nfn, 0x123456789abcdef0ull);
        NimbusModule m{};
        m.module_version = 3;
        m.state_version = 4;
        m.state_bytes = 3536;
        m.entry = entry;
        m.function_count = nfn;
        m.functions = fns.data();
        m.hashes = hs.data();
        std::memcpy(m.game, "TEST24", 6);

        const char* id_lv3 = kami::approved_prebuilt_core_id(m, linux_v3);
        const char* id_lbase = kami::approved_prebuilt_core_id(m, linux_base);
        const char* id_wzip = kami::approved_prebuilt_core_id(m, win_zip);
        const char* id_wfb = kami::approved_prebuilt_core_id(m, win_fb);
        const char* id_and = kami::approved_prebuilt_core_id(m, android_so);
        check(id_lv3 && id_lbase && id_wzip && id_wfb && id_and, "all 3 platforms recognized");

        auto cid = [&](const char* bid) {
            kami::CoreIdentity ci;
            check(ci.add(m, bid, 0, 0, 0, true), "prebuilt CoreIdentity::add");
            return ci.value;
        };
        const u64 base_val = cid(id_lv3);
        check(cid(id_lbase) == base_val, "linux base matches v3");
        check(cid(id_wzip) == base_val, "windows zip matches linux");
        check(cid(id_wfb) == base_val, "windows core-fallback matches linux");
        check(cid(id_and) == base_val, "android matches desktop");

        // DIY build of the exact same game must loudly refuse pairing against prebuilt 2.4.
        kami::LanIdentity prebuilt_peer{}, diy_peer{};
        prebuilt_peer.core = base_val;
        diy_peer.core = cid(std::string(64, 'c').c_str());
        const char* mix_refusal = kami::lan_refusal(prebuilt_peer, diy_peer);
        check(mix_refusal && std::strstr(mix_refusal, "core"), "prebuilt vs DIY refused");

        // Unknown digest or mismatched function count must return nullptr (loud stop).
        check(!kami::approved_prebuilt_core_id(m, std::string(64, '0').c_str()), "unknown digest rejected");
        ++m.function_count;
        check(!kami::approved_prebuilt_core_id(m, linux_v3), "shape mismatch rejected");
    };

    check_family(0x80003154u, 5207u,
                 "63f5285b0af44d626ac5a2cac347589923cda9a8da4f305ac08b8d8086450337",
                 "c35d4735b0fca198578460badabe0f33fa2747d8819d71026959d58e29feaabe",
                 "b47d1acf4a49d11024d79c95f50cee2398c37d5c28064e98fa06d0a545edc325",
                 "7ffd82ce03a11589e18efa54ea1599395e3ae7cf1d9c954de8fd0ab4472921b4",
                 "d1c4a3b829d2dfc7e738d3112656f2b26af18b7e09692aa9ab1a308ff61bc62d");
    check_family(0x80005240u, 6821u,
                 "cd2e11f9e5a5663e56b30ba21c75bdb23cad8b70da18e49847048511abc85dd0",
                 "563c8638966290bf4b9dd29b51240c06af2d1a12f00d579754cd3d6e8729eac2",
                 "c9050921e93c53dbaaa987f7f8824d09b10c56e86f7ee550a1cd340025b8498d",
                 "16b480d1806db21858ed5be23e471e5b07bdfb4a782daa3785977359371d93d2",
                 "9a668da42f24e8018f0631097e29426663d47ed0c8bf77bb872e7086451343b2");
    check_family(0x80003100u, 9969u,
                 "25c1395e8d755b5aa999a6fbde9ae344808fc5b5ab840e7663ba631ba3a4f2d5",
                 "5b5973a149f4d28ea9330428d3a2b5e98d8b2df4d1607db3429e13a9bdc37ef7",
                 "69fbb728688f5f44d231678ad2c656d02dd3c7322b00c7acbebf53c0a45ceb0b",
                 "98938d500dd5f5978dc126783929d87ef88fc9b9c37d6086f0eb89104e5a4029",
                 "de19029732679d5347e94cea53b4a8c62b21bbb7e41fc941b81cd2f2f0ac08f4");

    // 4. Host speed-selector & CPU-clock helpers.
    check(kami::effective_target_speed(false, false, 1.0) == 1.0, "normal speed");
    check(kami::effective_target_speed(false, false, 2.0) == 2.0, "200% speed");
    check(kami::effective_target_speed(false, false, 0.5) == 0.5, "50% speed");
    check(kami::effective_target_speed(false, false, 0.0) == 0.0, "0% uncapped speed");
    check(kami::effective_target_speed(false, true, 3.0) == 1.0, "LAN locks speed to 100%");
    check(kami::effective_target_speed(false, true, 0.0) == 1.0, "LAN blocks uncapped speed");
    check(kami::effective_target_speed(true, false, 1.0) == 0.0, "CLI --uncapped overrides menu");
    check(kami::effective_target_speed(true, true, 0.5) == 1.0, "LAN overrides CLI --uncapped");

    check(kami::cpu_clock_cycle_mul(false, 0, 0, false) == 256u, "stock auto clock");
    check(kami::cpu_clock_cycle_mul(false, 0, 200, false) == 128u, "200% CPU clock");
    check(kami::cpu_clock_cycle_mul(false, 60, 0, false) == 51u, "auto 500% at 60 fps");
    check(kami::cpu_clock_cycle_mul(false, 60, 0, true) == 256u, "movie guard restores 100%");
    check(kami::cpu_clock_cycle_mul(true, 60, 500, false) == 256u, "LAN locks CPU clock to 100%");
    check(kami::charge_cycles(1000, 256u) == 1000u, "stock cycle charge");
    check(kami::charge_cycles(1000, 128u) == 500u, "200% cycle charge");
}
