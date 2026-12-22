// SPDX-License-Identifier: GPL-3.0-only
// The screen after a save state was loaded. A state is taken in the middle of a picture, and what was drawn before it is
// not part of it: the game first finishes that picture without its beginning. The last picture from before the load stays
// on the screen until the game shows one it has drawn from start to end.
#pragma once

#include <cstdint>

namespace kami {

struct PictureHold {
    // The first display copy after the load is the rest of the cut picture and the second is whole. A game with two
    // buffers shows it when it makes the third.
    static constexpr uint64_t kCopies = 3;
    // A game that makes no display copies (a movie the CPU writes) is shown again after this many fields.
    static constexpr uint64_t kFields = 12;

    uint64_t copies = 0;
    uint64_t field = 0;
    bool on = false;

    void state_loaded(uint64_t display_copies, uint64_t fields) {
        on = true;
        copies = display_copies + kCopies;
        field = fields + kFields;
    }
    // Asked once a field, before the picture is handed to the renderer.
    bool holds(uint64_t display_copies, uint64_t fields) {
        if (on && (display_copies >= copies || fields >= field)) on = false;
        return on;
    }
};

} // namespace kami
