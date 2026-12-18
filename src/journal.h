// SPDX-License-Identifier: GPL-3.0-or-later
// The island's journal: what changed between a save of the game and the one before. [JOURNAL]
// An event is written only when the two saves prove it; what cannot be proven is dropped. Nothing from before the
// first save compared. No dependency on Eden. docs: DATA_MODELS.md, "Journal de l'île"; DECISIONS.md, D39.
#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "island.h"

namespace tlc::journal {

using Id = std::uint64_t; // of a resident: theirs for as long as they live here, whatever their place or name

struct Person {
    Id id = 0;
    std::uint32_t slot = 0;
    std::string name;
    bool feminine = false;
    std::uint64_t entered = 0; // Mii.MiiMisc.EntryInfo.NewEntryGameTime, 0: unknown
    std::optional<std::int32_t> level;
    std::optional<std::int32_t> house; // HouseMapId
    std::optional<Position> door;      // where that house stands
    std::optional<std::vector<std::uint8_t>> given; // EatInfo.GivenFlag, packed
    // Not kept in the file: what only the newer of two saves has to say.
    std::array<std::uint32_t, 4> tastes{}; // in the order of Taste; 0: none
    std::vector<Id> parents;               // family ties, as the game's profile shows them
};
struct Tie {
    Id a = 0, b = 0;
    Relation social = Relation::Other; // what each is to the other when both say the same, else Other
    bool fight = false;
    std::uint64_t set = 0; // Relation.Info.TypeSetTime, 0: unknown
};
struct Building {
    std::uint32_t actor = 0;
    bool locked = false; // never had yet
    std::optional<Position> cell;
};

// What the journal looks at in a save.
struct Facts {
    std::uint64_t island = 0; // Player.FirstBootTime, which no other game has
    std::uint64_t play = 0;   // Player.PlayTime, seconds: only goes up from a save to the next
    std::int64_t time = 0;    // when it was written, UTC seconds, and the console's zone
    std::int32_t offset = 0;
    std::int64_t lines = -1;  // MiiHistory.NextId; -1: unknown
    std::int64_t fed = 0;     // since when Person::given was not compared
    std::vector<Person> people;
    std::optional<std::vector<Tie>> ties;
    std::optional<std::vector<Building>> buildings;
};
// nullopt: this save does not say what is needed (when, whose, who).
std::optional<Facts> FactsFrom(const Island& island, const SaveContainer& player, const SaveContainer& mii);

enum class Kind : std::uint8_t {
    Arrived, Left, Friends, Lovers, Married, ExFriends, ExLovers, Divorced, Fight, Together, Moved, Level, Building, Food, Count,
};
enum class Taste : std::uint8_t { UltraBest, Best, Worst, UltraWorst };

struct Event {
    std::uint32_t number = 0; // 1, 2... in the order they were found
    Kind kind = Kind::Arrived;
    std::uint8_t taste = 0;   // Food
    std::uint32_t thing = 0;  // Level: as stored; Building: the actor; Food: Murmur3 of its name
    std::vector<Id> who;      // at most MostWho. Arrived: them, then their parents
    std::int64_t at = 0;      // UTC: its own time when the save gives it, else the save's
    std::int32_t day = 0, since = 0; // days from 1970 in the console's zone; since < day: some time between the two
    std::uint64_t play = 0;   // Facts::play of the save it was found in
    bool operator==(const Event&) const = default;
};
struct Known {
    Id id = 0;
    std::string name; // the last one
    bool feminine = false;
};
inline constexpr std::size_t MostWho = 4, MostEvents = 300, MostPeople = 70, MostFile = 256 * 1024; // ours

struct Journal {
    std::optional<Facts> last; // the save the next one is compared with
    std::vector<Event> events; // oldest first
    std::vector<Known> names;  // of those who live here, or are in an event
    std::uint32_t next = 1, opened = 0; // number of the next event; of the newest one when the page was last opened
    const Known* Find(Id id) const;
    std::uint32_t Newest() const;
    bool Fresh() const { return Newest() > opened; }
};

// Murmur3 of a food's name to the bit it has in GivenFlag (Catalog: save_index).
using Foods = std::map<std::uint32_t, std::uint32_t>;

enum class Verdict : std::uint8_t {
    First,  // nothing to compare with
    Next,   // a later save of the same game
    Older,  // an earlier one: what was found after it has not happened any more
    Branch, // the same game, but not what the last one became: nothing is told
};
Verdict Judge(const Facts& before, const Facts& now);
// Without `foods`, what was given waits for the next time they are there.
Verdict Take(Journal& journal, const Facts& now, const Foods* foods);

// The file: journal_<island, 16 digits>.bin, beside the portraits' folder.
std::vector<std::uint8_t> Write(const Journal& journal);
std::optional<Journal> Read(const std::vector<std::uint8_t>& bytes, std::uint64_t island); // nullopt: damaged, or another's
std::filesystem::path FileOf(const std::filesystem::path& folder, std::uint64_t island);
std::optional<Journal> Load(const std::filesystem::path& folder, std::uint64_t island);
bool Store(const std::filesystem::path& folder, const Journal& journal); // whole, or not at all

struct Date {
    int year, month, day;
};
Date DateOf(std::int32_t day); // from days since 1970

} // namespace tlc::journal
