// SPDX-License-Identifier: GPL-3.0-or-later
// What a resident's sheet shows beyond the save's plain values: foods, stomach, outfit and age,
// named with the game's own tables and filtered against spoilers (docs/DATA_MODELS.md, "Fiche").
// No dependency on Eden. IconPicture reads and decodes files: never from sample or tick.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

#include "catalog.h"
#include "game_files.h"
#include "island.h"

namespace tlc {

// One food line of the sheet, a MiiTouch_FavoriteFood_00 of the game.
struct FoodLine {
    enum class State : std::uint8_t {
        Unavailable, // the save or the game's table cannot tell
        Empty,       // no food in this slot (0 in the save)
        Hidden,      // a food the player has not given yet: the game's "?????"
        Shown,
    };
    State state = State::Unavailable;
    // Shown only: the game's word, tags removed (nullopt when it has none), and the Icon/ file.
    std::optional<std::string> name;
    std::string icon; // "" when the food has no icon rule
};

// One piece worn. The main piece comes first: the outfit, a one-piece, else the top.
struct OutfitLine {
    ClothPart part;
    std::optional<std::string> name; // nullopt: the game's table has no word for it
    std::string icon;                // "" when there is none
};

struct SheetFacts {
    std::array<FoodLine, 2> favourite; // Méga préféré, Super préféré
    std::array<FoodLine, 3> liked;     // Préférés
    std::array<FoodLine, 2> disliked;  // Détesté, Super détesté
    std::optional<std::int32_t> fullness; // 0-100; 0 is a real empty stomach
    std::optional<std::vector<OutfitLine>> outfit;
    std::optional<std::int32_t> age;
};

// The catalogue's item of a hash, null when it has none (or no catalogue was read).
using ItemFinder = std::function<const CatalogItem*(Shelf shelf, std::uint32_t hash)>;

// A food is shown only once the player gave it: bit TemporaryId of the resident's GivenFlag.
SheetFacts FactsOf(const Resident& r, const std::optional<GameDate>& today, const ItemFinder& find);

// Whole years from the birthday to `today`, nullopt when the date is not a real one or the result
// is not an age.
std::optional<std::int32_t> AgeOn(const Birthday& birthday, std::int32_t birth_year, const GameDate& today);

// A word of the game with its control tags ('\x01', MsbtTexts) taken out.
std::string PlainWord(const std::string& text);
// The first letter of `s` in capitals: ASCII, the Latin-1 letters of UTF-8 (à..þ, not ÷), and œ.
std::string UpperFirst(std::string s);
// The name of a thing as it is shown: the game's noun with a capital, as the game's own lists write
// it (tag (201, 3) before the noun's tag in LayoutMsg). nullopt: no word, or a word the game fills in
// ('\x01'), and a name with a hole is not shown. Never for a resident nor the island.
std::optional<std::string> ShownName(const std::string& raw);

// An icon of the game in a `side` x `side` square, sRGB, straight alpha, centred and scaled to fit.
// nullopt: missing, unreadable, or ASTC without a decoder.
std::optional<Picture> IconPicture(const CatalogReader& read, const std::string& path, const AstcDecoder& astc,
                                   int side);

} // namespace tlc
