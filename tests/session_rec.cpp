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

    // A replay must give the card and all 140 fields back, past both RAM checkpoints, then hit kEof at field 141.
    {
        kami::SessionReplayer rep;
        std::vector<uint8_t> got_card;
        assert(rep.open(path, "GBTE70", got_card, err));
        assert(got_card == card);

        for (uint64_t f = 1; f <= 140; ++f) {
            uint8_t mask = 0;
            kami::RecPad pads[4]{};
            const auto st = rep.next_field(f, mask, pads, err);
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
        uint8_t mask = 0;
        kami::RecPad pads[4]{};
        assert(rep.next_field(141, mask, pads, err) ==
               kami::SessionReplayer::StepResult::kEof);
    }

    // A recording keeps the console's clock, and one from before that reads as 2000-01-01.
    for (const uint64_t clock : {uint64_t(851256126), uint64_t(0)}) {
        kami::SessionRecorder rec;
        kami::RecPad pads[4]{};
        assert(rec.open(path, "GBTE70", card, err, kami::kRecBase | kami::kRecIdleSkip | kami::kRecResetUp | kami::kRecCardTime, clock));
        assert(rec.record_field(1, ram.data(), ram.size(), 0x01, pads, err));
        rec.close();
        kami::SessionReplayer rep;
        std::vector<uint8_t> got_card;
        assert(rep.open(path, "GBTE70", got_card, err));
        assert(rep.clock() == clock && got_card == card);
        assert(rep.flags() == (kami::kRecBase | kami::kRecIdleSkip | kami::kRecResetUp | kami::kRecCardTime | (clock ? kami::kRecClock : 0u)));
        uint8_t mask = 0;
        assert(rep.next_field(1, mask, pads, err) == kami::SessionReplayer::StepResult::kOk);
    }

    std::remove(path.c_str());
    return 0;
}
