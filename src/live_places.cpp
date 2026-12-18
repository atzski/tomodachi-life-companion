// SPDX-License-Identifier: GPL-3.0-or-later
#include "live_places.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <utility>

namespace tlc::live {

const Layout* LayoutOf(std::span<const std::uint8_t> build_id) {
    return build_id.size() >= B39F.build.size() && std::equal(B39F.build.begin(), B39F.build.end(), build_id.begin()) ? &B39F : nullptr;
}

std::u16string Utf16(std::string_view utf8) {
    std::u16string out;
    for (std::size_t i = 0; i < utf8.size();) {
        const auto first = std::uint8_t(utf8[i++]);
        const int more = first < 0x80 ? 0 : first >= 0xC2 && first < 0xE0 ? 1 : (first & 0xF0) == 0xE0 ? 2 : first >= 0xF0 && first < 0xF5 ? 3 : -1;
        if (more < 0 || i + std::size_t(more) > utf8.size())
            return {};
        std::uint32_t c = more == 0 ? first : first & (0x3Fu >> more);
        for (int k = 0; k < more; ++k, ++i) {
            if ((std::uint8_t(utf8[i]) & 0xC0) != 0x80)
                return {};
            c = c << 6 | (std::uint8_t(utf8[i]) & 0x3F);
        }
        if (c > 0x10FFFF)
            return {};
        if (c >= 0x10000)
            out += char16_t(0xD800 + ((c - 0x10000) >> 10)), out += char16_t(0xDC00 + ((c - 0x10000) & 0x3FF));
        else
            out += char16_t(c);
    }
    return out;
}

namespace {

constexpr std::size_t NameUnits = 32; // of the buffer, its end included

} // namespace

const char* ReadTag(const Layout& l, Peek& peek, std::uint64_t node, Tag& tag) {
    std::uint64_t place = 0;
    if (!peek.InHeap(node, l.node_place + 8) || !peek.Get(node + l.node_place, place) || !peek.InHeap(place, l.place_number + 4) ||
        !peek.Get(place + l.place_number, tag.number))
        return "TLC live: a resident has no number";
    struct Text {
        std::uint64_t kind, text;
        std::uint32_t capacity;
        char16_t units[NameUnits];
    } name;
    static_assert(offsetof(Text, units) == 0x14);
    const auto at = node - l.name_before;
    if (node < l.name_before || !peek.InHeap(at, sizeof name) || !peek.Get(at, name))
        return "TLC live: a name is not in the heap";
    if (!peek.Class(name.kind, l.name_class) || name.text != at + offsetof(Text, units) || name.capacity != NameUnits)
        return "TLC live: a name is of another class";
    const auto end = std::find(name.units, name.units + NameUnits, u'\0');
    if (end == name.units || end == name.units + NameUnits)
        return "TLC live: a name is empty or has no end";
    tag.name.assign(name.units, end);
    return nullptr;
}

std::vector<int> Match(std::span<const Who> people, std::span<const Tag> tags) {
    std::vector<int> out(tags.size(), -1);
    for (std::size_t i = 0; i < tags.size(); ++i) {
        const auto& tag = tags[i];
        int found = -1, by_number = -1, alike = 0;
        for (std::size_t k = 0; k < people.size(); ++k)
            if (people[k].name == tag.name) {
                ++alike, found = int(k);
                if (people[k].slot == tag.number)
                    by_number = int(k);
            }
        if (alike > 1) // the number, if it is the one of somebody of that name
            found = by_number >= 0 ? by_number : -2;
        // More residents than the save has with that name, or two with one number: which is which is not known.
        const auto twins = std::ranges::count_if(tags, [&](const Tag& t) { return t.name == tag.name; });
        const auto same = std::ranges::count_if(tags, [&](const Tag& t) { return t.name == tag.name && t.number == tag.number; });
        out[i] = found >= 0 && (twins > alike || (alike > 1 && same > 1)) ? -2 : found;
    }
    return out;
}

namespace {

class Walk { // one reading
public:
    Walk(const Layout& l, const Memory& m, Reading& out) : l_{l}, m_{m}, out_{out}, peek_{m} {}
    ~Walk() { out_.reads = peek_.reads, out_.bytes = peek_.bytes; }

    template <class T>
    bool Get(std::uint64_t at, T& to) {
        return peek_.Get(at, to);
    }
    // A word of an object that was read whole.
    template <std::size_t N>
    static std::uint64_t Word(const std::array<std::uint8_t, N>& from, std::uint64_t at) {
        std::uint64_t v = 0;
        if (at + sizeof v <= N)
            std::memcpy(&v, from.data() + at, sizeof v);
        return v;
    }
    bool InHeap(std::uint64_t at, std::uint64_t size) const { return peek_.InHeap(at, size); }
    bool Class(std::uint64_t word, std::uint64_t offset) const { return peek_.Class(word, offset); }

    const char* All(std::span<const Who> people);

private:
    struct Found {
        Tag tag;
        bool named = false; // `tag` was read
        const char* bad = nullptr;
        Spot spot;
        float gap = 0; // Reading::gap
    };
    const char* One(std::uint64_t node, Found& f);

    const Layout& l_;
    const Memory& m_;
    Reading& out_;
    Peek peek_;
};

const char* Walk::One(std::uint64_t node, Found& f) {
    std::array<std::uint8_t, 0x100> head;
    if (!InHeap(node, head.size()) || !Get(node, head))
        return "TLC live: a resident is not in the heap";
    if (!Class(Word(head, 0), l_.node_class))
        return "TLC live: a resident is of another class";
    const auto place = Word(head, l_.node_place), matrix = Word(head, l_.node_matrix);
    if (const char* bad = ReadTag(l_, peek_, node, f.tag))
        return bad;
    f.named = true;

    std::array<std::uint8_t, 0x60> where;
    if (!InHeap(place, l_.place_number + 4) || !Get(place, where))
        return "TLC live: a place is not in the heap";
    if (Word(where, l_.place_head) != place + l_.place_class_at || !Class(Word(where, l_.place_class_at), l_.place_class))
        return "TLC live: a place is of another class";

    std::array<std::uint8_t, 0x110> rows;
    if (!InHeap(matrix, rows.size()) || !Get(matrix, rows))
        return "TLC live: a matrix is not in the heap";
    if (!Class(Word(rows, 0), l_.matrix_class))
        return "TLC live: a matrix is of another class";
    std::array<float, 12> r;
    std::array<float, 3> p;
    std::memcpy(r.data(), rows.data() + l_.matrix_rows, sizeof r);
    std::memcpy(p.data(), where.data() + l_.place_xyz, sizeof p);
    if (!std::ranges::all_of(r, [](float v) { return std::isfinite(v); }) || !std::ranges::all_of(p, [](float v) { return std::isfinite(v); }))
        return "TLC live: a place is not a number";
    // The two come one frame apart at most.
    if (const float gap = std::max({std::abs(r[3] - p[0]), std::abs(r[7] - p[1]), std::abs(r[11] - p[2])}); gap > 1) {
        f.gap = gap;
        return "TLC live: two places of a resident are apart";
    }
    // Standing up, and facing somewhere.
    const float facing = std::hypot(r[2], r[10]);
    if (std::abs(r[5] - 1) > 0.1f || std::abs(facing - 1) > 0.1f)
        return "TLC live: a resident does not stand";
    Spot s{Where::Outside, (r[3] - FirstX) / CellUnits + 0.5f, (r[11] - FirstZ - r[7]) / CellUnits + 0.5f, r[2] / facing, r[10] / facing};
    if (!(s.x >= 0 && s.x <= float(MapWidth) && s.y >= 0 && s.y <= float(MapHeight)) || std::abs(r[7]) > 10)
        return "TLC live: a resident is off the map";
    f.spot = s;
    return nullptr;
}

const char* Walk::All(std::span<const Who> people) {
    const auto& l = l_;
    if (!m_.read || m_.main_size < l.root + 8 || m_.heap >= m_.heap_end)
        return "TLC live: the memory cannot be read";
    std::uint64_t manager = 0, kind = 0;
    if (!Get(m_.main + l.root, manager) || !InHeap(manager, l.manager_list + 8))
        return "TLC live: no manager";
    if (!Get(manager, kind) || !Class(kind, l.manager_class))
        return "TLC live: the manager is of another class";
    std::uint64_t list = 0;
    std::array<std::uint64_t, 2> buffer{};
    if (!Get(manager + l.manager_list, list) || !InHeap(list, sizeof buffer) || !Get(list, buffer))
        return "TLC live: no list";
    std::array<std::uint8_t, (MostResidents + 1) * B39F.entry_size> entries;
    if (buffer[0] != l.list_capacity || !InHeap(buffer[1], entries.size()) || !Get(buffer[1], entries))
        return "TLC live: the list is not one";
    const char* why = nullptr;
    bool all_named = true; // else the one not known may be any of those who are missing
    std::vector<std::uint64_t> nodes;
    for (std::size_t i = 0;; ++i) {
        const auto at = i * l.entry_size;
        if (at + l.entry_size > entries.size())
            return "TLC live: the list has no end";
        if (!Class(Word(entries, at), l.entry_class))
            return "TLC live: an entry is of another class";
        const auto state = Word(entries, at + l.entry_state);
        if (Class(state, l.entry_empty))
            break;
        if (!Class(state, l.entry_set)) { // seen while the game changes scene: that one is not followed, the others are
            why = "TLC live: an entry is in another state", all_named = false;
            continue;
        }
        nodes.push_back(Word(entries, at + l.entry_node));
        if (std::find(nodes.begin(), nodes.end() - 1, nodes.back()) != nodes.end() - 1)
            return "TLC live: a resident is there twice";
    }
    // An empty list is not proof that everyone is indoors: what it holds when the game shows something else is not known.
    if (nodes.empty())
        return why ? why : "TLC live: the list is empty";

    std::vector<Found> found;
    std::vector<Tag> tags;
    for (const auto node : nodes) {
        Found f;
        f.bad = One(node, f);
        if (f.named)
            tags.push_back(f.tag), found.push_back(std::move(f));
        else
            why = f.bad, all_named = false;
    }
    const auto who = Match(people, tags);
    std::vector<bool> here(people.size());
    for (std::size_t i = 0; i < found.size(); ++i) {
        const auto& f = found[i];
        const auto numbered = std::ranges::find(people, f.tag.number, &Who::slot);
        const std::size_t expected = numbered == people.end() ? 0 : numbered->name.size();
        if (who[i] < 0 || people[std::size_t(who[i])].slot != f.tag.number) {
            std::size_t same = 0;
            while (same < expected && same < f.tag.name.size() && numbered->name[same] == f.tag.name[same])
                ++same;
            char text[112];
            std::snprintf(text, sizeof text, "TLC live: number %u, place %d, %zu letters for %zu, %zu alike", f.tag.number,
                          who[i] < 0 ? who[i] : int(people[std::size_t(who[i])].slot), f.tag.name.size(), expected, same);
            out_.odd += "; " + std::string(text + std::string_view{"TLC live: "}.size());
        }
        if (who[i] < 0) { // came after that save, or goes by a name the save does not have
            why = who[i] == -1 ? "TLC live: a name is nobody's in the save" : "TLC live: two residents cannot be told apart";
            all_named = false;
            continue;
        }
        here[std::size_t(who[i])] = true;
        if (f.bad) {
            why = f.bad;
            out_.apart += f.gap > 0, out_.gap = std::max(out_.gap, f.gap);
            continue;
        }
        out_.spots[std::size_t(who[i])] = f.spot;
        ++out_.outside;
    }
    for (std::size_t i = 0; all_named && i < people.size(); ++i)
        if (!here[i])
            out_.spots[i].where = Where::Indoors;
    return why;
}

} // namespace

Reading Read(const Layout& layout, const Memory& memory, std::span<const Who> people) {
    Reading out;
    out.spots.resize(people.size());
    out.why = Walk{layout, memory, out}.All(people);
    return out;
}

// ---- From the readings to the map ----

void Track::Take(std::span<const Who> people, const Reading& reading, std::int64_t at) {
    std::erase_if(all_, [&](const One& o) { return std::ranges::find(people, o.slot, &Who::slot) == people.end() || at - o.known > Forget; });
    for (std::size_t i = 0; i < people.size() && i < reading.spots.size(); ++i) {
        const auto& spot = reading.spots[i];
        auto one = std::ranges::find(all_, people[i].slot, &One::slot);
        if (spot.where == Where::Outside) {
            if (one == all_.end()) {
                all_.push_back({people[i].slot, {}, at});
                one = all_.end() - 1;
            }
            if (!one->seen.empty() && one->seen.back().at >= at)
                continue;
            if (const auto hole = one->seen.empty() ? 0 : at - one->seen.back().at; hole > Late - Beyond && hole <= Latest) {
                const float wanted = float(std::min(hole + Beyond, Latest));
                one->wanted = at < one->holed ? std::max(one->wanted, wanted) : wanted, one->holed = at + Calm;
            }
            one->seen.push_back({at, spot});
            one->known = at, one->indoors = 0;
        } else if (spot.where == Where::Indoors && one != all_.end() && ++one->indoors >= Gone) {
            all_.erase(one);
        }
    }
}

std::vector<std::uint32_t> Track::Outside(std::int64_t now) const {
    std::vector<std::uint32_t> out;
    for (const auto& o : all_)
        if (now - o.known <= Forget)
            out.push_back(o.slot);
    std::ranges::sort(out);
    return out;
}

void Track::Now(std::int64_t now, Gait gait, const std::function<bool(std::uint32_t slot)>& back, std::vector<Stroller>& out) {
    out.clear();
    for (auto& o : all_) {
        if (now - o.known > Forget)
            continue;
        const float drift = Drift * float(std::clamp<std::int64_t>(now - o.drawn.value_or(now), 0, Apart));
        o.late += std::clamp((now < o.holed ? o.wanted : float(Late)) - o.late, -drift, drift);
        o.drawn = now;
        const auto at = now - std::int64_t(o.late);
        while (o.seen.size() > 1 && o.seen[1].at <= at)
            o.seen.pop_front();
        const auto& a = o.seen.front();
        Stroller s{o.slot, a.spot.x, a.spot.y, Facing::Down, -1};
        const Spot* faces = &a.spot;
        float speed = 0;
        if (o.seen.size() > 1 && at >= a.at) {
            const auto& b = o.seen[1];
            const float far = std::hypot(b.spot.x - a.spot.x, b.spot.y - a.spot.y), seconds = float(b.at - a.at) / 1000;
            if (b.at - a.at <= Apart && far <= std::max(Step, Fast * seconds)) {
                const float done = float(at - a.at) / float(b.at - a.at);
                s.x += (b.spot.x - a.spot.x) * done, s.y += (b.spot.y - a.spot.y) * done;
                speed = far / seconds;
                faces = &b.spot;
            }
        }
        const float moved = o.shown ? std::hypot(s.x - o.shown->first, s.y - o.shown->second) : 0;
        o.shown = {s.x, s.y};
        if (speed > Still) {
            // The other axis only when it is clearly the one: no turning about on a diagonal.
            const bool was_side = o.facing == Facing::Left || o.facing == Facing::Right;
            const float dx = std::abs(faces->dx) * (was_side ? 1.2f : 1), dy = std::abs(faces->dy) * (was_side ? 1 : 1.2f);
            if (dx >= dy)
                o.facing = faces->dx > 0 ? Facing::Right : Facing::Left;
            else if (faces->dy > 0)
                o.facing = Facing::Down;
            else if (back && back(o.slot))
                o.facing = Facing::Up;
            else
                o.facing = faces->dx < 0 ? Facing::Left : Facing::Right;
            const bool side = o.facing == Facing::Left || o.facing == Facing::Right;
            if (moved <= Step)
                o.loops += moved / std::max(side ? gait.side : gait.down, 0.05f);
            o.loops -= std::floor(o.loops);
            s.facing = o.facing;
            s.step = int(o.loops * FigureSheet::Steps) % FigureSheet::Steps;
        } else {
            o.loops = 0;
        }
        out.push_back(s);
    }
    std::ranges::stable_sort(out, {}, &Stroller::y);
}

} // namespace tlc::live
