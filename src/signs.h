// SPDX-License-Identifier: GPL-3.0-or-later
// The strokes that blink over a resident who waits for the player (Layout/Common_MiiAttention_00, "Type" and "Loop"):
// green for a mini-game, yellow for a talk, violet for an accident. Only over whom the running game plays them
// (live_data.h): the save does not know them. Nothing of Eden.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "game_art.h"
#include "island.h"
#include "motion.h"

namespace tlc::signs {

// The three lengths of the strokes follow each other, one a blink. Frames of 1/60 s.
inline constexpr int Drawings = 3;
constexpr int Period(HeadSign kind) { return kind == HeadSign::Invitation ? 45 : 30; }
struct Shown {
    int drawing, alpha, scale; // 0 to 255; thousandths
};
// The same for all, as in the game where the clock of the layout runs from its opening (ours: one clock).
// The strokes of the accident also swell one by one to 1.5 (frames 0 to 12): not drawn.
constexpr Shown At(HeadSign kind, std::int64_t frame) {
    constexpr auto Long = motion::Table<45>({{0, 0, 0}, {5, 255, 0}, {35, 255, 0}, {40, 0, 0}, {45, 0, 0}});
    constexpr auto Short = motion::Table<30>({{0, 0, 0}, {5, 255, 0}, {20, 255, 0}, {25, 0, 0}, {30, 0, 0}});
    constexpr auto Grow = motion::Table<45>({{0, 1.1, 0}, {8, 1.1, 0}, {15, 1, 0}, {45, 1, 0}}, 1000);
    const int period = Period(kind), f = int(frame % period);
    return {int(frame / period % Drawings), kind == HeadSign::Invitation ? motion::At(Long, f) : motion::At(Short, f),
            kind == HeadSign::Accident ? 1000 : motion::At(Grow, f)};
}

// "module:tlc:sign:<kind>:<drawing>", a square of Side pixels. Never changes.
inline constexpr const char* SignKey = "module:tlc:sign:";
inline constexpr int Side = 74; // the widget "bubble{i}" (manifest.json)
std::string KeyOf(HeadSign kind, int drawing);
// Slow: reads the layout. nullopt: not such a name, or the game has not got the drawing.
std::optional<Picture> Draw(const GameArt& art, const RomReader& read, std::string_view key);

} // namespace tlc::signs
