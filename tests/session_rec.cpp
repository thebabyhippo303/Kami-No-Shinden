// SPDX-License-Identifier: GPL-3.0-only
#include "session_rec.h"

#include <cassert>
#include <cstdio>
#include <string>
#include <vector>

int main() {
    const std::string path = "test_session_roundtrip.krec";
    std::remove(path.c_str());

    std::vector<uint8_t> card(4096);
    for (size_t i = 0; i < card.size(); ++i) card[i] = uint8_t((i * 37u + 11u) & 0xFFu);

    std::vector<uint8_t> ram(64 * 1024, 0);
    std::string err;

    {
        kami::SessionRecorder rec;
        assert(rec.open(path, "GBTE70", card, err));
        for (uint64_t f = 1; f <= 140; ++f) {
            ram[(f * 131u) % ram.size()] ^= uint8_t(f & 0xFFu);
            kami::RecPad pads[4]{};
            pads[0].buttons = uint16_t(f & 0x0FFFu);
            pads[0].x = int8_t((int(f) % 200) - 100);
            pads[0].y = int8_t(50 - (int(f) % 100));
            pads[0].l = uint8_t(f & 0xFFu);
            uint8_t mask = 0x01;
            if (f % 10 == 0) {
                mask |= 0x02;
                pads[1].buttons = 0x0100;
                pads[1].cx = -42;
                pads[1].r = 200;
            }
            assert(rec.record_field(f, ram.data(), ram.size(), mask, pads, err));
        }
        assert(rec.fields() == 140);
        assert(rec.checkpoints() == 2); // fields 64 and 128
        rec.close();
    }

    // Wrong game ID must be refused cleanly.
    {
        kami::SessionReplayer rep;
        std::vector<uint8_t> got_card;
        assert(!rep.open(path, "GZEE70", got_card, err));
    }

    // Exact replay must match card, all 140 fields, and 2/2 RAM checkpoints, then hit kEof at field 141.
    {
        kami::SessionReplayer rep;
        std::vector<uint8_t> got_card;
        assert(rep.open(path, "GBTE70", got_card, err));
        assert(got_card == card);

        std::fill(ram.begin(), ram.end(), 0);
        for (uint64_t f = 1; f <= 140; ++f) {
            ram[(f * 131u) % ram.size()] ^= uint8_t(f & 0xFFu);
            uint8_t mask = 0;
            kami::RecPad pads[4]{};
            const auto st = rep.next_field(f, ram.data(), ram.size(), true, mask, pads, err);
            assert(st == kami::SessionReplayer::StepResult::kOk);
            assert(pads[0].buttons == uint16_t(f & 0x0FFFu));
            assert(pads[0].x == int8_t((int(f) % 200) - 100));
            assert(pads[0].y == int8_t(50 - (int(f) % 100)));
            assert(pads[0].l == uint8_t(f & 0xFFu));
            if (f % 10 == 0) {
                assert(mask == 0x03);
                assert(pads[1].buttons == 0x0100 && pads[1].cx == -42 && pads[1].r == 200);
            } else {
                assert(mask == 0x01);
            }
        }
        assert(rep.checkpoints_ok() == 2);
        assert(rep.checkpoints_bad() == 0);
        uint8_t mask = 0;
        kami::RecPad pads[4]{};
        assert(rep.next_field(141, ram.data(), ram.size(), true, mask, pads, err) ==
               kami::SessionReplayer::StepResult::kEof);
    }

    // Mutating 1 byte of RAM must trigger kMismatch at field 64 in strict mode.
    {
        kami::SessionReplayer rep;
        std::vector<uint8_t> got_card;
        assert(rep.open(path, "GBTE70", got_card, err));
        std::fill(ram.begin(), ram.end(), 0);
        ram[7] ^= 0x01; // 1-bit corruption
        kami::SessionReplayer::StepResult st = kami::SessionReplayer::StepResult::kOk;
        for (uint64_t f = 1; f <= 64; ++f) {
            ram[(f * 131u) % ram.size()] ^= uint8_t(f & 0xFFu);
            uint8_t mask = 0;
            kami::RecPad pads[4]{};
            st = rep.next_field(f, ram.data(), ram.size(), true, mask, pads, err);
            if (st != kami::SessionReplayer::StepResult::kOk) break;
        }
        assert(st == kami::SessionReplayer::StepResult::kMismatch);
        assert(rep.checkpoints_bad() == 1);
    }

    std::remove(path.c_str());
    return 0;
}
