// SPDX-License-Identifier: GPL-3.0-or-later
// [LIVE] Where the residents really are, as the running game has them: read in its memory, never written. Every step is
// checked (docs/MEMORY_MAP.md, "Les habitants dehors"), and nothing is believed that does not carry the name the save
// gives to that resident. Anything else is "unknown", with its reason: never a guess. Reader reads, Track turns the
// readings into figures that move. No Eden dependency: the caller gives a function that reads.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "walkers.h"

namespace tlc::live {

// ---- The only place where the offsets of the game are ----

struct Layout {
    std::array<std::uint8_t, 8> build; // the first bytes of the build ID: valid for this one only
    // In the main module
    std::uint64_t root;                   // holds the address of the manager
    std::uint64_t manager_class;          // what its first word must be, and so on below
    std::uint64_t entry_class, entry_set, entry_empty; // of an entry of the list; its state: in use, not
    std::uint64_t node_class, place_class, matrix_class, name_class;
    // From the start of each object
    std::uint64_t manager_list;           // the list: {capacity, address of the entries}
    std::uint64_t list_capacity;          // the value it must have
    std::uint64_t entry_size, entry_state, entry_node;
    std::uint64_t node_place, node_matrix; // addresses of two parts of the resident
    std::uint64_t place_head, place_class_at, place_xyz, place_number; // from what node_place gives
    std::uint64_t matrix_rows;            // 3 rows of 4: the place in the last column, the way they face in the third
    std::uint64_t name_before;            // the name's object is that far before the node: {class, address, capacity}, text
};
inline constexpr Layout B39F{
    {0xB3, 0x9F, 0xEF, 0x37, 0x3F, 0xB1, 0x21, 0x54},
    0x5232D58, 0x3249368, 0x3244BB8, 0x32478A8, 0x3072AE0, 0x3245620, 0x3245E08, 0x3245718, 0x30863E8,
    0xE0, 0x600, 0x30, 0x10, 0x18,
    0x28, 0xF8,
    0x00, 0x08, 0x50, 0x2C28,
    0xE0, 0xD6318};
const Layout* LayoutOf(std::span<const std::uint8_t> build_id); // null: not a build we know

// The middle of the cell (0, 0) of the save is at (-118, -78), and a cell is 2 units: 163 of 175 placed objects.
inline constexpr float CellUnits = 2, FirstX = -118, FirstZ = -78;
inline constexpr std::size_t MostResidents = 70; // Mii.sav has 70 places

// ---- One reading ----

struct Memory {
    std::uint64_t main = 0, main_size = 0, heap = 0, heap_end = 0;
    std::function<bool(std::uint64_t at, void* out, std::size_t size)> read; // false: not there, and nothing is used
};
// Reads, and counts what it read. The checks on an address and on a class are the same everywhere.
class Peek {
public:
    explicit Peek(const Memory& memory) : m{memory} {}
    template <class T>
    bool Get(std::uint64_t at, T& to) {
        return Bytes(at, &to, sizeof to);
    }
    bool Bytes(std::uint64_t at, void* to, std::size_t size) {
        ++reads, bytes += size;
        return m.read(at, to, size);
    }
    bool InHeap(std::uint64_t at, std::uint64_t size, std::uint64_t step = 8) const { // `step`: 4 and 1 in the game's tables
        return at % step == 0 && at >= m.heap && at < m.heap_end && size <= m.heap_end - at;
    }
    bool Class(std::uint64_t word, std::uint64_t offset) const { return word == m.main + offset; }

    const Memory& m;
    int reads = 0;
    std::size_t bytes = 0;
};
struct Who { // of the save
    std::uint32_t slot = 0;
    std::u16string name;
    bool operator==(const Who&) const = default;
};
std::u16string Utf16(std::string_view utf8); // what is not UTF-8 gives an empty name, which nobody has

// Who a resident of the running game is. Its name first: the game gives each one a number too, which is not always
// their place in the save (seen on the console: docs/MEMORY_MAP.md). So the number only tells apart
// residents with one name.
struct Tag {
    std::u16string name;
    std::uint32_t number = 0;
};
// The name and the number of the resident at `node`; null when they are what they should be, else what is not.
const char* ReadTag(const Layout& layout, Peek& peek, std::uint64_t node, Tag& tag);
// For each tag its place in `people`; -1: a name nobody has in the save; -2: two residents cannot be told apart.
std::vector<int> Match(std::span<const Who> people, std::span<const Tag> tags);

enum class Where : std::uint8_t { Unknown, Indoors, Outside };
struct Spot {
    Where where = Where::Unknown;
    float x = 0, y = 0;   // Outside: the feet, in cells of the picture of the map (walkers.h, Stroller)
    float dx = 0, dy = 0; // the way they face on it, a length of 1
};
struct Reading {
    std::vector<Spot> spots;   // one per Who, in their order
    const char* why = nullptr; // what was wrong, for the log; null: everything was right
    std::string odd;           // for the log, without any name: who is not where the numbers say, or is not known
    int outside = 0, reads = 0;
    int apart = 0;             // residents whose two places do not agree: unknown this time, the others are not touched
    float gap = 0;             // the widest of those, in the units of the game, for the log
    std::size_t bytes = 0;
};
Reading Read(const Layout& layout, const Memory& memory, std::span<const Who> people);

// ---- From the readings to the map ----

// Times in milliseconds of one clock.
class Track {
public:
    // Ours. Late: shown that long after it was read, between two readings. Forget: without a good reading for that long,
    // nobody is known to be outside any more. Gone: that many readings in a row say indoors before they leave the map.
    static constexpr std::int64_t Late = 150, Forget = 2000, Apart = 1000;
    static constexpr int Gone = 2;
    // Someone who could not be read for an instant is shown later, up to Latest, so that their walk does not stop at each
    // hole; on time again once there was none for Calm. Their delay changes by Drift of the time that goes by.
    static constexpr std::int64_t Latest = 400, Beyond = 50, Calm = 2000;
    static constexpr float Drift = 0.25f;
    // The game's walk: 0.70 to 0.79 cell a second in 97 s of readings. Beyond these, it is a jump: nobody slides.
    static constexpr float Step = 0.75f, Fast = 3;  // cells; cells a second
    static constexpr float Still = 0.05f;           // cells a second

    void Take(std::span<const Who> people, const Reading& reading, std::int64_t at);
    void Clear() { all_.clear(); }
    // Who is outside at `now`, by slot.
    std::vector<std::uint32_t> Outside(std::int64_t now) const;
    // Where they are at `now`, north first. `back`: the figure of that resident can be seen from behind.
    void Now(std::int64_t now, Gait gait, const std::function<bool(std::uint32_t slot)>& back, std::vector<Stroller>& out);

private:
    struct Sample {
        std::int64_t at;
        Spot spot;
    };
    struct One {
        std::uint32_t slot = 0;
        std::deque<Sample> seen; // in order; never empty
        std::int64_t known = 0;  // the last time a reading said outside
        int indoors = 0;
        std::int64_t holed = 0; // until when `wanted` holds
        float wanted = Late, late = Late;
        std::optional<std::int64_t> drawn;
        // Of the figure
        std::optional<std::pair<float, float>> shown;
        Facing facing = Facing::Down;
        float loops = 0;
    };
    std::vector<One> all_;
};

} // namespace tlc::live
