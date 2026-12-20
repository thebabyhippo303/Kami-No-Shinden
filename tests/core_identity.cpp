// SPDX-License-Identifier: GPL-3.0-only
#include "core_identity.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

static void check(bool pass, const char* label) {
    if (!pass) {
        std::fprintf(stderr, "Identity check failed: %s\n", label);
        std::exit(1);
    }
}

int main() {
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
    // Distinct storage for the same descriptors must pair across processes.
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
}
