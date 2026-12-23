// SPDX-License-Identifier: GPL-3.0-only
#pragma once
// Which CPUs each thread runs on, for processors with unequal cores. The plans are plain functions of the CPU list (tests/place.cpp);
// gc_host.cpp reads that list from sysfs and applies them.
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <vector>

namespace kami::place {

// ---- Linux PCs with performance and efficiency cores
// The GX thread feeds on the CPU thread's stream, and the CPU thread waits for it at every draw-done: it runs on the performance
// cores the CPU thread leaves free. `cpu_core`: the CPU thread's own core, both SMT threads (empty: it is not pinned). Empty result:
// fewer than two CPUs are left, and the GX thread stays with the other renderer threads.
inline std::vector<int> gx_cpus(const std::vector<int>& perf, const std::vector<int>& cpu_core) {
    std::vector<int> out;
    for (int c : perf)
        if (std::find(cpu_core.begin(), cpu_core.end(), c) == cpu_core.end()) out.push_back(c);
    if (out.size() < 2) out.clear();
    return out;
}

// ---- Android: phones and handhelds with big and small cores
// The fastest core goes to the CPU thread alone. The renderer's threads share the other big cores, as one mask rather than one core
// each, so the scheduler can step around load only it can see. Everything else stays on the small cores.
constexpr int kMaxCpus = 32;
struct Plan {
    uint32_t cpu = 0, workers = 0, helpers = 0, others = 0;
    bool active = false;
};
// speed[i]: relative speed of cpu i (0: unknown). Not active when there is nothing to separate.
inline Plan plan(const std::vector<long>& speed) {
    Plan p;
    const int n = std::min<int>(int(speed.size()), kMaxCpus);
    int top = -1;
    for (int i = 0; i < n; ++i)
        if (speed[i] > 0 && (top < 0 || speed[i] >= speed[top])) top = i; // ties: the highest-numbered CPU
    if (top < 0) return p;
    uint32_t big = 0, small = 0;
    int nbig = 0;
    for (int i = 0; i < n; ++i) {
        if (i == top || speed[i] <= 0) continue;
        if (speed[i] * 2 >= speed[top]) { big |= 1u << i; ++nbig; }
        else small |= 1u << i;
    }
    if (!big || !small) return p;
    p.cpu = 1u << top;
    p.workers = nbig >= 2 ? big : big | small; // one big core cannot carry the renderer's threads alone
    p.helpers = big | small;
    p.others = small;
    p.active = true;
    return p;
}

// The CPUs for a thread that is not the CPU thread. `cpu_name`: the CPU thread's name, which the threads it starts keep until they
// name themselves (pipeline compiles): useful anywhere, not worth a big core of their own.
inline uint32_t mask_for(const Plan& p, const char* name, const char* cpu_name) {
    auto starts = [&](const char* with) { return !std::strncmp(name, with, std::strlen(with)); };
    for (const char* w : {"sagas-gx", "sagas-decode", "dsplit", "sagas-gpu", "sagas-render", "mali-cmar"})
        if (starts(w)) return p.workers;
    if (starts("mali-") || !std::strcmp(name, cpu_name)) return p.helpers;
    return p.others;
}

// The fastest core follows the limit: when the GX thread fills its core and the CPU thread has room, they swap, and back when that
// turns around. One step per interval with both threads' use of a core in percent. A change has to hold for two steps, so a loading
// screen or a burst moves nothing.
struct Follow {
    bool swapped = false;
    int streak = 0;
    bool step(long cpu, long gx) { // true: `swapped` changed
        const bool want = swapped ? !(cpu >= 93 && gx <= 80) : (gx >= 93 && cpu <= 80);
        streak = want != swapped ? streak + 1 : 0;
        if (streak < 2) return false;
        swapped = want;
        streak = 0;
        return true;
    }
};

} // namespace kami::place
