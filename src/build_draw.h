// SPDX-License-Identifier: GPL-3.0-or-later
// The pictures of the building page: the cards of the stock, the pad, the keys. No dependency on Eden. Asset worker only.
#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "build_sight.h"
#include "game_art.h"

namespace tlc {

// What the page can ask of the game; the numbers are those of the manifest ("build_tool").
enum class BuildTool : std::uint8_t { Undo, Redo, Above, Back, TurnLeft, TurnRight, Dropper, PutAway, Place, Count };

// What is read once and kept from one picture to the next.
struct BuildCache {
    std::vector<Mask> tools, shelves; // empty: not read yet, or missing
};

class BuildArt {
public:
    BuildArt(const GameArt& art, const Messages& words, IconSource icons, RomReader read, AstcDecoder astc, BuildCache& cache)
        : art_{art}, words_{words}, icons_{std::move(icons)}, read_{std::move(read)}, astc_{astc}, cache_{cache} {}

    enum class Look : std::uint8_t { Off, On, Chosen };
    static constexpr int CardWidth = 292, CardHeight = 270;
    Picture Card(const std::string& icon, int count, Look look) const;
    // 0: everything, then EditShelf + 1.
    static constexpr int ShelfSide = 104;
    std::optional<Picture> Shelf(std::size_t shelf, bool chosen) const;
    // The pad, with what is in hand in its middle (its icon, its number; "" and nullopt: not known), or the dropper.
    static constexpr int PadSide = 836, KnobSide = 132;
    std::optional<Picture> Pad(const std::string& icon, std::optional<int> count, bool dropper) const;
    Picture Knob() const;
    // A plate of the game's editor: its sign, its word when it has one.
    std::optional<Picture> Plate(BuildTool tool, Look look, int width, int height) const;
    // Small dark pill with signs side by side, as along the top of the editor.
    static constexpr int SignSide = 84, PillSide = 6;
    std::optional<Picture> Pill(const std::vector<std::pair<BuildTool, Look>>& tools) const;
    std::optional<Picture> Arrow(bool left) const; // SignSide, square
    Picture Where() const; // "the island builder", in the game's words: WhereWidth x SignSide
    static constexpr int WhereWidth = 460;

private:
    const Mask* Sign(BuildTool tool) const;
    bool Dropper(GameArt::Canvas& c, float cx, float cy, float side, float alpha) const;
    const GameArt& art_;
    const Messages& words_;
    IconSource icons_;
    RomReader read_;
    AstcDecoder astc_;
    BuildCache& cache_;
};

} // namespace tlc
