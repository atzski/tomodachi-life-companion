// SPDX-License-Identifier: GPL-3.0-or-later
// [LIGHT] The game's loading icon (Layout/Common_LoadingIcon_00), shown while the first map is on its way.
#pragma once

#include <optional>
#include <vector>

#include "game_art.h"
#include "motion.h"

namespace tlc::loading {

// The whole of it at the size of the layout, drawn a little larger than it: 68 x 68 there.
inline constexpr int Side = 92;       // ours: 68 x 1.35
inline constexpr int Frames = 58;     // Loop
inline constexpr int Step = 2;        // ours: one picture for two frames
inline constexpr int Pictures = Frames / Step;
// N_All_00: In, then Out.
inline constexpr motion::Pace Alpha{motion::LoadingIn, motion::LoadingOut}, Scale{motion::LoadingInScale, motion::LoadingOutScale};

// Opacity of one of the eight petals at a frame of Loop, 0 to 255 (N_Null_00 to N_Null_07).
float Petal(int petal, int frame);

// Asset worker.
class Icon {
public:
    std::optional<Picture> Draw(const GameArt& art, const RomReader& read, std::size_t picture);

private:
    std::vector<Mask> masks_; // IconLoading_00^s, IconLoading_01^s: a petal and its shadow
};

} // namespace tlc::loading
