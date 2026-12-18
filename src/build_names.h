// SPDX-License-Identifier: GPL-3.0-or-later
// Which thing of the editor's drawer a name is: the game's words for them, drawn with its own font, against what
// is read in its picture (build_sight.h). Slow the first time (tens of milliseconds), then a few: asset worker only.
// No dependency on Eden.
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <vector>

#include "build_sight.h"
#include "game_art.h"

namespace tlc {

// Where a line is written: its scale and its room are those of the layouts (build_sight.h).
enum class EditText : std::uint8_t { Balloon, Hand, Number };

class EditNames {
public:
    EditNames(std::vector<std::string> names) : names_{std::move(names)} {}

    // Its index; nothing when none is near enough, or when two could be meant. Always with the same `art`.
    std::optional<std::size_t> Read(const GameArt& art, const EditLabel& label, EditText where);

    struct Score {
        std::size_t best = SIZE_MAX;
        float error = 1, next = 1; // 0: the same drawing
    };
    Score Compare(const GameArt& art, const EditLabel& label, EditText where); // what Read() decides on, for the tests
    static Mask Draw(const GameArt& art, const std::string& name, EditText where); // its ink, and nothing around it

private:
    std::vector<std::string> names_;
    std::vector<Mask> drawn_[3];
};

} // namespace tlc
