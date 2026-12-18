// SPDX-License-Identifier: GPL-3.0-or-later
// The game's editor of a Mii, read on its picture: which part of the face is open, where the hand is, which buttons can
// be pressed. Pure, no dependency on Eden, some hundreds of pixels (the hand: some hundred thousand, only when asked).
//
// Places from the files (layouts MiiEditor_EditorSpace_00, MiiEditor_ColorAll_00, MiiEditor_Personality_00, Button_ME*).
// SEEN in a film of 2026-12-17: the column of the parts, its highlight, the hand, the buttons of the adjustments at rest
// and pale, the skin colours, "undo" when pale. PREDICTED: "undo" when it can be used, the large palette, the settings of
// the personality. docs: REVERSE_ENGINEERING.md, "L'éditeur de Mii".
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "screen_context.h"

namespace tlc::mii {

// In the order of the column, from the top.
enum class Part : std::uint8_t { Face, Hair, Brows, Eyes, Nose, Mouth, Ears, Glasses, Details, MakeUp, Count };
inline constexpr std::size_t Parts = std::size_t(Part::Count);
// Rows of two: down and up, closer and apart, turned, smaller and bigger, flatter and taller.
inline constexpr std::size_t PadRows = 5, Pads = 2 * PadRows;
inline constexpr std::size_t QuickRows = 7, Quick = 2 * QuickRows; // the skin colours, beside the face
inline constexpr std::size_t PaletteSide = 10, Cells = PaletteSide * PaletteSide;
inline constexpr std::size_t Traits = 5, TraitSteps = 8; // the settings of the personality

enum class Tile : std::uint8_t { Unread, Plain, Aimed, Pale };
enum class Mode : std::uint8_t {
    None,
    Face,    // the column of the parts and what is beside it
    Palette, // all the colours, over it
    Nature   // the settings of the personality, in the profile
};
struct Point {
    int x = 0, y = 0;
    bool operator==(const Point&) const = default;
};

struct Sight {
    Mode mode = Mode::None;
    std::optional<std::size_t> part;    // the one that is open
    std::optional<std::size_t> hovered; // the highlight is on that other one
    int tab = 0;                        // where the orange mark of the sub-tabs is, 0: none
    std::array<Tile, Pads> pad{};       // all Unread when the buttons are not there
    bool undo = false;                  // "undo" is not pale
    std::array<std::optional<std::uint32_t>, Quick> quick{};   // RRGGBB; all empty when they are not there
    std::array<std::optional<std::uint32_t>, Cells> palette{}; // Mode::Palette, row by row
    std::array<std::optional<std::uint8_t>, Traits> nature{};  // Mode::Nature, 1 to 8

    bool HasPad() const { return pad[0] != Tile::Unread || pad[1] != Tile::Unread; } // one may be under the hand
    bool HasQuick() const { return quick[0] || quick[1]; }
    // The button under the highlight; nullopt: none, or several.
    std::optional<std::size_t> Aimed() const;
};
Sight SightOf(const ScreenView& view);

// The tip of the finger of the game's hand, the one that points up and left; nullopt: not on screen.
std::optional<Point> HandOf(const ScreenView& view);

// Where that tip stands, as cells of what is there.
struct Place {
    enum class Zone : std::uint8_t { Elsewhere, Column, List, Side, Palette };
    Zone zone = Zone::Elsewhere;
    int column = 0, row = 0; // Side: the two columns of buttons or colours
    bool operator==(const Place&) const = default;
};
Place PlaceOf(const Sight& sight, const Point& tip);
Place PlaceOfPart(std::size_t part);
Place PlaceOfPad(std::size_t pad);
Place PlaceOfQuick(std::size_t quick);
Place PlaceOfCell(std::size_t cell);

} // namespace tlc::mii
