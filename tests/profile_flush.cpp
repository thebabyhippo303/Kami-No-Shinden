// SPDX-License-Identifier: GPL-3.0-only
#include "profile_flush.h"
#include <cstring>
#include <vector>

namespace {
struct Image { void* lib; };
int direct, wrapped, resets, misses;
int write_direct() { ++direct; return 0; }
int write_wrapped() { ++wrapped; return 0; }
int write_failure() { ++direct; return -1; }
void reset() { ++resets; }
int available, hidden, plain, failure;
void* symbol(void* lib, const char* name) {
    if (lib == &plain) { ++misses; return nullptr; }
    if (lib != &hidden && std::strcmp(name, "__llvm_profile_write_file") == 0)
        return reinterpret_cast<void*>(lib == &failure ? write_failure : write_direct);
    if (std::strcmp(name, "nimbus_prof_flush") == 0)
        return reinterpret_cast<void*>(write_wrapped);
    if (std::strcmp(name, lib == &hidden ? "nimbus_prof_reset" : "__llvm_profile_reset_counters") == 0)
        return reinterpret_cast<void*>(reset);
    return nullptr;
}
}
int main() {
    std::vector<Image> images(234, {&hidden});
    images.push_back({nullptr});
    images.push_back({&available});
    images.push_back({&plain});
    images.push_back({&available});
    images.push_back({&plain});
    if (kami::flush_profiles(images, true, symbol) != 0) return 1;
    if (direct != 1 || wrapped != 1 || resets != 2 || misses != 2) return 2;
    if (kami::flush_profiles(images, false, symbol) != 0) return 3;
    if (direct != 2 || wrapped != 2 || resets != 2 || misses != 4) return 4;
    images = {{&failure}, {&failure}};
    if (kami::flush_profiles(images, true, symbol) != 1) return 5;
    if (direct != 3 || resets != 2) return 6;
    return 0;
}
