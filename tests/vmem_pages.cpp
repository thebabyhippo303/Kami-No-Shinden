// SPDX-License-Identifier: GPL-3.0-only
#include "vmem_pages.h"

#include <cstdio>
#include <cstdlib>

using namespace kami;
static void check(bool ok, const char* what) {
    if (!ok) { std::fprintf(stderr, "vmem_pages FAILED: %s\n", what); std::exit(1); }
}

int main() {
    constexpr uint32_t kSize = 64 * kVmemPage;
    std::vector<uint8_t> then(kSize, 0), now(kSize, 0);
    check(!any_page_used(then.data(), kSize) && used_pages(then.data(), kSize).empty(), "an empty window has no used page");
    then[0] = 1;                            // the first byte, the last byte, one in the middle of a page
    then[5 * kVmemPage + 1234] = 2;
    then[kSize - 1] = 3;
    const auto pages = used_pages(then.data(), kSize);
    check(pages == std::vector<uint32_t>{0, 5, 63} && any_page_used(then.data(), kSize), "every used page is found");
    std::vector<uint8_t> data;
    for (uint32_t p : pages) data.insert(data.end(), then.begin() + p * kVmemPage, then.begin() + (p + 1) * kVmemPage);
    for (size_t i = 0; i < now.size(); ++i) now[i] = uint8_t(i * 7 + 1); // the game went on
    put_pages(now.data(), kSize, pages, data.data());
    check(now == then, "the window is what it was, with nothing left from later");
    check(pages_valid(pages, kSize) && pages_valid({}, kSize), "good page lists are taken");
    check(!pages_valid({64}, kSize) && !pages_valid({3, 3}, kSize) && !pages_valid({4, 2}, kSize), "bad page lists are refused");
    std::puts("vmem_pages: ok");
}
