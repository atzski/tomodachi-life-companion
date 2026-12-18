// SPDX-License-Identifier: GPL-3.0-or-later
// The language of the companion: the one of the save, and the companion's own words in it. Nearly
// everything the screens say is read from the player's game (GameArt::LoadWords, Catalog); this file has the
// rest, and no other file draws a word of its own (tests/test_lang.inc). No dependency on Eden.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

namespace tlc {

// The languages the game has a folder for, in the order of its Mals/<code>.Product.*.sarc.zs names.
// The number is part of the keys of pictures ("ui.lang").
enum class Lang : std::uint8_t { JPja, USen, USes, USfr, EUen, EUes, EUfr, EUde, EUit, EUnl, KRko, CNzh, TWzh };
inline constexpr std::size_t LangCount = 13;

// Before the save has told, and when it cannot tell.
inline constexpr Lang DefaultLang = Lang::EUen;

const char* CodeOf(Lang lang); // "EUfr", as in the save and in the names of the game's files
std::optional<Lang> LangOf(std::string_view code);
// What to speak for Island::language: that one; English when it is empty (unknown), and for a code the save may hold
// and the game has no words for (EUru, USpt), as Catalog does. JPja is also the zero of the field: in a save with no
// island name and no resident (not `begun`) it says nothing.
Lang LanguageOf(std::string_view code, bool begun = true);

// The letters of a language: its fonts, how its lines are cut, whether it has capitals.
enum class Script : std::uint8_t { Latin, Japanese, Korean, Simplified, Traditional };
Script ScriptOf(Lang lang);
// A letter or a sign as wide as it is high, of Japanese and Chinese, which are written without spaces.
constexpr bool WideLetter(std::uint32_t c) {
    return (c >= 0x3000 && c <= 0x30FF) || (c >= 0x3400 && c <= 0x9FFF) || (c >= 0xF900 && c <= 0xFAFF) ||
           (c >= 0xFF00 && c <= 0xFF60);
}

// What the companion says with words of its own. "\x01", "\x02" are the places of values (Fill).
enum class Word : std::uint8_t {
    // The tabs, in the order of tlc::nav::Page.
    TabIsland, TabResidents, TabRelations, TabItems,
    // The categories of things, in the order of ItemsShelf.
    ShelfFood, ShelfClothes, ShelfOutfits, ShelfTreasures, ShelfOutdoor, ShelfFloors, ShelfStyles, ShelfCreations,
    NothingInStock, ShelfUnreadable, // a category with nothing in it; one the save cannot tell
    NoCreation, CreationsUnreadable, // the workshop: none yet; the save cannot tell
    MapButton,                       // the button of a sheet, back to the map
    // What is missing.
    Unavailable, NameUnavailable,
    // The ties, in the order of Relation: when the game's word cannot be read.
    TieOther, TieKnow, TieFriend, TieExFriend, TieLover, TieExLover, TieCouple, TieDivorce, TieParent, TieChild,
    TieOlder, TieYounger, TieGrandParent, TieGrandChild, TieRelative,
    Fight,                                  // the badge of two who are fighting
    NoTieYet, TiesUnavailable,              // the page of relations, for someone without any
    // The sheet of a resident.
    Level,                                  // \x01: the number; when the game's word cannot be read
    Happiness, MostLiked, Liked, Disliked,  // when the game's cannot be read
    FoodNotGiven, OtherRankings,            // when the game's cannot be read
    NoFood,
    Relations, NoneYet, NoneReadable,       // its relations: the title; none; the save cannot tell
    SeeListFirst, SeeListSecond,            // where the portrait would be: how to get one, on two lines
    Birthday, Age, Mood, House,
    // The feelings, in the order of Feeling.
    MoodNone, MoodNormal, MoodGood, MoodIrritate, MoodDeject, MoodCareless, MoodAngry, MoodDepress, MoodWorry,
    SheetButton, // [WALK] the button of a resident's small card on the map, to the whole sheet
    // [JOURNAL] the lines of the journal, and the day when only "some time since" is known (\x01: a date).
    JournalArrived, JournalLeft, JournalMoved, JournalTogether, JournalBuilding,
    // A word a package cannot do without goes here, with its French and its translations at the end of the two tables
    // in language.cpp.
    Count,
};
inline constexpr std::size_t WordCount = std::size_t(Word::Count);

// The word `i` places after `first`: one of a run above (a tab, a category, a tie, a feeling).
constexpr Word After(Word first, std::size_t i) {
    return Word(std::size_t(first) + i);
}

// Never null.
const char* Say(Lang lang, Word word);
// A birthday as the game writes it (T_MiiProfile_Birthday_02: order, separator, zeros); in French the month in
// letters (ours). "" for what is no date.
std::string BirthDate(Lang lang, int day, int month);
// From one such day to another, "16 – 19 décembre"; a single day when both are the same.
std::string DayRange(Lang lang, int day, int month, int to_day, int to_month);
// An age beside the word Age: with the game's unit, or the number alone where the game has none.
std::string Age(Lang lang, int years);
// `text` with its "\x01" and "\x02" replaced.
std::string Fill(std::string_view text, std::string_view first, std::string_view second = {});

} // namespace tlc
