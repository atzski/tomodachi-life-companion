// SPDX-License-Identifier: GPL-3.0-or-later
#include "live_world.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <optional>
#include <string_view>

namespace tlc::live {

const WorldLayout* WorldLayoutOf(std::span<const std::uint8_t> build_id) { return DataLayoutOf(build_id) ? &World_B39F : nullptr; }

namespace {

constexpr std::size_t MostBuilt = 4096; // of one heap: the save has room for 2150 things
constexpr std::uint32_t Width = 120, Height = 80;

template <class T>
T Word(const std::uint8_t* from) {
    T v;
    std::memcpy(&v, from, sizeof v);
    return v;
}

// The fields of a whole .sav, to be written over. Damaged: none.
class Fields {
public:
    explicit Fields(std::vector<std::uint8_t>& file) : file_{file} {
        if (file.size() < 0x20 || U32(0) != 0x01020304 || U32(8) < 0x20 || U32(8) > file.size() || U32(8) % 8 != 0)
            return;
        FieldType kind{};
        for (std::size_t at = 0x20; at < U32(8); at += 8)
            if (const auto hash = U32(at))
                all_[hash] = {kind, at + 4};
            else
                kind = FieldType(U32(at + 4));
    }
    // The elements of an array of 4 or 8 bytes, or of bits; empty: not there.
    std::span<std::uint8_t> Array(const std::string& name, FieldType kind) const {
        const auto it = all_.find(Murmur3(name));
        if (it == all_.end() || it->second.kind != kind)
            return {};
        const std::size_t at = U32(it->second.at);
        if (at > file_.size() || file_.size() - at < 4)
            return {};
        const std::size_t count = U32(at), size = kind == FieldType::BoolArray ? (count + 7) / 8 : count * (kind == FieldType::UInt64Array ? 8 : 4);
        return size <= file_.size() - at - 4 ? std::span{file_}.subspan(at + 4, size) : std::span<std::uint8_t>{};
    }
    std::span<std::uint8_t> Scalar(const std::string& name, FieldType kind) const {
        const auto it = all_.find(Murmur3(name));
        if (it == all_.end() || it->second.kind != kind)
            return {};
        if (kind != FieldType::UInt64)
            return std::span{file_}.subspan(it->second.at, 4);
        const std::size_t at = U32(it->second.at);
        return at <= file_.size() && file_.size() - at >= 8 ? std::span{file_}.subspan(at, 8) : std::span<std::uint8_t>{};
    }

private:
    struct Field {
        FieldType kind;
        std::size_t at;
    };
    std::uint32_t U32(std::size_t at) const { return Word<std::uint32_t>(file_.data() + at); }
    std::vector<std::uint8_t>& file_;
    std::unordered_map<std::uint32_t, Field> all_;
};

template <class T>
T At(std::span<const std::uint8_t> array, std::size_t i) {
    return Word<T>(array.data() + i * sizeof(T));
}
template <class T>
void Put(std::span<std::uint8_t> array, std::size_t i, T v) {
    if ((i + 1) * sizeof v <= array.size()) // a column the save has not stays away
        std::memcpy(array.data() + i * sizeof v, &v, sizeof v);
}

// What the game calls the states, by their rank.
const std::array<std::uint32_t, 5> States{Murmur3("Lock"), Murmur3("New"), Murmur3("Arrived"), Murmur3("Opened"), Murmur3("Obtained")};

struct Record {
    std::uint32_t key = 0;
    std::uint64_t last = 0;
    std::uint32_t own = 0, fresh = 0, state = 0;
};
std::optional<Record> RecordOf(const WorldLayout& l, Peek& peek, const std::uint8_t* at, std::uint64_t kind) {
    Record r{0, Word<std::uint64_t>(at + l.last), Word<std::uint32_t>(at + l.own), Word<std::uint8_t>(at + l.fresh), Word<std::uint32_t>(at + l.state)};
    return peek.Class(Word<std::uint64_t>(at), kind) && r.fresh <= 1 && r.state < States.size() ? std::optional{r} : std::nullopt;
}

bool ReadShelf(const WorldLayout& l, Peek& peek, std::uint64_t stock, const WorldLayout::Shelf& shelf, std::vector<Record>& out) {
    struct {
        std::uint64_t kind, root, end, first;
        std::uint32_t count, room;
    } head;
    if (!peek.Get(stock + shelf.at, head) || !peek.Class(head.kind, shelf.kind) || head.room != shelf.room || head.count == 0 || head.count > head.room ||
        !peek.InHeap(head.first, head.room * shelf.node) || head.end != head.first + head.count * shelf.node || head.root < head.first || head.root >= head.end)
        return false;
    std::vector<std::uint8_t> nodes(std::size_t(head.count * shelf.node));
    if (!peek.Bytes(head.first, nodes.data(), nodes.size()))
        return false;
    for (std::uint32_t i = 0; i < head.count; ++i) {
        const auto* node = nodes.data() + i * shelf.node;
        auto r = RecordOf(l, peek, node + l.node_record, shelf.record);
        if (!r)
            return false;
        r->key = Word<std::uint32_t>(node + l.node_key);
        out.push_back(*r);
    }
    return true;
}

// The columns of a shelf that is made of arrays.
struct Columns {
    std::span<std::uint8_t> own, state, fresh, last;
    std::size_t count = 0; // 0: not there
    Columns(const Fields& file, const std::string& name)
        : own{file.Array(name + ".OwnNum", FieldType::IntArray)}, state{file.Array(name + ".State", FieldType::EnumArray)},
          fresh{file.Array(name + ".IsNewlyOwned", FieldType::BoolArray)}, last{file.Array(name + ".LastObtainedSec", FieldType::UInt64Array)} {
        count = own.size() == state.size() ? own.size() / 4 : 0;
    }
    void Set(std::size_t i, const Record& r) const {
        Put(own, i, r.own), Put(state, i, States[r.state]), Put(last, i, r.last);
        if (i / 8 < fresh.size())
            fresh[i / 8] = std::uint8_t((fresh[i / 8] & ~(1u << i % 8)) | r.fresh << i % 8);
    }
    int Known() const { // met or more
        int n = 0;
        for (std::size_t i = 0; i < count; ++i)
            n += At<std::uint32_t>(state, i) != States[0] && At<std::uint32_t>(state, i) != 0;
        return n;
    }
};

// One of the game's, put in its place in a save: those the save had, then the free places.
struct Built {
    std::uint32_t key = 0;
    std::int32_t x = 0, y = 0;
    std::uint32_t turn = 0; // the bits of a float
    std::int32_t house = -1;
};

// What a child of those heaps is; null: nothing that is built. False: it cannot be told.
bool BuiltOf(const WorldLayout& l, Peek& peek, std::uint64_t child, std::optional<Built>& out) {
    std::vector<std::uint8_t> room(std::size_t(l.part_near - l.part_from + l.part_size));
    const auto find = [&](std::uint64_t end) -> const std::uint8_t* {
        for (std::uint64_t at = 0; at < end - l.part_from; at += 8)
            if (peek.Class(Word<std::uint64_t>(room.data() + at), l.part_class))
                return room.data() + at;
        return nullptr;
    };
    if (!peek.InHeap(child, l.part_end + l.part_size) || !peek.Bytes(child + l.part_from, room.data(), room.size()))
        return false;
    const auto* part = find(l.part_near);
    if (!part) { // further, or not at all
        room.resize(std::size_t(l.part_end - l.part_from + l.part_size));
        if (!peek.Bytes(child + l.part_from, room.data(), room.size()))
            return false;
        part = find(l.part_end);
    }
    if (!part || Word<std::uint32_t>(part + l.part_placed) == 0 || part[l.part_hand] != 0)
        return true;
    for (auto at = l.cell_from; at <= l.cell_to; at += 8) {
        if (!peek.Class(Word<std::uint64_t>(part + at - 8), l.cell_class))
            continue;
        Built b{Word<std::uint32_t>(part + l.part_key), Word<std::int32_t>(part + at), Word<std::int32_t>(part + at + 4), Word<std::uint32_t>(part + l.part_turn)};
        if (b.key == 0 || b.x < 0 || b.x >= std::int32_t(Width) || b.y < 0 || b.y >= std::int32_t(Height) || !std::isfinite(Word<float>(part + l.part_turn)))
            return false;
        if (b.key == l.house) {
            const auto number = child + l.part_from + std::uint64_t(part - room.data()) + at + l.house_number;
            if (!peek.InHeap(number, 4, 4) || !peek.Get(number, b.house))
                return false;
        }
        out = b;
        return true;
    }
    return false;
}

} // namespace

const char* ReadOwned(const WorldLayout& l, Peek& peek, const ThingNames& names, std::vector<std::uint8_t>& player) {
    const auto& m = peek.m;
    std::uint64_t owner = 0, stock = 0, kind = 0;
    if (!m.read || m.main_size < l.owner + 8 || m.heap >= m.heap_end || names.foods.empty())
        return "TLC data: the memory cannot be read";
    if (!peek.Get(m.main + l.owner, owner) || !peek.InHeap(owner, l.stock + 8) || !peek.Get(owner, kind) || !peek.Class(kind, l.owner_class) ||
        !peek.Get(owner + l.stock, stock) || !peek.InHeap(stock, l.style.at + 0x28) || !peek.Get(stock, kind) || !peek.Class(kind, l.stock_class))
        return "TLC data: the things have no owner";
    std::vector<Record> food, object, floor, goods, style;
    if (!ReadShelf(l, peek, stock, l.food, food) || !ReadShelf(l, peek, stock, l.object, object) || !ReadShelf(l, peek, stock, l.floor, floor) ||
        !ReadShelf(l, peek, stock, l.goods, goods) || !ReadShelf(l, peek, stock, l.style, style))
        return "TLC data: a shelf is not one";

    auto now = player; // all or nothing
    const Fields file{now};
    int before = 0, after = 0;
    { // in the order of the save, which is the one of the game's tables
        const Columns to{file, "Player.FoodInfo"};
        before += to.Known();
        for (const auto& r : food)
            if (const auto it = names.foods.find(r.key); it != names.foods.end() && it->second < to.count)
                to.Set(it->second, r);
        after += to.Known();
    }
    const auto keyed = [&](const std::string& name, const std::vector<Record>& from) {
        const Columns to{file, name};
        const auto keys = file.Array(name + ".KeyHash", FieldType::UIntArray);
        if (keys.size() / 4 != to.count)
            return;
        std::unordered_map<std::uint32_t, std::size_t> places;
        for (std::size_t i = 0; i < to.count; ++i)
            places.emplace(At<std::uint32_t>(keys, i), i);
        before += to.Known();
        for (const auto& r : from)
            if (const auto it = places.find(r.key); r.key && it != places.end())
                to.Set(it->second, r);
        after += to.Known();
    };
    keyed("Player.BuildingInfo2", object);
    keyed("Player.FloorInfo", floor);
    const auto coloured = [&](const std::string& name, std::uint64_t at) {
        const Columns to{file, name};
        if (to.count == 0)
            return true;
        std::vector<std::uint8_t> all(to.count * std::size_t(l.plain_size));
        if (!peek.InHeap(stock + at, all.size()) || !peek.Bytes(stock + at, all.data(), all.size()))
            return false;
        before += to.Known();
        for (std::size_t i = 0; i < to.count; ++i) {
            const auto r = RecordOf(l, peek, all.data() + i * l.plain_size, l.plain_record);
            if (!r)
                return false;
            to.Set(i, *r);
        }
        after += to.Known();
        return true;
    };
    if (!coloured("Player.ClothInfo.OwnInfoArray", l.cloth) || !coloured("Player.CoordinateInfo.OwnInfoArray", l.outfit))
        return "TLC data: the clothes are not there";
    const auto named = [&](const char* prefix, const std::unordered_map<std::uint32_t, std::string>& of, const std::vector<Record>& from) {
        for (const auto& r : from) {
            const auto it = of.find(r.key);
            if (it == of.end())
                continue;
            const auto name = prefix + it->second;
            const auto state = file.Scalar(name + ".State", FieldType::Enum);
            if (state.empty())
                continue;
            before += At<std::uint32_t>(state, 0) != States[0] && At<std::uint32_t>(state, 0) != 0, after += r.state != 0;
            Put(state, 0, States[r.state]), Put(file.Scalar(name + ".OwnNum", FieldType::Int), 0, r.own);
            Put(file.Scalar(name + ".IsNewlyOwned", FieldType::Bool), 0, r.fresh), Put(file.Scalar(name + ".LastObtainedSec", FieldType::UInt64), 0, r.last);
        }
    };
    named("Player.GoodsInfo2.", names.goods, goods);
    named("Player.InteriorRoomStyleInfo.", names.styles, style);
    if (after * 2 < before) // ours: nothing is forgotten once met, so the game has not loaded its own yet
        return "TLC data: the things are not those of the save";
    player = std::move(now);
    return nullptr;
}

const char* ReadBuilt(const WorldLayout& l, const DataLayout& d, Peek& peek, std::vector<std::uint8_t>& map) {
    std::uint64_t heap = 0;
    if (const auto* why = PeopleHeap(d, peek, heap))
        return why;
    std::vector<std::uint64_t> children;
    for (const auto name : {l.small_name, l.large_name}) { // the two that come next
        std::array<std::uint64_t, 5> head{};
        std::uint64_t next = 0;
        if (!peek.Get(heap + d.child_link + 8, next) || next < d.child_link || !peek.InHeap(heap = next - d.child_link, d.heap_child_count + 8) ||
            !peek.Get(heap, head) || !peek.Class(head[0], d.heap_class) || !peek.Class(head[4], name))
            return "TLC data: what is built has no heap";
        if (const auto* why = Children(d, peek, heap, MostBuilt, l.part_end + l.part_size, children))
            return why;
    }
    std::vector<Built> all;
    for (const auto child : children) {
        std::optional<Built> one;
        if (!BuiltOf(l, peek, child, one))
            return "TLC data: a thing of the island is not one";
        if (one)
            all.push_back(*one);
    }

    auto now = map;
    const Fields file{now};
    const auto keys = file.Array("MapObject.ActorKey", FieldType::UIntArray), x = file.Array("MapObject.Location.GridPosX", FieldType::IntArray),
               y = file.Array("MapObject.Location.GridPosY", FieldType::IntArray), turn = file.Array("MapObject.MapObjectMisc.RotY", FieldType::FloatArray),
               house = file.Array("MapObject.MapLink.LinkedMapId", FieldType::IntArray);
    const auto count = keys.size() / 4;
    if (count == 0 || x.size() != keys.size() || y.size() != keys.size() || turn.size() != keys.size() || house.size() != keys.size() || all.size() > count)
        return "TLC data: the save has no room for what is built";
    const auto key = [&](std::size_t i) { return At<std::uint32_t>(keys, i); };
    std::vector<bool> taken(count), done(all.size());
    const auto give = [&](auto&& fits) {
        for (std::size_t k = 0; k < all.size(); ++k)
            for (std::size_t i = 0; !done[k] && i < count; ++i)
                if (!taken[i] && fits(all[k], i)) {
                    taken[i] = done[k] = true;
                    if (key(i) != all[k].key) { // another thing's place: nothing of it stays
                        Put(keys, i, all[k].key);
                        for (const char* own : {"MapObject.UgcObje.UgcId", "MapObject.UgcExteriorId"})
                            for (const auto kind : {FieldType::UIntArray, FieldType::IntArray})
                                Put(file.Array(own, kind), i, 0u);
                    }
                    Put(x, i, all[k].x), Put(y, i, all[k].y), Put(turn, i, all[k].turn), Put(house, i, all[k].house);
                }
    };
    const auto same = [&](const Built& b, std::size_t i) { return key(i) == b.key && At<std::int32_t>(house, i) == b.house; };
    give([&](const Built& b, std::size_t i) { return same(b, i) && At<std::int32_t>(x, i) == b.x && At<std::int32_t>(y, i) == b.y; });
    give(same); // moved
    give([&](const Built&, std::size_t i) { return key(i) == 0; });
    give([&](const Built&, std::size_t) { return true; });
    for (std::size_t i = 0; i < count; ++i)
        if (!taken[i])
            Put(keys, i, 0u); // taken away
    map = std::move(now);
    return nullptr;
}

} // namespace tlc::live
