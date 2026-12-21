// SPDX-License-Identifier: GPL-3.0-only
#pragma once

#include <algorithm>
#include <vector>

namespace kami {

// Multiple images can share the same runtime and the same set of counters.
// A failed write must leave those counters intact for the next attempt.
template <class Cores, class Lookup>
unsigned flush_profiles(const Cores& cores, bool reset_after_write, Lookup find) {
    std::vector<void*> seen;
    unsigned errors = 0;
    for (const auto& core : cores) {
        void* lib = core.lib;
        if (!lib || std::find(seen.begin(), seen.end(), lib) != seen.end()) continue;
        seen.push_back(lib);
        auto write = reinterpret_cast<int (*)()>(find(lib, "__llvm_profile_write_file"));
        bool bridge = !write;
        // Some NDKs hide compiler-rt symbols. Training builds can export the
        // small forwarding functions instead, keeping the runtime private.
        if (bridge) write = reinterpret_cast<int (*)()>(find(lib, "nimbus_prof_flush"));
        if (!write) continue;
        if (write() != 0) {
            ++errors;
            continue;
        }
        if (reset_after_write) {
            auto reset = reinterpret_cast<void (*)()>(find(lib, bridge ? "nimbus_prof_reset"
                                                                       : "__llvm_profile_reset_counters"));
            if (reset) reset();
        }
    }
    return errors;
}

}  // namespace kami
