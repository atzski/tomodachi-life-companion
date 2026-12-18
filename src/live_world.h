// SPDX-License-Identifier: GPL-3.0-or-later
// [LIVE] What the player owns and what stands on the island, as the running game has them: read in its memory, never
// written, long before it saves (docs/MEMORY_MAP.md, "Les objets et les constructions"). What is read is put in a copy of
// the save's own file, all of it or nothing, so that what reads a save reads it too. No Eden dependency.
#pragma once

#include <cstdint>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

#include "live_data.h"

namespace tlc::live {

// ---- With DataLayout, the only place where these offsets are ----

struct WorldLayout {
    // The player's things: [[main + owner] + stock]. A shelf is {class, root, end of the nodes, first node, count, room};
    // its nodes follow one another, each with the hash of a name and a record.
    std::uint64_t owner, owner_class, stock, stock_class;
    struct Shelf {
        std::uint64_t at, kind, record, node;
        std::uint32_t room;
    };
    Shelf food, object, floor, goods, style;
    std::uint64_t node_key, node_record;
    // Clothes and outfits: the records alone, one a colour, in the order of the save.
    std::uint64_t cloth, outfit, plain_record, plain_size;
    std::uint64_t last, own, fresh, state; // in a record; the state by its rank, not by its hash
    // What is built: two heaps that follow the one of the residents, whose children are one heap a thing.
    std::uint64_t small_name, large_name; // the text their names are at, in main
    std::uint64_t part_class, part_from, part_near, part_end, part_size; // the part of a thing that says where it is
    std::uint64_t part_key, part_hand, part_placed, part_turn;
    std::uint64_t cell_class, cell_from, cell_to; // the cell is right after that class, somewhere in between
    std::uint32_t house;                          // the key of a house, and where its number is, from its cell
    std::uint64_t house_number;
};
inline constexpr WorldLayout World_B39F{
    0x390F1A0, 0x31A0720, 0x88, 0x319EEC8,
    {0xF70, 0x319F158, 0x31A09C0, 0x48, 512}, {0x13000, 0x319F1C0, 0x31A0A40, 0x50, 512}, {0x27090, 0x319F228, 0x31A0AC0, 0x48, 50},
    {0x21CDE0, 0x319F360, 0x31A0B00, 0x40, 300}, {0x22A500, 0x319F430, 0x31A0A80, 0x50, 512},
    0x18, 0x20,
    0x28D48, 0x19FD98, 0x31A09C0, 0x28,
    0x08, 0x10, 0x14, 0x18,
    0x30981D5, 0x30981E0,
    0x3081BD0, 0x600, 0x6A0, 0x1800, 0x4A0,
    0x30, 0x3E, 0x140, 0x200,
    0x3071630, 0x300, 0x498,
    0xEF367ADA, 0x1518};
const WorldLayout* WorldLayoutOf(std::span<const std::uint8_t> build_id); // null: not a build we know

// What the tables of the game say of the names (Catalog): the place of a food in the save, the treasures, the room styles.
struct ThingNames {
    std::unordered_map<std::uint32_t, std::uint32_t> foods;
    std::unordered_map<std::uint32_t, std::string> goods, styles;
};

// `player`, a whole Player.sav: what is owned now takes the place of what was. Null: done; else why, and nothing was touched.
const char* ReadOwned(const WorldLayout& layout, Peek& peek, const ThingNames& names, std::vector<std::uint8_t>& player);
// `map`, a whole Map.sav: the same for what is built. What is in the player's hand is not built yet.
const char* ReadBuilt(const WorldLayout& layout, const DataLayout& data, Peek& peek, std::vector<std::uint8_t>& map);

} // namespace tlc::live
