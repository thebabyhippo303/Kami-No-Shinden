// SPDX-License-Identifier: GPL-3.0-only
// Two views of one memory, as fastmem maps guest RAM. A page read as unchanged must hold what it held when armed.
#include "ram_track.h"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <thread>
#ifdef __linux__
#include <sys/mman.h>
#endif

namespace {
void expect(bool ok, const char* why) {
    if (!ok) { std::fprintf(stderr, "RAM tracking: %s\n", why); std::exit(1); }
}
} // namespace

int main() {
#ifndef __linux__
    kami::RamTracker t;
    expect(!t.start({nullptr}, 4096), "claims to track where it cannot");
    std::puts("RAM tracking: not on this system (off, as intended)");
    return 0;
#else
    constexpr size_t pages = 256, size = pages * 4096;
    const int fd = memfd_create("t", 0);
    expect(fd >= 0 && ftruncate(fd, size) == 0, "memfd");
    auto map = [&] { return static_cast<uint8_t*>(mmap(nullptr, size, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0)); };
    uint8_t *a = map(), *b = map();
    kami::RamTracker t;
    if (!t.start({a, b}, size)) { std::puts("RAM tracking: this kernel refuses userfaultfd (skipped)"); return 77; }
    const auto abi = t.abi();
    expect(abi.dirty[0] != 0, "a page never armed reads as unchanged");
    expect(abi.arm(abi.user, 0, pages) == 0, "arm");
    for (size_t p = 0; p < pages; ++p) expect(abi.dirty[p] == 0, "an armed page reads as written");
    b[5 * 4096 + 7] = 42;                                   // through the second view
    expect(abi.dirty[5] != 0 && a[5 * 4096 + 7] == 42, "a write through the other view was missed");
    a[6 * 4096] = 1;
    expect(abi.dirty[6] != 0 && abi.dirty[4] == 0 && abi.dirty[7] == 0, "the wrong page was marked");
    expect(abi.arm(abi.user, pages, 1) != 0 && abi.arm(abi.user, pages - 1, 2) != 0, "armed outside RAM");
    const auto f = t.faults();
    b[5 * 4096 + 8] = 43;
    expect(t.faults() == f, "a page already written stopped its writer again");

    // A writer on both views against a reader that arms, copies and re-checks: an unchanged page is never stale.
    std::atomic<bool> quit{false};
    std::thread w([&] {
        uint32_t x = 1;
        while (!quit) {
            x = x * 1664525u + 1013904223u;
            uint32_t* q = reinterpret_cast<uint32_t*>((x & 64 ? a : b) + (x >> 8) % pages * 4096);
            q[(x >> 20) % 1024] = x;
        }
    });
    std::vector<uint8_t> copy(4096);
    uint64_t kept = 0;
    for (uint32_t i = 0; i < 40000; ++i) {
        const uint32_t p = i % pages;
        if (abi.arm(abi.user, p, 1)) continue;
        std::memcpy(copy.data(), a + p * 4096, 4096);
        if (abi.dirty[p]) continue;
        const bool same = std::memcmp(copy.data(), a + p * 4096, 4096) == 0;
        std::atomic_thread_fence(std::memory_order_seq_cst);
        if (abi.dirty[p] == 0) { expect(same, "a page read as unchanged had changed"); ++kept; }
    }
    quit = true;
    w.join();
    expect(kept > 1000, "the race never kept a page (nothing was tested)");
    expect(abi.arm(abi.user, 0, pages) == 0, "arm before the stop");
    t.stop();
    std::memset(b, 9, size);                                // no writer may be left waiting
    expect(a[size - 1] == 9 && !t.on(), "writes after the stop");
    std::printf("RAM tracking: ok (%llu unchanged reads, %llu writes caught)\n", (unsigned long long)kept,
                (unsigned long long)t.faults());
    return 0;
#endif
}
