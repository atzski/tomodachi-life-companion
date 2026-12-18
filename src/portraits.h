// SPDX-License-Identifier: GPL-3.0-or-later
// The residents' portraits, cut out of a copy of the game's own picture while the player has its
// list of residents open. Positions and colours were measured on the game: docs/ASSETS.md.
// No dependency on Eden.
#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <vector>

#include "game_files.h"
#include "island.h"

namespace tlc {

inline constexpr int FrameWidth = 1920, FrameHeight = 1080;
inline constexpr std::size_t FrameBytes = std::size_t(FrameWidth) * FrameHeight * 4;
inline constexpr int PortraitSize = 237; // the portrait's frame in the list, in pixels of the game

// One resident of the list. The portrait's background is made uniform (PortraitGround).
struct Tile {
    int x, y; // centre of the portrait in the frame
    Picture portrait;
    Mask name; // the label under it: 0 background, 255 ink
};
inline constexpr std::uint8_t PortraitGround[3]{255, 208, 90};

// A few pixels only: cheap enough for the tick thread. `rgba` is a whole frame (FrameBytes).
bool MayBeResidentList(const std::uint8_t* rgba);

// Every portrait that nothing covers, on both rows of the page (six columns, twelve residents a page):
// the selected one has the game's hand on it and is left out, and so is one under a page-turn arrow.
std::vector<Tile> FindPortraits(const std::uint8_t* rgba);

// True when two copies show the same portrait: 10 pixels at most differ by more than 24.
bool SamePortrait(const Picture& a, const Picture& b);

std::uint64_t PortraitHash(const Picture& portrait);

// One small private file per resident. Loading gives nothing for a missing or damaged file.
bool SavePortrait(const std::filesystem::path& folder, std::uint64_t key, const Picture& portrait);
std::optional<Picture> LoadPortrait(const std::filesystem::path& folder, std::uint64_t key);

} // namespace tlc
