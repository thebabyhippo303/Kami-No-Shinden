// SPDX-License-Identifier: GPL-3.0-only
#pragma once
#include "cpu_abi.h"
#include "gc_lan.h"

namespace kami {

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
