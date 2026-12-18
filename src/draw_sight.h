// SPDX-License-Identifier: GPL-3.0-or-later
// The game's drawing screen (its creation workshop, and the make-up of a Mii), read on its picture: which mode, which tool and colour are
// active, where the highlight stands, what is pale. Pure, no dependency on Eden, some thousands of pixels.
//
// PREDICTED from the files only (layouts UGCEditor_DrawMenu_00, UGCEditor_DrawSpace_00, UGCEditor_DlgColor_00,
// Button_UETool_00, Button_UEUnDo_00, Button_UEColor_01). The make-up is the same layout, with the face of the Mii over
// the canvas (P_FacePaintSheet_00) and wider colour settings (InDlg_FacePaint). No capture of this screen yet. docs: REVERSE_ENGINEERING.md,
// "L'ecran de dessin".
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "screen_context.h"

namespace tlc::brush {

// In the order of the game's bar, from the left, after "undo" and "redo".
enum class Tool : std::uint8_t { Move, Select, Text, Stamp, Shape, Paint, Pen, Eraser, Dropper, Effects, Count };
inline constexpr std::size_t Tools = std::size_t(Tool::Count), Slots = 9;

// A control, by the colour of its tile: white; amber, under the game's highlight; orange, the one in use, which hides
// the highlight; pale, what the game does not allow now.
enum class Tile : std::uint8_t { Unread, Plain, Aimed, Active, Pale };

enum class Mode : std::uint8_t { None, Simple, Artist };

struct Sight {
    static constexpr int Grid = 64; // squares of the canvas, each way
    Mode mode = Mode::None;         // None: not the drawing screen, or something hides its bar
    Tile undo = Tile::Unread, redo = Tile::Unread;
    std::array<Tile, Tools> tools{}; // the simple mode has four of them
    std::array<Tile, Slots> slots{}; // the artist's column of colours
    std::array<std::optional<std::uint32_t>, Slots> colours{}; // RRGGBB as on the picture
    std::array<std::uint32_t, Grid * Grid> canvas{}; // one number for the pixels of each

    std::optional<std::size_t> Active(bool slot) const;
    // Where the highlight is; nullopt: nowhere, hidden by the control in use, or at two places.
    std::optional<std::size_t> Aimed(bool slot) const;
};
Sight SightOf(const ScreenView& view, bool canvas = true);

// What changed on the canvas between two pictures: the longer side of the box around it, in pixels of the screen.
int Changed(const Sight& a, const Sight& b);

} // namespace tlc::brush
