// SPDX-License-Identifier: GPL-3.0-only
// The proof file: the same run gives the same file, and one wrong value shows in its own column at the right line.
#include "replay_proof.h"

#undef NDEBUG
#include <cassert>
#include <cstdio>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace {

struct Change {
    std::function<void(uint64_t field, NimbusCPU& cpu, std::vector<uint8_t>& ram, std::vector<tnrp::NimbusGxCmd>& cmds,
                       std::vector<uint32_t>& words, uint64_t& io_value)> at;
};

std::vector<std::string> run(const Change* change, bool whole = true, uint32_t junk = 0) {
    const std::string path = "test_replay_proof.txt";
    std::string err;
    auto cpu = std::make_unique<NimbusCPU>();
    std::memset(static_cast<void*>(cpu.get()), 0, sizeof *cpu);
    std::vector<uint8_t> ram(1 << 20);
    for (size_t i = 0; i < ram.size(); ++i) ram[i] = uint8_t(i * 7u + (i >> 9));
    std::vector<uint32_t> xf(0x1100);
    kami::ReplayProof proof;
    assert(proof.open(path, "GTESTX", err));
    for (uint64_t field = 1; field <= 200; ++field) {
        cpu->gpr[3] = uint32_t(field * 0x01234567u);
        cpu->fpr[1] = double(field) / 3.0;
        ram[(field * 4099u) % ram.size()] ^= uint8_t(field);
        // every record type, with junk in the fields and padding its type does not set
        std::vector<uint32_t> words = {1, 2, 3, uint32_t(field), 0x04030201u, 0x00000605u | junk << 16, 0x08070605u};
        std::vector<tnrp::NimbusGxCmd> cmds = {
            {tnrp::kGxBp, 0, 0x45, uint32_t(field), junk, junk, 5, junk},
            {tnrp::kGxCp, 0, 0xA0, 0x1000, junk, junk, 6, junk},
            {tnrp::kGxXf, uint16_t(junk), 0x10, junk, junk, 4, 21, 0},
            {tnrp::kGxXfIndexed, 0, 0x20, 0x00053010u, junk, junk, 5, junk},
            {tnrp::kGxDraw, 0, 0x80, 6, 3, junk, 9, 4},
            {tnrp::kGxCallDl, 0, 0x80000100u, 64, junk, junk, 9, junk},
            {tnrp::kGxFifoBytes, 0, 4, junk, junk, junk, 4, 6},
            {tnrp::kGxNop, 0, junk, junk, junk, junk, 0, junk},
        };
        uint64_t io_value = 0x1234;
        if (change) change->at(field, *cpu, ram, cmds, words, io_value);
        for (const auto& c : cmds) proof.gx(c, words.data(), xf.data(), ram.data(), uint32_t(ram.size()));
        proof.io(true, 0xCC006C00u, 4, io_value, field * 1000);
        proof.field(field, field * 8100000u, *cpu, ram.data(), ram.size());
    }
    assert(proof.close(whole, 200, 200ull * 8100000u));
    std::vector<std::string> lines;
    std::ifstream f(path);
    for (std::string s; std::getline(f, s);) lines.push_back(s);
    std::remove(path.c_str());
    return lines;
}

std::string column(const std::string& line, const char* name) {
    const size_t a = line.find(std::string(name) + "=");
    return a == std::string::npos ? std::string() : line.substr(a, line.find(' ', a) - a);
}

// The columns that differ in the first differing line, and its number.
std::string first_difference(const std::vector<std::string>& a, const std::vector<std::string>& b) {
    assert(a.size() == b.size());
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] == b[i]) continue;
        std::string out = std::to_string(i) + ":";
        for (const char* n : {"ram", "cpu", "gx", "io"})
            if (column(a[i], n) != column(b[i], n)) out += std::string(" ") + n;
        return out;
    }
    return "none";
}

} // namespace

int main() {
    const auto good = run(nullptr);
    assert(good.size() == 5); // the head, fields 64, 128 and 192, and the end
    assert(good[0] == "kami proof 1 GTESTX" && good[1].rfind("64 ", 0) == 0 && good[4].rfind("end 200 ", 0) == 0);
    assert(first_difference(good, run(nullptr)) == "none");
    assert(first_difference(good, run(nullptr, true, 0xBEEF)) == "none"); // unset fields and padding do not count
    assert(run(nullptr, false)[4].rfind("stopped 200 ", 0) == 0);

    // One wrong value in field 100, gone again in field 101: the final RAM is the same, the file is not.
    const Change reg{[](uint64_t f, NimbusCPU& cpu, auto&, auto&, auto&, uint64_t&) { if (f == 100) cpu.gpr[3] ^= 1u; }};
    assert(first_difference(good, run(&reg)) == "2: cpu");
    const Change vertex{[](uint64_t f, NimbusCPU&, auto&, auto&, auto& words, uint64_t&) { if (f == 100) words[5] ^= 0x100u; }};
    assert(first_difference(good, run(&vertex)) == "2: gx");
    const Change matrix{[](uint64_t f, NimbusCPU&, auto&, auto&, auto& words, uint64_t&) { if (f == 100) words[0] = 9; }};
    assert(first_difference(good, run(&matrix)) == "2: gx");
    const Change dropped{[](uint64_t f, NimbusCPU&, auto&, auto& cmds, auto&, uint64_t&) { if (f == 100) cmds.erase(cmds.begin()); }};
    assert(first_difference(good, run(&dropped)) == "2: gx");
    const Change device{[](uint64_t f, NimbusCPU&, auto&, auto&, auto&, uint64_t& v) { if (f == 100) v = 0x1235; }};
    assert(first_difference(good, run(&device)) == "2: io");
    const Change list{[](uint64_t f, NimbusCPU&, auto& ram, auto&, auto&, uint64_t&) { if (f == 100 || f == 101) ram[0x120] ^= 4u; }};
    assert(first_difference(good, run(&list)) == "2: gx"); // a display list that was wrong for one field only
    const Change memory{[](uint64_t f, NimbusCPU&, auto& ram, auto&, auto&, uint64_t&) { if (f == 70) ram[0x80000] ^= 4u; }};
    assert(first_difference(good, run(&memory)) == "2: ram");
    std::printf("replay proof: all right\n");
    return 0;
}
