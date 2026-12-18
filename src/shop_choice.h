// SPDX-License-Identifier: GPL-3.0-or-later
// What helps to choose in a shop: who likes the dish, wears the piece, has the room. [SHOP].
// The screen above shows the catalogue; this says of each resident what the player knows already.
//
// What it may say (docs/DECISIONS.md, "Boutiques : aide au choix"):
//   - a taste only once that food was given to that resident (Mii.MiiMisc.EatInfo.GivenFlag, tested first);
//   - what a resident wears, owns and lives in: the game shows it all;
//   - nothing invented: a field that cannot be read is nullopt, and its mark or picture is not drawn.
// Pure: no Eden, no drawing, no clock.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "island.h"
#include "shop_stock.h"

namespace tlc::shop {

// The shops whose page helps to choose; the others keep their list.
constexpr bool Chooses(Store s) {
    return s == Store::Food || s == Store::Clothes || s == Store::Interior;
}

struct Piece { // a garment in its colour
    Shelf shelf = Shelf::Cloth; // Cloth or Coordinate
    std::uint32_t hash = 0;     // CatalogItem::hash
    std::uint8_t color = 0;
    std::uint8_t category = 0;  // the shop's (Good::category)
    bool operator==(const Piece&) const = default;
};

struct Person {
    std::uint32_t slot = 0;
    std::string name;
    std::optional<std::int32_t> fullness;
    // Foods already given only. Liked: Ultra, Best, then Ranked, in that order.
    std::vector<std::uint32_t> liked, hated;
    std::optional<std::vector<bool>> given;     // bit n: the food of save index n
    std::optional<std::vector<Piece>> outfit;   // worn
    std::optional<std::vector<Piece>> wardrobe; // owned: outfits first, then by category
    std::optional<std::uint32_t> room;          // the style of the bedroom, 0: the one it came with; null: a shared house
    std::optional<std::uint8_t> facade;         // 0-15, the colour of a house nobody shares
};

// What a save says of them, copied while it is there: names and tables come later.
struct PersonRaw {
    std::uint32_t slot = 0;
    std::string name;
    std::optional<std::int32_t> fullness;
    FoodTastes food;
    std::optional<std::vector<bool>> given;
    std::optional<std::vector<Garment>> outfit;
    std::optional<std::vector<std::uint32_t>> clothes, outfits; // a word per ClothIndex or SaveIndex, a bit per colour
    std::optional<std::uint32_t> room;
    std::optional<std::uint8_t> facade;
    std::optional<std::uint8_t> personality; // Resident::personality
};
inline constexpr std::size_t MostPeople = 70; // Mii.* arrays
inline constexpr std::size_t ClothSlots = 1200, OutfitSlots = 400; // Mii.Belongings, per resident
inline constexpr std::size_t HouseRooms = 9; // House.RoomSettings, per house: the living room, then the bedrooms

// Save worker.
std::vector<PersonRaw> GatherPeople(const Island& island, const SaveContainer& mii, const SaveContainer& map);
// Asset worker. `player`: the clothes the player has had; the four every resident comes with are not among them.
std::vector<Person> ReadPeople(const std::vector<PersonRaw>& raw, const SaveContainer& player, const Catalog& catalog);

// Something on the counter. Interior: a whole group of styles, the same room in several colours.
struct Ware {
    Good good;                         // Interior: the colour shown
    std::vector<std::uint32_t> family; // Interior: the styles of the group that may be shown
    bool offer = false;
    bool owned = false;                // Interior: one of the colours was bought
    std::optional<std::uint32_t> index; // Food: CatalogItem::save_index
    bool operator==(const Ware&) const = default;
};
inline constexpr std::size_t MostWares = 240; // of the counter: the manifest's "repeat" (ours); a category shows the rest

// The offers first, then what was discovered, each thing once. `category` -1: all.
std::vector<Ware> WaresOf(const Stock& stock, Store store, int category, bool offers);
// What a resident owns, as the counter shows it.
std::vector<Ware> WardrobeOf(const Person& person, int category);

enum class Mark : std::uint8_t { None, Like, New, Has, Bad };
// Food: New: never given to them. Bad wins over Like. Clothes: Has: that piece in that colour. Interior:
// Has: the bedroom is of that group.
Mark MarkOf(const Person& person, const Ware& ware, Store store);
// What the counter says on its own: a room style already bought, in any colour.
Mark MarkOf(const Ware& ware, Store store);

// What a card shows. Only this goes in its picture and in the key of its picture.
struct Card {
    std::uint32_t slot = 0;
    std::string name;
    bool alone = false; // nothing stands beside the face: it takes the middle
    std::optional<std::int32_t> fullness;
    std::vector<std::uint32_t> foods; // liked
    std::vector<Piece> pieces;
    std::optional<std::uint32_t> room;
    std::optional<std::uint8_t> facade; // the room it came with: its house instead
    bool operator==(const Card&) const = default;
};
// `touched`: the article chosen; `stomachs`: how full they are is still true.
Card CardOf(const Person& person, Store store, const Ware* touched, bool stomachs);
std::uint64_t PrintOf(const Card& card);

// The cards of a page: sizes of the game's white tiles, by how many residents there are.
enum class Seat : std::uint8_t { Large, Medium, Small, Tiny }; // 1-3, 4-6, 7-15, 16-70
struct SeatSize {
    int width, height, columns, gap, top;
};
inline constexpr std::array<SeatSize, 4> Seats{{{380, 400, 3, 18, 238}, {386, 254, 3, 14, 188}, {232, 168, 5, 10, 188}, {164, 164, 7, 8, 188}}};
// Rooms are wide pictures: they keep the small card however many there are.
constexpr Seat SeatOf(std::size_t people, Store store) {
    return people <= 3 ? Seat::Large : people <= 6 ? Seat::Medium : people <= 15 || store == Store::Interior ? Seat::Small : Seat::Tiny;
}
constexpr bool Scrolls(std::size_t people) { return people > 15; }
struct Grid2 {
    Seat seat;
    int dy;                  // of the whole grid: fewer rows than the place takes, they stand in its middle
    std::vector<int> shift;  // of each card, so that a short last row is in the middle; empty: none
    int bottom;              // page coordinates, of the last row
};
Grid2 LayOut(std::size_t people, Store store);

// At rest: foods, the emptiest stomach first, those not known last; else the order of the save.
std::vector<std::size_t> OrderOf(const std::vector<Person>& people, Store store);
// The same, those it concerns first: who likes it, who could, who has it, who hates it.
std::vector<std::size_t> OrderFor(const std::vector<Person>& people, const std::vector<std::size_t>& rest, const Ware& ware, Store store);
// The counter for a resident: what they like first, or the style of their room.
std::vector<Ware> WaresFor(const Person& person, const std::vector<Ware>& wares, Store store);

} // namespace tlc::shop
