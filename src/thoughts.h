// SPDX-License-Identifier: GPL-3.0-or-later
// The thought bubbles of the residents who have something to say: who has one, of which colour, and how it
// moves. Nothing of Eden. The drawings are GameArt::Marker. The colour only: whom or what it is about stays
// undisclosed, as in the game until the player asks.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <unordered_map>

#include "catalog.h"
#include "game_art.h"
#include "island.h"
#include "motion.h"

namespace tlc::thoughts {

using Kind = GameArt::MarkerKind;

// RSDB/TroubleParam: Murmur3(Name), which the save keeps in Mii.Trouble.Info.Id, to its BalloonType.
using Table = std::unordered_map<std::uint32_t, std::uint32_t>;
std::optional<Table> Load(const CatalogReader& read); // slow; nullopt: the game's table cannot be read

// The bubble over `r` at `now` (the console's clock, Unix seconds); nullopt: none. `table` null: not read.
// Gone once Mii.Trouble.Info.EndGameTime is past, without waiting for the next save; 0 is taken for "no end".
std::optional<Kind> KindOf(const Resident& r, const Table* table, std::int64_t now);

// Layout/Balloon_Icon_00, all in frames of 1/60 s.
inline constexpr int Scribbles = 4, DrawingFrames = 5; // FLTP of P_Trouble_00: its fifth texture is never reached
inline constexpr int Loop = 160, Turn = 80;            // Loop: 160 frames, twice the same but for the height
// One picture per drawing of the scribble, with all that moves inside it as it is then: one widget and 16 pictures a
// bubble, and those that overlap stay whole.
inline constexpr int Drawings = Turn / DrawingFrames;
constexpr int DrawingAt(std::int64_t frame) { return int(frame / DrawingFrames % Drawings); }
// P_BalloonLoop_00 and its shadow breathe (thousandths); the scribble does not.
inline constexpr auto Breath = motion::Table<Turn>({{0, 1, 0}, {40, 1.04, 0}, {80, 1, 0}}, 1000);
// P_S_00 and P_S_01: the two dots that go from the head to the bubble and grow, half a turn apart. From the middle of
// the bubble in hundredths of its units (y up, as the file), and their size in thousandths of 30 units.
struct Dot {
    float x, y, size;
};
constexpr Dot DotAt(int which, int frame) {
    constexpr auto X0 = motion::Table<Turn>({{0, -20, 0}, {79, 20, 0}}, 100), X1 = motion::Table<Turn>({{0, -19, 0}, {79, 20, 0}}, 100);
    constexpr auto Y0 = motion::Table<Turn>({{0, -20, 0}, {40, -7, .5063}, {79, 20, 0}}, 100),
                   Y1 = motion::Table<Turn>({{0, -19, 0}, {40, -6, .4937}, {79, 20, 0}}, 100);
    constexpr auto Size = motion::Table<Turn>({{0, 0, .0173}, {75, 1.3, 0}, {80, 0, 0}}, 1000);
    const int f = (frame + (which ? Turn / 2 : 0)) % Turn;
    // N_S_00 is at (17, 18), the bubble at (56, 70).
    return {17 - 56 + float(motion::At(which ? X1 : X0, f)) / 100, 18 - 70 + float(motion::At(which ? Y1 : Y0, f)) / 100,
            float(motion::At(Size, f)) / 1000 * 30};
}
// N_BtnLoop_00: how far it is from its place, in thousandths of its 128 units (6 units up at half the loop, y down here).
inline constexpr auto Float = motion::Table<Loop>({{0, 0, 0}, {80, -6 / 128., 0}, {160, 0, 0}}, 1000);
constexpr int Lift(std::int64_t frame) { return motion::At(Float, int(frame % Loop)); }
// BalloonIn and Out.
inline constexpr auto In = motion::Table<20>({{0, 0, 25.5}, {10, 255, 0}});
inline constexpr auto InScale = motion::Table<20>({{0, .8, .01}, {20, 1, 0}}, 1000);
inline constexpr auto Out = motion::Table<4>({{0, 255, -63.75}, {4, 0, -63.75}});

// What one resident's bubble shows at a frame that never goes back; `kind` is what KindOf says now. One seen
// for the first time is already there; later ones come in and go out, another kind after the old one has left.
struct Shown {
    Kind kind;
    int alpha, scale; // 0 to 255; thousandths, the breath apart
};
class Bubble {
public:
    std::optional<Shown> Step(std::optional<Kind> kind, std::int64_t frame);

private:
    std::optional<Kind> kind_;
    std::int64_t from_ = 0; // the first frame of what it does
    bool leaving_ = false, known_ = false;
};

// "module:tlc:mark:<kind>:<drawing>:<side>", the picture GameArt::Marker(kind, drawing, side). Never changes.
inline constexpr const char* MarkKey = "module:tlc:mark:";
std::string KeyOf(Kind kind, int drawing, int side);
struct Wanted {
    Kind kind;
    int drawing, side;
};
std::optional<Wanted> ReadKey(std::string_view key);

// The sides of the pictures (manifest.json), the bubble being MarkBlob of them wide: 45 px in the list, 59
// on the face of the sheet. Ours, as the place: on the shoulder of the face, where the game has it on the head.
inline constexpr int RowSide = 56, SheetSide = 74;

} // namespace tlc::thoughts
