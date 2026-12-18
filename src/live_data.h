// SPDX-License-Identifier: GPL-3.0-or-later
// [LIVE] What the save says, as the running game has it: read in its memory, never written. Two sources, each checked
// at every step (docs/MEMORY_MAP.md, "Les données du jeu en marche"):
//   the store   every field of the three files, by the hash of its name, as in a .sav: what the game writes when it saves.
//   the people  each resident of the running game, indoors or out, with what they have to say and how full they are.
// Whether the game changes the store between two saves is not proven, so Follow keeps what each source said and the log
// tells which one moved. Anything that does not check is "unknown": the save's value stays. No Eden dependency.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "island.h"
#include "live_places.h"
#include "save_container.h"

namespace tlc::live {

// ---- What is followed. One switch a group; off: the save's. ----
inline constexpr bool FollowTalk = true, FollowMoney = true, FollowHunger = true, FollowThings = true;
// Off: a tie may change in the game's data before its scene has told it (anti-spoiler), which no capture settles.
inline constexpr bool FollowRelations = false;

// ---- The only place where these offsets are ----

struct DataLayout {
    std::array<std::uint8_t, 8> build;
    // The store: [main + store] is its address; then one table a FieldType.
    std::uint64_t store, store_class, tables, table_size, table_class, table_class_step;
    // In a table: {class, count, values, {hash, index} of twice as many places, count and twice the count}
    std::uint64_t table_count, table_values, table_hashes, table_room;
    // The residents: [main + pool], its heap, whose children are one heap a resident.
    std::uint64_t pool, pool_class, pool_heap, heap_head, heap_class, heap_children, heap_child_count, child_link, child_class, child_parent, child_node;
    // From the node of a resident (Layout::node_class)
    std::uint64_t talk, talk_class, trouble, trouble_class, trouble_id, trouble_end;
    std::uint64_t full_before, full_class, full_value;
    // The effects the game plays on a resident: a list, where each leads to a row of the game's table, which leads to its name.
    std::uint64_t effects, effects_class, effects_list, effects_count, effect_before, effect_class, effect_row;
    // [main + editor]: the Mii being made, null anywhere but in the editor; its face (CharInfoEx), and two parts of the
    // editor around it, one before and one after.
    std::uint64_t editor, editor_face, editor_before, editor_before_class, editor_after, editor_after_class;
    // The player's money as the game spends it, long before a save: [[[main + money] + holder] + object], of its class;
    // the same number twice from `money_value` (docs/MEMORY_MAP.md).
    std::uint64_t money, money_holder, money_object, money_class, money_value;
};
inline constexpr DataLayout Data_B39F{
    {0xB3, 0x9F, 0xEF, 0x37, 0x3F, 0xB1, 0x21, 0x54},
    0x5239A90, 0x3265398, 0x08, 0x60, 0x32653B8, 0xA0,
    0x08, 0x10, 0x18, 0x20,
    0x386BF80, 0x3097D68, 0x28, 0x20, 0x321A940, 0x40, 0x50, 0x58, 0x321A3A8, 0x08, 0x11C0F8,
    0xFC20, 0x3092710, 0xFC50, 0x30711F8, 0x08, 0x78,
    0xD9E78, 0x3085FB8, 0x08,
    0x70F18, 0x32332F0, 0x28, 0x38, 0x10, 0x3233008, 0x20,
    0x38A34A0, 0x2C, 0xD8, 0x3178E10, 0x188, 0x3178C10,
    0x522D320, 0x2B0, 0x348, 0x31D1288, 0x38};
const DataLayout* DataLayoutOf(std::span<const std::uint8_t> build_id); // null: not a build we know

// The heap whose children are the residents. Null: there it is; else why not.
const char* PeopleHeap(const DataLayout& layout, Peek& peek, std::uint64_t& heap);
// The children of such a heap, `room` bytes each at least: a list that comes back to its head. Null: right, or none.
const char* Children(const DataLayout& layout, Peek& peek, std::uint64_t heap, std::size_t most, std::uint64_t room, std::vector<std::uint64_t>& out);

// ---- The store ----

// Any field by the hash of its name. Open before each use: the game may have moved it.
class Store {
public:
    static constexpr std::size_t Kinds = 33; // FieldType 0 to 32
    const char* Open(const DataLayout& layout, Peek& peek); // null: right
    std::optional<std::uint64_t> Scalar(Peek& peek, std::string_view name, FieldType kind);
    // The bytes of an array, as the file has them after its count; nullopt: not there, or not `count` elements.
    std::optional<std::vector<std::uint8_t>> Array(Peek& peek, std::uint32_t hash, FieldType kind, std::size_t count);
    // The names of a WString32 array.
    std::optional<std::vector<std::u16string>> Names(Peek& peek, std::string_view name);
    // `player`, a whole Player.sav: the fields of `things` are put in their place, the rest stays. False: nothing was touched.
    bool Things(Peek& peek, std::span<const std::uint32_t> things, std::vector<std::uint8_t>& player);

private:
    struct Table {
        std::uint64_t values = 0, hashes = 0;
        std::uint32_t count = 0;
        std::unordered_map<std::uint32_t, std::uint32_t> index; // of every field; read when first asked
    };
    const std::unordered_map<std::uint32_t, std::uint32_t>* Index(Peek& peek, FieldType kind);
    std::optional<std::uint64_t> At(Peek& peek, std::uint32_t hash, FieldType kind); // the value's object, its class checked
    const DataLayout* layout_ = nullptr;
    std::array<Table, Kinds> tables_;
};

// The fields of what the player owns, sorted: those of the five shelves that are arrays, and those of each treasure and
// each room style, whose names come from the game's tables (Catalog, CatalogItem::key).
std::vector<std::uint32_t> ThingFields(std::span<const std::string> goods, std::span<const std::string> styles);

// ---- One reading ----

struct Talk {
    std::uint32_t id = 0;  // 0: nothing to say
    std::uint64_t end = 0; // 0: none
    bool operator==(const Talk&) const = default;
};
template <class T>
struct Sources { // nullopt: unknown
    std::optional<T> person, store;
    bool operator==(const Sources&) const = default;
};
using Face = std::array<std::uint8_t, 152>; // CharInfoEx
// The Mii in the editor. `open` false: the game says that nobody is there; nullopt: it cannot be read.
struct Editing {
    bool open = false;
    Face face{};
    bool operator==(const Editing&) const = default;
};
std::optional<Editing> ReadEditor(const DataLayout& layout, const Memory& memory);

struct DataReading {
    struct One { // in the order of the people given
        Sources<Talk> talk;
        Sources<std::int32_t> full;
        std::optional<HeadSign> sign;
        bool operator==(const One&) const = default;
    };
    std::vector<One> people;
    std::optional<std::uint32_t> money; // the game's, as it spends it; read only once the store is this save's
    std::optional<std::vector<std::uint8_t>> player; // Player.sav with the things of now, when asked
    std::optional<int> ties;                         // feelings that are not the save's, for the log; when asked
    const char *why_store = nullptr, *why_people = nullptr; // null: right
    int known = 0;                                   // people found in the game
    std::string odd;                                 // as Reading::odd
    int reads = 0;
    std::size_t bytes = 0;
};
// What costs more, and is not asked each time; null: not read.
struct Ask {
    const std::vector<std::uint8_t>* player = nullptr; // the save's own Player.sav
    std::span<const std::uint32_t> things;             // ThingFields
    const std::vector<std::uint32_t>* meters = nullptr; // the save's Relation.Info.DirectionalInfo.Meter
};
DataReading ReadData(const DataLayout& layout, const Layout& places, const Memory& memory, Store& store, std::span<const Who> people,
                     const Ask& ask = {});

// ---- From the readings to the island ----

// The save, then what the game says since. A reading counts when the next one says the same.
// What a map is made of: the fields of Map.sav that the island is read from (island.cpp); and the one of Mii.sav that says
// whose house is whose. For Store::Things.
std::vector<std::uint32_t> MapFields();
std::vector<std::uint32_t> HomeFields();

class Follow {
public:
    void Save(const Island& island, std::vector<std::uint8_t> player); // a new one: it is newer than what was kept
    // `known`: a trouble of the game's table; null: the table is not read, only the save's and "nothing" are believed.
    // True: what Apply writes has changed.
    bool Take(const DataReading& reading, const std::function<bool(std::uint32_t)>& known);
    void Apply(Island& island) const; // the island of that save
    const std::vector<std::uint8_t>& Player() const { return player_; } // Player.sav, with the things of now
    // For the log: how many differ from the save in the people, and in the store.
    struct Moved {
        int people = 0, store = 0;
        bool operator==(const Moved&) const = default;
    };
    Moved TalkMoved() const { return talk_moved_; }
    Moved FullMoved() const { return full_moved_; }
    bool MoneyMoved() const { return money_ != saved_money_; }

private:
    struct One {
        std::uint32_t slot = 0;
        std::optional<Talk> saved_talk, talk;
        std::optional<std::int32_t> saved_full, full;
        bool talk_told = false, full_told = false; // by the person (Newest)
        HeadSign sign = HeadSign::None;
        bool operator==(const One&) const = default;
    };
    std::vector<One> all_;
    std::optional<std::uint32_t> saved_money_, money_;
    std::vector<std::uint8_t> player_, player_before_;
    std::vector<DataReading::One> before_; // of the reading before
    std::optional<std::uint32_t> money_before_;
    Moved talk_moved_, full_moved_;
};

} // namespace tlc::live
