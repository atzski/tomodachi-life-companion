// SPDX-License-Identifier: GPL-3.0-or-later
// Which resident the game wrote: the names of the save are drawn with the game's own font and compared with
// what is read in a copy of its picture (portraits.h). Slow (tens of milliseconds): never from the tick
// thread. No dependency on Eden.
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "game_art.h"

namespace tlc {

// How a layout writes a name: its size, as a part of the font's, and the width beyond which it is squeezed.
struct NameLook {
    float scale, width, error; // error: how far from our drawing it may be, from 0 to 1 (name_match.cpp)
};
// T_Text_00 of Button_ResidentList_00: 0.6 of the font, 260 px at most, in a list drawn at 0.95.
inline constexpr NameLook ResidentsName{0.6f * 0.95f, 260 * 0.95f, 0.2f};
// Which of `names` the game wrote in `label` (Tile::name); nothing when two could be meant.
std::optional<std::size_t> WhichName(const GameArt& art, const Mask& label, const std::vector<std::string>& names,
                                     const NameLook& look = ResidentsName);

// --- The name on the card of a resident one talks to (MiiTouch_MiiProfile_00, T_Name_00) ---
// Its middle in the game's picture, its scale and its box: the layout's own.
inline constexpr float CardNameX = 296, CardNameY = 101, CardNameScale = 0.8f, CardNameWidth = 400;

// The part of the game's picture around it, RGBA.
struct NameCrop {
    static constexpr int Left = 84, Top = 62, Width = 424, Height = 78;
    std::vector<std::uint8_t> rgba;
    const std::uint8_t* At(int x, int y) const { return rgba.data() + (std::size_t(y) * Width + std::size_t(x)) * 4; }
    // Where the ink of a name is: navy letters with their white outline. On the tick: a few tens of thousands of pixels.
    struct Ink {
        int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1, count = 0;
        std::uint64_t hash = 0; // the same letters at the same place have the same
        bool MayBeName() const; // enough of it, and in the middle of the card's line
    };
    Ink Letters() const;
    // Nothing covers or fades that ink: its white outline is whole, and the card is seen on both sides of it. The
    // game's hand, drawn in the same navy without an outline, is not.
    bool Whole(const Ink& ink) const;
};
NameCrop CutCardName(const std::uint8_t* frame); // 1920 x 1080, RGBA

// The names of one save, drawn as the card draws them. Slow (worker): one drawing per name, then for each reading
// only the names as wide as what is read. A wrong resident is worse than none: nothing when the letters are not
// where the card has them, when some ink stays unexplained, when two names could be meant, or when a name of the
// save cannot be told from another.
class CardNames {
public:
    CardNames(std::shared_ptr<const GameArt> art, const std::vector<std::string>& names);
    std::optional<std::size_t> Read(const NameCrop& crop);

    struct Score {
        std::size_t best = SIZE_MAX;
        float error = 1, next = 1; // 0: the same drawing; of the best name, and of the one after it
    };
    Score Compare(const NameCrop& crop) const; // what Read() decides on, for the tests
    static NameCrop Draw(const GameArt& art, const std::string& name, float dx = 0, float dy = 0); // a card, for Twin() and the tests

private:
    struct Entry {
        std::string name; // without the spaces around it, which nobody can see
        int width = -1, height = 0;
        std::optional<bool> twin;
    };
    bool Twin(std::size_t index);
    float Error(const NameCrop& crop, const NameCrop::Ink& ink, const Entry& entry) const;

    std::shared_ptr<const GameArt> art_;
    std::vector<Entry> names_;
};
std::string_view Trimmed(std::string_view utf8); // without the spaces of Unicode at both ends

} // namespace tlc
