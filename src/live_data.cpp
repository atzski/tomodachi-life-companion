// SPDX-License-Identifier: GPL-3.0-or-later
#include "live_data.h"

#include <algorithm>
#include <cstring>
#include <utility>

namespace tlc::live {

const DataLayout* DataLayoutOf(std::span<const std::uint8_t> build_id) {
    const auto& b = Data_B39F.build;
    return build_id.size() >= b.size() && std::equal(b.begin(), b.end(), build_id.begin()) ? &Data_B39F : nullptr;
}

namespace {

// How the store keeps a value of each kind: the class of its object, the step between two of them, and where the value
// is: of a scalar, it and its size; of an array, its {count, address}, and the size of an element in the file.
struct Shape {
    FieldType kind;
    std::uint64_t object_class;
    std::uint32_t step, value, size;
    bool array;
};
constexpr Shape Shapes[]{
    {FieldType::Bool, 0x3266880, 0x18, 0x15, 1, false},        {FieldType::BoolArray, 0x32668D8, 0x30, 0x20, 0, true},
    {FieldType::Int, 0x3266940, 0x20, 0x18, 4, false},         {FieldType::IntArray, 0x3266998, 0x30, 0x20, 4, true},
    {FieldType::FloatArray, 0x3266A58, 0x30, 0x20, 4, true},   {FieldType::Enum, 0x3266AC0, 0x30, 0x18, 4, false},        {FieldType::EnumArray, 0x3266B18, 0x40, 0x20, 4, true},
    {FieldType::UInt, 0x3267000, 0x20, 0x18, 4, false},        {FieldType::UIntArray, 0x3267058, 0x30, 0x20, 4, true},
    {FieldType::UInt64, 0x3267180, 0x28, 0x20, 8, false},      {FieldType::UInt64Array, 0x32671D8, 0x30, 0x20, 8, true},
    {FieldType::WString32Array, 0x32673A8, 0x78, 0x68, 0, true},
};
const Shape* ShapeOf(FieldType kind) {
    const auto* it = std::ranges::find(Shapes, kind, &Shape::kind);
    return it == std::end(Shapes) ? nullptr : it;
}

template <class T>
T Word(const std::uint8_t* from) {
    T v;
    std::memcpy(&v, from, sizeof v);
    return v;
}

constexpr std::uint32_t MostFields = 4096; // of one kind: the game has 1061 at most

// What the page of things reads (island.cpp, ShelfPrefixes): five shelves are arrays, the two others are scalars.
constexpr const char* Shelves[]{"Player.FoodInfo", "Player.ClothInfo.OwnInfoArray", "Player.CoordinateInfo.OwnInfoArray",
                                "Player.BuildingInfo2", "Player.FloorInfo"};
constexpr const char* Columns[]{".OwnNum", ".State", ".KeyHash", ".IsNewlyOwned", ".LastObtainedSec"};

} // namespace

std::vector<std::uint32_t> ThingFields(std::span<const std::string> goods, std::span<const std::string> styles) {
    std::vector<std::uint32_t> out;
    const auto add = [&](const std::string& prefix) {
        for (const char* column : Columns)
            out.push_back(Murmur3(prefix + column));
    };
    for (const char* shelf : Shelves)
        add(shelf);
    for (const auto& name : goods)
        add("Player.GoodsInfo2." + name);
    for (const auto& name : styles)
        add("Player.InteriorRoomStyleInfo." + name);
    std::ranges::sort(out);
    return out;
}

std::vector<std::uint32_t> MapFields() {
    std::vector<std::uint32_t> out;
    for (const char* name : {"MapGrid.GridX.GridZ.FloorKeyHash", "MapObject.ActorKey", "MapObject.Location.GridPosX", "MapObject.Location.GridPosY",
                             "MapObject.MapLink.LinkedMapId", "MapObject.MapObjectMisc.RotY", "MapObject.UgcObje.UgcId", "MapObject.UgcExteriorId"})
        out.push_back(Murmur3(name));
    std::ranges::sort(out);
    return out;
}
std::vector<std::uint32_t> HomeFields() { return {Murmur3("Mii.Location.HouseMapId")}; }

const char* Store::Open(const DataLayout& l, Peek& peek) {
    layout_ = &l;
    const auto& m = peek.m;
    std::array<std::uint8_t, 0x08 + 0x60 * Kinds> head;
    std::uint64_t at = 0;
    if (!m.read || m.main_size < l.store + 8 || m.heap >= m.heap_end)
        return "TLC data: the memory cannot be read";
    if (!peek.Get(m.main + l.store, at) || !peek.InHeap(at, head.size()) || !peek.Get(at, head))
        return "TLC data: no store";
    if (!peek.Class(Word<std::uint64_t>(head.data()), l.store_class))
        return "TLC data: the store is of another class";
    for (std::size_t k = 0; k < Kinds; ++k) {
        const auto* t = head.data() + l.tables + k * l.table_size;
        const auto count = Word<std::uint32_t>(t + l.table_count), used = Word<std::uint32_t>(t + l.table_room), room = Word<std::uint32_t>(t + l.table_room + 4);
        const auto values = Word<std::uint64_t>(t + l.table_values), hashes = Word<std::uint64_t>(t + l.table_hashes);
        if (!peek.Class(Word<std::uint64_t>(t), l.table_class + k * l.table_class_step))
            return "TLC data: a table of the store is of another class";
        if (count > MostFields || used != count || room != count * 2 || (count && (!peek.InHeap(values, 8) || !peek.InHeap(hashes, room * 8ull))))
            return "TLC data: a table of the store is not one";
        auto& known = tables_[k];
        if (known.values != values || known.hashes != hashes || known.count != count)
            known = {values, hashes, count, {}};
    }
    return nullptr;
}

const std::unordered_map<std::uint32_t, std::uint32_t>* Store::Index(Peek& peek, FieldType kind) {
    auto& t = tables_[std::size_t(kind)];
    if (!layout_ || t.count == 0)
        return nullptr;
    if (!t.index.empty())
        return &t.index;
    std::vector<std::uint64_t> places(std::size_t{t.count} * 2);
    if (!peek.Bytes(t.hashes, places.data(), places.size() * 8))
        return nullptr;
    std::vector<bool> seen(t.count);
    for (const auto p : places) {
        const auto hash = std::uint32_t(p), index = std::uint32_t(p >> 32);
        if (hash == 0)
            continue;
        if (index >= t.count || seen[index] || !t.index.emplace(hash, index).second)
            return t.index.clear(), nullptr;
        seen[index] = true;
    }
    if (t.index.size() != t.count) // every field has its place, once
        t.index.clear();
    return t.index.empty() ? nullptr : &t.index;
}

std::optional<std::uint64_t> Store::At(Peek& peek, std::uint32_t hash, FieldType kind) {
    const auto* shape = ShapeOf(kind);
    const auto* index = shape ? Index(peek, kind) : nullptr;
    const auto it = index ? index->find(hash) : decltype(index->find(hash)){};
    if (!index || it == index->end())
        return std::nullopt;
    const auto at = tables_[std::size_t(kind)].values + std::uint64_t{it->second} * shape->step;
    std::uint64_t word = 0;
    if (!peek.InHeap(at, shape->step) || !peek.Get(at, word) || !peek.Class(word, shape->object_class))
        return std::nullopt;
    return at;
}

std::optional<std::uint64_t> Store::Scalar(Peek& peek, std::string_view name, FieldType kind) {
    const auto at = At(peek, Murmur3(name), kind);
    const auto* shape = ShapeOf(kind);
    std::uint64_t v = 0;
    if (!at || shape->array || !peek.Bytes(*at + shape->value, &v, shape->size))
        return std::nullopt;
    return v;
}

std::optional<std::vector<std::uint8_t>> Store::Array(Peek& peek, std::uint32_t hash, FieldType kind, std::size_t count) {
    const auto at = At(peek, hash, kind);
    const auto* shape = ShapeOf(kind);
    std::array<std::uint64_t, 2> where{}; // count, address
    if (!at || !shape->array || kind == FieldType::WString32Array || !peek.Get(*at + shape->value, where) || where[0] != count || count == 0)
        return std::nullopt;
    std::vector<std::uint8_t> out(kind == FieldType::BoolArray ? (count + 7) / 8 : count * shape->size);
    if (where[1] % 4 != 0 || !peek.InHeap(where[1] & ~7ull, out.size() + 8) || !peek.Bytes(where[1], out.data(), out.size()))
        return std::nullopt;
    return out;
}

std::optional<std::vector<std::u16string>> Store::Names(Peek& peek, std::string_view name) {
    struct Text {
        std::uint64_t text;
        std::uint32_t capacity;
        char16_t units[34];
    };
    static_assert(sizeof(Text) == 0x50 && offsetof(Text, units) == 0x0C);
    const auto at = At(peek, Murmur3(name), FieldType::WString32Array);
    std::array<std::uint64_t, 2> where{};
    if (!at || !peek.Get(*at + ShapeOf(FieldType::WString32Array)->value, where) || where[0] == 0 || where[0] > MostFields ||
        !peek.InHeap(where[1], where[0] * sizeof(Text)))
        return std::nullopt;
    std::vector<Text> texts(static_cast<std::size_t>(where[0]));
    if (!peek.Bytes(where[1], texts.data(), texts.size() * sizeof(Text)))
        return std::nullopt;
    std::vector<std::u16string> out;
    for (std::size_t i = 0; i < texts.size(); ++i) {
        const auto& t = texts[i];
        const auto* end = std::find(t.units, t.units + 32, u'\0');
        if (t.text != where[1] + i * sizeof(Text) + offsetof(Text, units) || t.capacity != 32 || end == t.units + 32)
            return std::nullopt;
        out.emplace_back(t.units, end);
    }
    return out;
}

bool Store::Things(Peek& peek, std::span<const std::uint32_t> things, std::vector<std::uint8_t>& player) {
    const auto word = [&](std::size_t at) { return Word<std::uint32_t>(player.data() + at); };
    if (player.size() < 0x20 || word(0) != 0x01020304 || word(8) < 0x20 || word(8) > player.size() || word(8) % 8 != 0)
        return false;
    struct Change {
        std::size_t at;
        std::vector<std::uint8_t> bytes;
    };
    std::vector<Change> changes; // all or nothing
    // The scalars of one kind are read at once.
    std::unordered_map<std::uint32_t, std::vector<std::uint8_t>> rows;
    FieldType kind{};
    for (std::size_t at = 0x20; at < word(8); at += 8) {
        const auto hash = word(at), slot = word(at + 4);
        if (hash == 0) {
            kind = FieldType(slot);
            continue;
        }
        const auto* shape = ShapeOf(kind);
        if (!shape || kind == FieldType::WString32Array || !std::ranges::binary_search(things, hash))
            continue;
        if (shape->array) {
            const std::size_t first = std::size_t{slot} + 4;
            if (first > player.size())
                return false;
            const std::size_t count = word(slot);
            auto now = Array(peek, hash, kind, count);
            if (!now || now->size() > player.size() - first)
                return false;
            changes.push_back({first, std::move(*now)});
            continue;
        }
        const auto* index = Index(peek, kind);
        const auto it = index ? index->find(hash) : decltype(index->find(hash)){};
        if (!index || it == index->end())
            return false;
        auto& all = rows[std::uint32_t(kind)];
        const auto& table = tables_[std::size_t(kind)];
        if (all.empty()) {
            all.resize(std::size_t{table.count} * shape->step);
            if (!peek.InHeap(table.values, all.size()) || !peek.Bytes(table.values, all.data(), all.size()))
                return false;
        }
        const auto* row = all.data() + std::size_t{it->second} * shape->step;
        if (!peek.Class(Word<std::uint64_t>(row), shape->object_class))
            return false;
        Change c{shape->size == 8 ? slot : at + 4, {row + shape->value, row + shape->value + shape->size}};
        c.bytes.resize(std::max<std::size_t>(c.bytes.size(), 4)); // a Bool fills its slot
        if ((kind == FieldType::Bool && c.bytes[0] > 1) || c.at > player.size() || c.bytes.size() > player.size() - c.at)
            return false;
        changes.push_back(std::move(c));
    }
    for (const auto& c : changes)
        std::ranges::copy(c.bytes, player.begin() + std::ptrdiff_t(c.at));
    return !changes.empty();
}

const char* PeopleHeap(const DataLayout& l, Peek& peek, std::uint64_t& heap) {
    const auto& m = peek.m;
    std::uint64_t pool = 0, kind = 0;
    if (!m.read || m.main_size < l.pool + 8 || m.heap >= m.heap_end)
        return "TLC data: the memory cannot be read";
    if (!peek.Get(m.main + l.pool, pool) || !peek.InHeap(pool, l.pool_heap + 8) || !peek.Get(pool, kind) || !peek.Class(kind, l.pool_class))
        return "TLC data: no residents";
    if (!peek.Get(pool + l.pool_heap, heap) || !peek.InHeap(heap, l.heap_head + l.heap_child_count + 8))
        return "TLC data: the residents have no heap";
    heap += l.heap_head;
    return nullptr;
}

const char* Children(const DataLayout& l, Peek& peek, std::uint64_t heap, std::size_t most, std::uint64_t room, std::vector<std::uint64_t>& out) {
    std::uint64_t kind = 0;
    std::array<std::uint64_t, 2> head{}; // the last, the first
    std::array<std::uint32_t, 2> count{}; // how many, and where the link is in each
    if (!peek.Get(heap, kind) || !peek.Class(kind, l.heap_class) || !peek.Get(heap + l.heap_children, head) ||
        !peek.Get(heap + l.heap_child_count, count))
        return "TLC data: a heap is of another class";
    if (count[0] > most || count[1] != l.child_link)
        return "TLC data: a heap has no list";
    const auto list = heap + l.heap_children;
    std::uint64_t link = head[1], before = list;
    for (std::uint32_t i = 0; i < count[0]; ++i) {
        const auto child = link - l.child_link;
        std::array<std::uint64_t, 2> row{}, next{};
        if (link < l.child_link || !peek.InHeap(child, room) || !peek.Get(child, row) || !peek.Class(row[0], l.child_class) ||
            row[l.child_parent / 8] != heap || !peek.Get(link, next) || next[0] != before)
            return "TLC data: the list of a heap is broken";
        out.push_back(child);
        before = link, link = next[1];
    }
    return link == list && head[0] == before ? nullptr : "TLC data: the list of a heap has no end";
}

namespace {

// Every resident of the running game.
const char* Nodes(const DataLayout& l, Peek& peek, std::vector<std::uint64_t>& out) {
    std::uint64_t heap = 0;
    if (const auto* why = PeopleHeap(l, peek, heap))
        return why;
    if (const auto* why = Children(l, peek, heap, MostResidents + 1, l.child_node + 0x100, out))
        return why;
    for (auto& child : out)
        child += l.child_node;
    return out.empty() ? "TLC data: the residents have no list" : nullptr;
}

std::optional<Talk> TalkOf(const DataLayout& l, Peek& peek, std::uint64_t node) {
    std::uint64_t kind = 0, owner = 0;
    std::array<std::uint8_t, 0x80> row;
    if (!peek.InHeap(node + l.talk, l.trouble - l.talk + row.size()) || !peek.Get(node + l.talk, owner) || !peek.Class(owner, l.talk_class) ||
        !peek.Get(node + l.trouble, row))
        return std::nullopt;
    kind = Word<std::uint64_t>(row.data());
    if (!peek.Class(kind, l.trouble_class))
        return std::nullopt;
    return Talk{Word<std::uint32_t>(row.data() + l.trouble_id), Word<std::uint64_t>(row.data() + l.trouble_end)};
}

// The signs among the effects played on a resident, by the names the game gives them. That "Talk" is the drawing
// "Invitation" is deduced: three names, three drawings, the two others alike.
std::optional<HeadSign> SignOf(const DataLayout& l, Peek& peek, std::uint64_t node) {
    const auto user = node + l.effects, list = user + l.effects_list;
    std::uint64_t kind = 0, link = 0;
    std::uint32_t count = 0;
    if (!peek.InHeap(user, l.effects_count + 8) || !peek.Get(user, kind) || !peek.Class(kind, l.effects_class) || !peek.Get(list, link) ||
        !peek.Get(user + l.effects_count, count) || count > 32)
        return std::nullopt;
    auto found = HeadSign::None;
    for (std::uint32_t i = 0; i < count; ++i) {
        std::uint64_t row = 0, text = 0;
        std::array<char, 20> name{};
        if (link < l.effect_before || !peek.InHeap(link, l.effect_row + 8) || !peek.Get(link - l.effect_before, kind) ||
            !peek.Class(kind, l.effect_class) || !peek.Get(link + l.effect_row, row) || !peek.InHeap(row, 8, 4) || !peek.Get(row, text) ||
            !peek.InHeap(text, name.size(), 1) || !peek.Get(text, name))
            return std::nullopt;
        const std::string_view s{name.data(), std::size_t(std::ranges::find(name, '\0') - name.begin())};
        if (s == "BVIconAIMiniGame")
            found = HeadSign::MiniGame;
        else if (s == "BVIconAccident")
            found = HeadSign::Accident;
        else if (s == "BVIconTalk")
            found = HeadSign::Invitation;
        if (!peek.Get(link, link))
            return std::nullopt;
    }
    return link == list ? std::optional{found} : std::nullopt;
}

std::optional<std::int32_t> Percent(std::int32_t v) { return v >= 0 && v <= 100 ? std::optional{v} : std::nullopt; }

std::optional<std::int32_t> FullOf(const DataLayout& l, Peek& peek, std::uint64_t node) {
    std::array<std::uint8_t, 0x10> row;
    if (node < l.full_before || !peek.InHeap(node - l.full_before, row.size()) || !peek.Get(node - l.full_before, row) ||
        !peek.Class(Word<std::uint64_t>(row.data()), l.full_class))
        return std::nullopt;
    return Percent(Word<std::int32_t>(row.data() + l.full_value));
}

} // namespace

std::optional<Editing> ReadEditor(const DataLayout& l, const Memory& memory) {
    Peek peek{memory};
    std::uint64_t at = 0, before = 0, after = 0;
    if (!memory.read || memory.main_size < l.editor + 8 || !peek.Get(memory.main + l.editor, at))
        return std::nullopt;
    if (at == 0)
        return Editing{};
    Editing out{true, {}};
    if (at < l.editor_before || !peek.InHeap(at - l.editor_before, l.editor_before + l.editor_after + 8) || !peek.Get(at - l.editor_before, before) ||
        !peek.Class(before, l.editor_before_class) || !peek.Get(at + l.editor_after, after) || !peek.Class(after, l.editor_after_class) ||
        !peek.Get(at + l.editor_face, out.face))
        return std::nullopt;
    return out;
}

// The money the game spends: the store has it only from the last save on (docs/MEMORY_MAP.md).
static std::optional<std::uint32_t> MoneyOf(const DataLayout& l, Peek& peek) {
    std::uint64_t holder = 0, object = 0, word = 0;
    std::uint32_t twice[2]{};
    if (!peek.Get(peek.m.main + l.money, holder) || !peek.InHeap(holder, l.money_holder + 8) || !peek.Get(holder + l.money_holder, holder) ||
        !peek.InHeap(holder, l.money_object + 8) || !peek.Get(holder + l.money_object, object) || !peek.InHeap(object, l.money_value + 8) ||
        !peek.Get(object, word) || !peek.Class(word, l.money_class) || !peek.Bytes(object + l.money_value, twice, sizeof twice) || twice[0] != twice[1])
        return std::nullopt;
    return twice[0];
}

DataReading ReadData(const DataLayout& l, const Layout& places, const Memory& memory, Store& store, std::span<const Who> people,
                     const Ask& ask) {
    DataReading out;
    out.people.resize(people.size());
    Peek peek{memory};

    std::vector<std::uint64_t> nodes;
    out.why_people = Nodes(l, peek, nodes);
    if (!out.why_people) {
        std::vector<Tag> tags;
        std::vector<std::uint64_t> named;
        for (const auto node : nodes) {
            std::uint64_t kind = 0;
            Tag tag;
            if (!peek.Get(node, kind) || !peek.Class(kind, places.node_class) || ReadTag(places, peek, node, tag)) {
                out.why_people = "TLC data: a resident is not one";
                continue;
            }
            tags.push_back(std::move(tag)), named.push_back(node);
        }
        const auto who = Match(people, tags);
        for (std::size_t i = 0; i < who.size(); ++i) {
            if (who[i] < 0) {
                out.why_people = who[i] == -1 ? "TLC data: a name is nobody's in the save" : "TLC data: two residents cannot be told apart";
                continue;
            }
            const auto k = std::size_t(who[i]);
            if (people[k].slot != tags[i].number)
                out.odd += " " + std::to_string(tags[i].number) + "/" + std::to_string(people[k].slot);
            ++out.known;
            out.people[k].talk.person = TalkOf(l, peek, named[i]);
            out.people[k].full.person = FullOf(l, peek, named[i]);
            out.people[k].sign = SignOf(l, peek, named[i]);
            if (!out.people[k].talk.person || !out.people[k].full.person)
                out.why_people = "TLC data: what a resident has to say is not there";
        }
    }

    // The store is the one of this save when the same people live in the same places.
    out.why_store = store.Open(l, peek);
    const auto names = out.why_store ? std::nullopt : store.Names(peek, "Mii.Name.Name");
    if (!out.why_store && !names)
        out.why_store = "TLC data: the store has no names";
    if (names) {
        bool same = std::ranges::count_if(*names, [](const auto& n) { return !n.empty(); }) == std::ptrdiff_t(people.size());
        for (const auto& w : people)
            same &= w.slot < names->size() && (*names)[w.slot] == w.name;
        if (!same)
            out.why_store = "TLC data: the store has other residents";
    }
    if (!out.why_store) {
        out.money = MoneyOf(l, peek); // once the game has loaded this save
        const auto count = names->size();
        const auto id = store.Array(peek, Murmur3("Mii.Trouble.Info.Id"), FieldType::UIntArray, count);
        const auto end = store.Array(peek, Murmur3("Mii.Trouble.Info.EndGameTime"), FieldType::UInt64Array, count);
        const auto full = store.Array(peek, Murmur3("Mii.MiiMisc.EatInfo.EatFullness"), FieldType::IntArray, count);
        const auto saved_money = store.Scalar(peek, "Player.Money", FieldType::UInt);
        if (!id || !end || !full || !saved_money)
            out.why_store = "TLC data: a field is not in the store";
        for (std::size_t i = 0; i < people.size(); ++i) {
            const auto slot = people[i].slot;
            if (id && end)
                out.people[i].talk.store = Talk{Word<std::uint32_t>(id->data() + slot * 4), Word<std::uint64_t>(end->data() + slot * 8)};
            if (full)
                out.people[i].full.store = Percent(Word<std::int32_t>(full->data() + slot * 4));
        }
        if (ask.player && !ask.things.empty() && FollowThings) {
            auto now = *ask.player;
            if (store.Things(peek, ask.things, now))
                out.player = std::move(now);
            else
                out.why_store = "TLC data: the things are not in the store";
        }
        if (const auto* saved = ask.meters)
            if (const auto now = store.Array(peek, Murmur3("Relation.Info.DirectionalInfo.Meter"), FieldType::IntArray, saved->size())) {
                out.ties = 0;
                for (std::size_t i = 0; i < saved->size(); ++i)
                    *out.ties += Word<std::uint32_t>(now->data() + i * 4) != (*saved)[i];
            }
    }
    out.reads = peek.reads, out.bytes = peek.bytes;
    return out;
}

// ---- From the readings to the island ----

namespace {
// Both started from the save: the one that is no more like it has moved on. The person first: the game's own.
// nullopt: what is shown stays. `told`: the person said what is shown, and only the person can say that it is over.
template <class T>
std::optional<T> Newest(const std::optional<T>& saved, const Sources<T>& now, bool& told) {
    const bool moved = now.store && now.store != saved;
    if (now.person && (now.person != saved || !moved)) {
        told = now.person != saved;
        return now.person;
    }
    if (moved)
        told = false;
    return moved || !told ? now.store : std::nullopt;
}
} // namespace

void Follow::Save(const Island& island, std::vector<std::uint8_t> player) {
    const auto old = std::exchange(all_, {});
    for (const auto& r : island.residents.value_or(std::vector<Resident>{})) {
        One one{r.slot, {}, {}, r.fullness, r.fullness};
        if (r.trouble)
            one.saved_talk = Talk{*r.trouble, r.trouble_end.value_or(0)};
        one.talk = one.saved_talk;
        if (const auto was = std::ranges::find(old, r.slot, &One::slot); was != old.end())
            one.sign = was->sign;
        all_.push_back(one);
    }
    if (!std::ranges::equal(old, all_, {}, &One::slot, &One::slot))
        before_.clear(); // else the next reading may say at once that the game is ahead of this save
    money_ = saved_money_ = island.money_raw;
    player_before_.clear();
    player_ = std::move(player);
    talk_moved_ = full_moved_ = {};
}

bool Follow::Take(const DataReading& reading, const std::function<bool(std::uint32_t)>& known) {
    if (reading.people.size() != all_.size())
        return false;
    bool changed = false;
    const auto set = [&](auto& to, const auto& v) {
        if (v && to != v)
            to = v, changed = true;
    };
    Moved talk, full;
    auto now = reading.people;
    for (std::size_t i = 0; i < all_.size(); ++i) {
        auto& one = all_[i];
        for (auto* t : {&now[i].talk.person, &now[i].talk.store}) {
            const bool right = *t && ((*t)->id == 0 || (one.saved_talk && (*t)->id == one.saved_talk->id) || (known && known((*t)->id)));
            if (!right)
                t->reset(); // not a trouble of the game
            else if ((*t)->id == 0)
                (*t)->end = one.saved_talk && one.saved_talk->id == 0 ? one.saved_talk->end : 0; // says nothing
        }
        talk.people += now[i].talk.person && now[i].talk.person != one.saved_talk;
        talk.store += now[i].talk.store && now[i].talk.store != one.saved_talk;
        full.people += now[i].full.person && now[i].full.person != one.saved_full;
        full.store += now[i].full.store && now[i].full.store != one.saved_full;
        if (i >= before_.size())
            continue;
        if (FollowTalk && before_[i].talk == now[i].talk)
            set(one.talk, Newest(one.saved_talk, now[i].talk, one.talk_told));
        if (FollowHunger && before_[i].full == now[i].full)
            set(one.full, Newest(one.saved_full, now[i].full, one.full_told));
        if (before_[i].sign == now[i].sign)
            if (const auto sign = now[i].sign.value_or(HeadSign::None); one.sign != sign) // not read: nothing is shown
                one.sign = sign, changed = true;
    }
    before_ = std::move(now);
    talk_moved_ = talk, full_moved_ = full;
    if (FollowMoney && reading.money == money_before_)
        set(money_, reading.money);
    money_before_ = reading.money;
    if (reading.player) {
        if (*reading.player == player_before_ && player_ != player_before_)
            player_ = player_before_, changed = true;
        player_before_ = *reading.player;
    }
    return changed;
}

void Follow::Apply(Island& island) const {
    island.money_raw = money_;
    if (!island.residents)
        return;
    for (auto& r : *island.residents) {
        const auto one = std::ranges::find(all_, r.slot, &One::slot);
        if (one == all_.end())
            continue;
        if (one->talk != one->saved_talk)
            r.trouble_targets.reset(); // of the old one
        if (one->talk)
            r.trouble = one->talk->id, r.trouble_end = one->talk->end;
        r.fullness = one->full;
        r.sign = one->sign;
    }
}

} // namespace tlc::live
