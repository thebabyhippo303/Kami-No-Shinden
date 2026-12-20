// SPDX-License-Identifier: GPL-3.0-only
// Exercise the actual disc reader with a tiny synthetic header, DOL and file
// table. Nothing here is extracted from a game. Run in the CTest build folder.
#include "gc_disc.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <string>

namespace {
using Image = std::array<uint8_t, 4096>;
constexpr size_t dol = 0x500;
constexpr size_t table = 0x800;
constexpr size_t count = 6;  // includes the root
constexpr size_t names = table + count * 12;
constexpr char text[] = "dir\0nest\0a\0b\0root";
constexpr size_t end = names + sizeof(text);

void put(Image& img, size_t at, uint32_t value) {
    for (int i = 3; i >= 0; --i) {
        img.at(at + i) = uint8_t(value);
        value >>= 8;
    }
}

Image fixture() {
    Image img{};
    put(img, 0x1C, 0xC2339F3D);
    put(img, 0x420, dol);
    put(img, 0x424, table);
    put(img, 0x428, end - table);
    put(img, dol, 0x100);
    put(img, dol + 0x48, 0x80003100);
    put(img, dol + 0x90, 4);
    put(img, dol + 0xE0, 0x80003100);
    auto entry = [&](size_t i, uint32_t name, uint32_t offset, uint32_t length) {
        size_t p = table + i * 12;
        put(img, p, name);
        put(img, p + 4, offset);
        put(img, p + 8, length);
    };
    constexpr uint32_t dir = 1u << 24;
    entry(0, dir, 0, count);
    entry(1, dir | 0, 0, 5);
    entry(2, dir | 4, 1, 4);
    entry(3, 9, 0x900, 7);
    entry(4, 11, 0x920, 9);
    entry(5, 13, 0x940, 11);
    std::copy_n(text, sizeof(text), img.begin() + names);
    return img;
}

tnrp::Disc read_image(const Image& img, const char* test, bool valid) {
    const char* path = "disc-table-fixture.bin";
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(img.data()), img.size());
    out.close();
    if (!out) throw std::runtime_error("Could not write the disc table fixture");
    tnrp::Disc disc;
    std::string error;
    const bool loaded = disc.load(path, error);
    std::remove(path);
    if (loaded != valid || (loaded && !disc.is_disc()) || (!loaded && error.empty()))
        throw std::runtime_error(std::string(test) + (loaded ? " was accepted" : " failed: " + error));
    return disc;
}
} // namespace

int main() try {
    const auto clean = fixture();
    const auto disc = read_image(clean, "nested directories", true);
    const auto& f = disc.files();
    if (f.size() != 5 || !f[0].is_dir || f[0].name != "dir" ||
        !f[1].is_dir || f[1].name != "dir/nest")
        throw std::runtime_error("Root or directory indexing is wrong");
    const char* paths[] = {"dir/nest/a", "dir/b", "root"};
    for (unsigned i = 0; i < 3; ++i) {
        const auto& file = f[i + 2];
        if (file.is_dir || file.name != paths[i] || file.offset != 0x900 + 32 * i || file.length != 7 + 2 * i)
            throw std::runtime_error(std::string("Wrong file or byte range for ") + paths[i]);
    }

    Image img = clean;
    put(img, table + 8, 1);
    put(img, 0x428, 12);
    if (!read_image(img, "root-only table", true).files().empty())
        throw std::runtime_error("Root is not a file");
    img = clean;
    put(img, table + 8, 0);
    read_image(img, "missing root", false);
    put(img, table + 8, 0xffffffff);
    read_image(img, "oversized count", false);
    img = clean;
    put(img, 0x424, uint32_t(img.size() - 1));
    read_image(img, "table past disc", false);
    img = clean;
    put(img, table + 5 * 12, sizeof(text));
    read_image(img, "name past table", false);
    img = clean;
    img[end - 1] = 'x';  // A zero just outside the declared table must not count.
    read_image(img, "unterminated final name", false);
    std::puts("Disc table checks passed");
    return 0;
} catch (const std::exception& e) {
    std::fprintf(stderr, "%s\n", e.what());
    return 1;
}
