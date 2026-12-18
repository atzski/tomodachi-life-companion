// SPDX-License-Identifier: GPL-3.0-or-later
// What the game's island editor shows and allows now, read in a copy of its picture. Pure, on the tick thread
// (some hundreds of pixels, then the line of one name). No dependency on Eden.
//
// Every place and colour was measured on the 22 captures of 2026-12-15 (tests/test_build.inc replays them
// when they are given) and is in the table at the top of build_sight.cpp. Not seen yet: the tools of the floors,
// the multiple selection, the view from above, undo and redo when they can be used. What is not recognised is
// EditMode::None, never a guess.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "game_files.h" // Mask
#include "screen_context.h"

namespace tlc {

// The categories of the game's drawer, from left to right (Menu_Item_00, N_Build_00).
enum class EditShelf : std::uint8_t { Object, Fence, Plant, Facility, OwnObject, Ground, Road, OwnGround };
inline constexpr std::size_t EditShelfCount = 8;
inline constexpr int DrawerSlots = 6; // a page of the drawer

enum class EditMode : std::uint8_t {
    None,    // not the editor, or a moment between two of its screens
    Root,    // nothing in hand: "end", the elements
    Drawer,  // the elements
    Full,    // the elements on a whole page
    Hand,    // a thing in hand
    Dropper, // the dropper in hand
    Brush,   // a floor: the island from above, "A" paints
};

struct EditSight {
    EditMode mode = EditMode::None;
    // Root
    bool undo = false, redo = false, above = false;
    // Drawer
    int shelf = -1;                         // EditShelf, -1: none is lit
    std::array<bool, EditShelfCount> open{}; // those that can be chosen
    int slot = -1;                          // the one chosen, 0 to 5; -1: none (an empty shelf, the way to the shop)
    bool owned = false;                     // there is one left of it: its number is on a white disc
    bool buy = false;                       // "A" would go and buy it
    // Hand
    bool moved = false; // it was on the island: "Y" puts it away. New: "X" takes back the last one placed
    bool house = false; // a house: moved, with no plate to put it away, and "B" is pale until it is placed (film)
    bool turn = false, dropper = false, put_away = false, place = false; // put_away: one or the other
    bool operator==(const EditSight&) const = default;
};

// 1920 x 1080, RGBA, sRGB.
EditSight SightOf(const std::uint8_t* frame);

// The name the game writes: over the chosen element, or of the thing in hand. `ink`: how much of each pixel is
// its navy, 0 to 255. nullopt: no name there, or something over it.
struct EditLabel {
    Mask ink;
    std::uint64_t hash = 0; // the same letters have the same
};
std::optional<EditLabel> LabelOf(const std::uint8_t* frame, const EditSight& sight);
// The number beside the name of the thing in hand, on its white disc: how many are left.
std::optional<EditLabel> CountOf(const std::uint8_t* frame, const EditSight& sight);
// Their size, of the font's own (Balloon_Btn_00, T_Balloon_00; Island_Edit_01, T_ObjectName_00), and the room
// they have before the game squeezes them.
inline constexpr float BalloonNameScale = 0.65f, BalloonNameWidth = 630;
inline constexpr float HandNameScale = 0.95f, HandNameWidth = 960;
inline constexpr float HandCountScale = 0.85f, HandCountWidth = 75; // T_Num_00

} // namespace tlc
