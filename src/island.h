// SPDX-License-Identifier: GPL-3.0-or-later
// What the companion knows about the island, decoded from the last save.
// nullopt = not available in this save; it is never the same thing as 0 or an empty name.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "save_container.h"

namespace tlc {

// Order is part of the page contract: manifest.json maps these numbers to text.
enum class Relation : std::uint8_t {
    Other, Know, Friend, ExFriend, Lover, ExLover, Couple, Divorce, Parent, Child,
    OlderSibling, YoungerSibling, GrandParent, GrandChild, Relative,
};
enum class Feeling : std::uint8_t {
    None, Normal, Good, Irritate, Deject, Careless, Angry, Depress, Worry,
};

// How one resident sees another: "who `slot` is to me".
struct Bond {
    std::uint32_t slot;
    Relation kin;    // family tie, Other when there is none
    Relation social; // Other when they have not met
    std::optional<bool> fighting;
    std::optional<std::int32_t> meter; // 0-200, how strongly; see FeelingRank
    // The game's "Amour secret": bit 1 of DirectionalInfo.BitFlag, one word per way (the other bits: not read,
    // unknown). nullopt: the save does not tell. Shown as LoveOf (relations.h) says, as the game does (D44).
    std::optional<bool> loves = std::nullopt; // I love `slot`, who has not been told
    std::optional<bool> loved = std::nullopt; // `slot` loves me: the same bit, the other way of the pair
};

// The seven steps the game names ("Cordialité", "Amitié"...), from a Bond::meter.
int FeelingRank(std::int32_t meter);

// Order of the 16 types in the game's own colour animation; type / 4 is the family of four.
enum class Family : std::uint8_t { Easygoing, Energetic, Reserved, Confident };

struct Position {
    std::int32_t x;
    std::int32_t y;
};

struct Birthday {
    std::int32_t day;
    std::int32_t month;
};

// What a resident thinks of food: Murmur3 of FoodParam.Name, 0 when the slot holds no food.
// A favourite or a dislike is a spoiler until that food was given (Resident::given_food).
struct FoodTastes {
    std::optional<std::uint32_t> ultra_best;
    std::optional<std::uint32_t> best;
    std::optional<std::array<std::uint32_t, 3>> ranked; // only foods already eaten
    std::optional<std::uint32_t> worst;
    std::optional<std::uint32_t> ultra_worst;
};

// The parts of Mii.MiiMisc.ClothInfo, in the save's own naming.
enum class ClothPart : std::uint8_t {
    Headwear, Accessory, All, Tops, Topslong, BottomsA, BottomsB, Shoes, Coordinate,
};
inline constexpr std::size_t ClothPartCount = 9;

struct Garment {
    ClothPart part;
    std::uint32_t key; // Murmur3 of the RSDB Cloth row id, or of "CoordinateNNNN"
    std::optional<std::int32_t> color;
};

// What the game blinks over the head of a resident who waits for the player (signs.h). Never from a save.
enum class HeadSign : std::uint8_t { None, MiniGame, Accident, Invitation };

struct Resident {
    std::uint32_t slot;
    std::string name;
    std::optional<std::int32_t> satisfaction_level; // stored from 0, the game shows from 1
    std::optional<std::int32_t> satisfaction_meter; // 0-100, progress to the next level
    std::optional<Birthday> birthday;
    std::optional<Feeling> feeling;
    // What they have to say: Mii.Trouble.Info.Id, Murmur3 of TroubleParam.Name, 0 = nothing. Only its bubble
    // is shown (thoughts.h); which trouble it is stays undisclosed.
    std::optional<std::uint32_t> trouble;
    std::optional<Position> house;
    std::optional<std::uint8_t> personality; // 0-15
    bool feminine = false;                   // picks the feminine form of a word, nothing else
    std::optional<std::vector<Bond>> bonds; // only people with a tie
    std::optional<std::int32_t> birth_year;
    FoodTastes food;
    std::optional<std::vector<bool>> given_food; // bit n: the player gave the food of TemporaryId n
    std::optional<std::int32_t> fullness;        // 0-100; 0 is a real empty stomach
    std::optional<std::vector<Garment>> outfit;  // pieces worn, empty parts left out
    // Mii.Trouble.Info.EndGameTime: Unix seconds on the console's clock (as Player.LastClockSnapshot, 0x40),
    // 0 = none set. Seen one hour after the trouble began.
    std::optional<std::uint64_t> trouble_end;
    HeadSign sign = HeadSign::None; // of the running game (live_data.h)
    // Slots the current trouble is about, -1 = none. Undisclosed in the game until asked.
    std::optional<std::array<std::int32_t, 4>> trouble_targets;
    std::optional<std::vector<std::uint8_t>> char_info; // CharInfoEx, 152 bytes, not decoded yet
};

struct GameDate {
    std::int32_t year;
    std::int32_t month;
    std::int32_t day;
};

// One line of Player.sav MiiHistory.Info, raw. Some kinds are spoilers: the
// reader keeps them, what is shown is decided later.
struct HistoryEntry {
    std::int64_t id; // handed out in turn (MiiHistory.NextId); -1 marks a free line, never kept
    std::uint32_t text; // DataStringId: Murmur3 of a MiiHistoryParam row, or a Trouble/Demo id
    std::array<std::int32_t, 4> mii; // slots, -1 = none
    std::optional<std::uint64_t> time; // Unix seconds
    std::optional<std::uint32_t> item_kind; // Murmur3 of a CONTENT_KIND value
    std::optional<std::uint32_t> item;      // e.g. Murmur3 of GoodsParam.Name
    std::optional<std::int32_t> ugc_text;
};

struct PlacedObject {
    std::uint32_t actor; // Murmur3 of the actor name
    Position cell;
    std::optional<std::int32_t> rot_y; // degrees
    std::optional<std::int32_t> link;  // LinkedMapId, matches Mii.Location.HouseMapId
    // The player's creation it shows: UgcObje.UgcId or UgcExteriorId as read, then Creation::ground once
    // PlaceCreations (creations.h) found it; 0: none.
    std::uint32_t creation = 0;
};
struct CreationList; // creations.h

inline constexpr std::uint32_t MapWidth = 120;
inline constexpr std::uint32_t MapHeight = 80;

struct Island {
    std::optional<std::string> name;
    std::optional<std::uint32_t> money_raw; // hundredths, see docs/DATA_MODELS.md
    std::optional<std::vector<Resident>> residents;
    std::optional<std::vector<std::uint32_t>> floor; // column-major: x * MapHeight + y
    std::vector<Position> objects;
    bool in_euros = false; // the player chose a currency; only this one has been seen in the game
    std::string language; // the game's own code ("EUfr"), empty when unknown
    std::optional<GameDate> today; // the island's calendar
    std::optional<std::vector<HistoryEntry>> history; // oldest first
    std::optional<std::vector<PlacedObject>> placed;   // same objects as `objects`, with details
    std::shared_ptr<const CreationList> creations;     // null: not read; `floor` and `placed` name them
};

Island DecodeIsland(const SaveContainer* player, const SaveContainer* mii,
                    const SaveContainer* map);

// The player's inventory, raw: keys only, names come from the game's tables later.
// Order of Menu_Item_00's categories.
enum class InventoryShelf : std::uint8_t { Food, Cloth, Coordinate, Goods, MapObject, MapFloor, RoomStyle };
// Stored as Murmur3 of the name; GameDataList's RawValues give this order.
enum class ItemState : std::uint8_t { Lock, New, Arrived, Opened, Obtained };

struct StockEntry {
    std::uint32_t index; // slot in the save's table
    // Food: TemporaryId. Cloth: ClothIndex. Coordinate: SaveIndex. MapObject, MapFloor: Murmur3 of
    // the actor or floor name. Goods, RoomStyle: position in the list of names given.
    std::uint32_t key;
    std::uint8_t color; // Cloth and Coordinate only, else 0
    std::optional<std::int32_t> count;
    std::optional<ItemState> state; // nullopt: a value we do not know
    std::optional<bool> fresh;      // IsNewlyOwned
    std::optional<std::uint64_t> last_obtained; // Unix seconds, 0 = never
};

// Every slot that is not a plain Lock with nothing in stock. Goods and RoomStyle have one field
// per name: use ReadNamedInventory for them.
std::optional<std::vector<StockEntry>> ReadInventory(const SaveContainer& player, InventoryShelf shelf);
// Goods: GoodsParam.Name. RoomStyle: base of RoomStyleParam.__RowId.
std::optional<std::vector<StockEntry>> ReadNamedInventory(const SaveContainer& player, InventoryShelf shelf,
                                                          const std::vector<std::string>& names);

struct Picture {
    std::uint32_t width;
    std::uint32_t height;
    std::vector<std::uint8_t> rgba;
};

// [MII] The type (0-15) of the first four settings of a Mii's personality, 1 to 8 each, in the order of the game.
std::uint8_t PersonalityOf(const std::array<std::int32_t, 4>& v);

// Technical view of the terrain grid. Colours are ours, for debugging, NOT the game's.
std::optional<Picture> RenderTerrainDebug(const Island& island, std::uint32_t cell_px,
                                          const Position* highlight = nullptr);

} // namespace tlc
