// SPDX-License-Identifier: GPL-3.0-only
// The guest's virtual memory window in a save state.
//
// Games built with the SDK's VM library keep objects in a 32 MiB window at 0x7E000000, backed by ARAM on the console. The host gives that
// window memory of its own, and guest RAM is full of pointers into it. A state without it loads into a game whose objects there
// are gone, or are those of a later moment. The Nimbus 2.4 GameCube host keeps the whole window; here only the pages with something in them.
#ifndef KAMI_VMEM_PAGES_H
#define KAMI_VMEM_PAGES_H

#include <cstdint>
#include <cstring>
#include <vector>

namespace kami {

constexpr uint32_t kVmemPage = 4096;

inline bool page_used(const uint8_t* page) {
    uint64_t any = 0;
    for (uint32_t i = 0; i < kVmemPage; i += 64) {
        uint64_t w[8];
        std::memcpy(w, page + i, sizeof w);
        any |= w[0] | w[1] | w[2] | w[3] | w[4] | w[5] | w[6] | w[7];
        if (any) return true;
    }
    return false;
}

inline std::vector<uint32_t> used_pages(const uint8_t* window, uint32_t size) {
    std::vector<uint32_t> used;
    for (uint32_t p = 0; p < size / kVmemPage; ++p)
        if (page_used(window + size_t(p) * kVmemPage)) used.push_back(p);
    return used;
}

inline bool any_page_used(const uint8_t* window, uint32_t size) {
    for (uint32_t p = 0; p < size / kVmemPage; ++p)
        if (page_used(window + size_t(p) * kVmemPage)) return true;
    return false;
}

// The numbers of pages from a file: each inside the window, and rising, so none comes twice.
inline bool pages_valid(const std::vector<uint32_t>& pages, uint32_t size) {
    for (size_t i = 0; i < pages.size(); ++i)
        if (pages[i] >= size / kVmemPage || (i && pages[i] <= pages[i - 1])) return false;
    return true;
}

// The window as the state had it: `data` holds the pages one after the other, every other page is empty.
inline void put_pages(uint8_t* window, uint32_t size, const std::vector<uint32_t>& pages, const uint8_t* data) {
    size_t next = 0;
    for (uint32_t p = 0; p < size / kVmemPage; ++p) {
        uint8_t* to = window + size_t(p) * kVmemPage;
        if (next < pages.size() && pages[next] == p) std::memcpy(to, data + kVmemPage * next++, kVmemPage);
        else if (page_used(to)) std::memset(to, 0, kVmemPage);
    }
}

} // namespace kami

#endif // KAMI_VMEM_PAGES_H
