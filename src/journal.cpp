// SPDX-License-Identifier: GPL-3.0-or-later
#include "journal.h"

#include <algorithm>
#include <cstdio>
#include <fstream>
#include <set>
#include <string_view>

namespace tlc::journal {
namespace {

// The buildings the game has one of (RSDB/Actor).
constexpr std::array Facilities{
    Murmur3("FacilitySupermarket"),  Murmur3("FacilityClothShop"),        Murmur3("FacilityInteriorShop"), Murmur3("FacilityItemShop"),
    Murmur3("FacilityBuildingShop"), Murmur3("FacilityPawnShop"),         Murmur3("FacilityAtelier"),      Murmur3("FacilityMarket"),
    Murmur3("FacilityPhotoStudio"),  Murmur3("FacilityFamilyRestaurant"), Murmur3("FacilityFerrisWheel"),  Murmur3("FacilityTower"),
    Murmur3("FacilityFountain"),     Murmur3("FacilityPark"),
};

constexpr std::int32_t DaySeconds = 86400;
std::int32_t DayOf(std::int64_t utc, std::int32_t offset) {
    const auto t = utc + offset;
    return std::int32_t(t >= 0 ? t / DaySeconds : -((-t + DaySeconds - 1) / DaySeconds));
}

Id Digest(const std::uint8_t* p, std::size_t n) {
    Id h = 0xCBF29CE484222325ull;
    for (std::size_t i = 0; i < n; ++i)
        h = (h ^ p[i]) * 0x100000001B3ull;
    return h ? h : 1;
}

template <class T, class K>
const T* By(const std::vector<T>& of, K T::*key, K value) {
    const auto at = std::ranges::find(of, value, key);
    return at == of.end() ? nullptr : &*at;
}

using Pairs = std::map<std::pair<Id, Id>, const Tie*>;
std::pair<Id, Id> PairOf(const Tie& t) {
    return {std::min(t.a, t.b), std::max(t.a, t.b)};
}
Pairs PairsOf(const std::vector<Tie>& ties) {
    Pairs out;
    for (const auto& t : ties)
        out[PairOf(t)] = &t;
    return out;
}

std::optional<Kind> KindOf(Relation r) {
    switch (r) {
    case Relation::Friend: return Kind::Friends;
    case Relation::Lover: return Kind::Lovers;
    case Relation::Couple: return Kind::Married;
    case Relation::ExFriend: return Kind::ExFriends;
    case Relation::ExLover: return Kind::ExLovers;
    case Relation::Divorce: return Kind::Divorced;
    default: return std::nullopt; // to have met, or not any more: not an event
    }
}

bool Gave(const std::vector<std::uint8_t>& bits, std::uint32_t n) {
    return n / 8 < bits.size() && (bits[n / 8] >> (n % 8) & 1) != 0;
}

} // namespace

std::optional<Facts> FactsFrom(const Island& island, const SaveContainer& player, const SaveContainer& mii) {
    const auto boot = player.UInt64("Player.FirstBootTime"), play = player.UInt64("Player.PlayTime");
    const auto clock = player.Blob("Player.LastClockSnapshot"); // as shop_stock.cpp
    if (!island.residents || !boot || *boot == 0 || !play || !clock || clock->size() != 208)
        return std::nullopt;
    const auto word = [&](std::size_t at, int bytes) {
        std::uint64_t v = 0;
        for (int i = 0; i < bytes; ++i)
            v |= std::uint64_t((*clock)[at + std::size_t(i)]) << (8 * i);
        return v;
    };
    Facts out;
    out.island = *boot, out.play = *play;
    out.time = out.fed = std::int64_t(word(0x40, 8));
    out.offset = std::int32_t(std::uint32_t(word(0x74, 4)));
    if (out.time <= 0 || out.time >= INT64_C(1) << 36 || out.offset < -14 * 3600 || out.offset > 14 * 3600)
        return std::nullopt;
    out.lines = player.Int64("MiiHistory.NextId").value_or(-1);

    const auto entered = mii.Words64("Mii.MiiMisc.EntryInfo.NewEntryGameTime");
    const auto house = mii.Words("Mii.Location.HouseMapId");
    std::map<std::uint32_t, Id> ids;
    for (const auto& r : *island.residents) {
        if (out.people.size() == MostPeople)
            break;
        Person p;
        p.slot = r.slot, p.name = r.name, p.feminine = r.feminine;
        if (entered && r.slot < entered->size()) {
            p.entered = (*entered)[r.slot];
            if (p.entered == 0)
                continue; // being made: not here yet
        }
        // Two residents are not made in the same second. Without that field: the Mii's own number, else the name.
        p.id = p.entered     ? Id(p.entered)
               : r.char_info ? Digest(r.char_info->data(), 16)
                             : Digest(reinterpret_cast<const std::uint8_t*>(r.name.data()), r.name.size()) ^ r.slot;
        if (By(out.people, &Person::id, p.id))
            return std::nullopt; // they cannot be told apart
        p.level = r.satisfaction_level;
        if (house && r.slot < house->size() && std::int32_t((*house)[r.slot]) >= 0)
            p.house = std::int32_t((*house)[r.slot]);
        p.door = r.house;
        if (r.given_food) {
            auto& bits = p.given.emplace((r.given_food->size() + 7) / 8);
            for (std::size_t i = 0; i < r.given_food->size(); ++i)
                if ((*r.given_food)[i])
                    bits[i / 8] |= std::uint8_t(1 << (i % 8));
        }
        p.tastes = {r.food.ultra_best.value_or(0), r.food.best.value_or(0), r.food.worst.value_or(0), r.food.ultra_worst.value_or(0)};
        ids.emplace(r.slot, p.id);
        out.people.push_back(std::move(p));
    }
    std::map<std::pair<std::uint32_t, std::uint32_t>, const Bond*> bonds;
    bool tied = true;
    for (const auto& r : *island.residents) {
        const auto me = ids.find(r.slot);
        if (me == ids.end())
            continue;
        tied &= r.bonds.has_value();
        if (!r.bonds)
            continue;
        for (const auto& b : *r.bonds) {
            bonds[{r.slot, b.slot}] = &b;
            if (const auto to = ids.find(b.slot); to != ids.end() && b.kin == Relation::Parent)
                std::ranges::find(out.people, me->second, &Person::id)->parents.push_back(to->second);
        }
    }

    const auto a = mii.Words("Relation.Info.RelationId.Id_a"), b = mii.Words("Relation.Info.RelationId.Id_b");
    const auto set = mii.Words64("Relation.Info.TypeSetTime");
    if (tied && a && b && a->size() == b->size()) {
        auto& ties = out.ties.emplace();
        std::set<std::pair<Id, Id>> seen;
        for (std::size_t i = 0; i < a->size(); ++i) {
            const auto from = ids.find((*a)[i]), to = ids.find((*b)[i]);
            if (from == ids.end() || to == ids.end() || from == to)
                continue;
            const auto there = bonds.find({from->first, to->first}), back = bonds.find({to->first, from->first});
            const bool both = there != bonds.end() && back != bonds.end();
            Tie t{from->second, to->second};
            if (both && there->second->social == back->second->social)
                t.social = there->second->social;
            t.fight = both && there->second->fighting.value_or(false);
            t.set = set && i < set->size() ? (*set)[i] : 0;
            if (seen.insert(PairOf(t)).second)
                ties.push_back(t);
        }
    }

    const auto keys = player.Words("Player.BuildingInfo2.KeyHash"), state = player.Words("Player.BuildingInfo2.State");
    if (island.placed && keys && state && keys->size() == state->size()) {
        auto& buildings = out.buildings.emplace();
        for (const auto actor : Facilities) {
            const auto at = std::ranges::find(*keys, actor);
            if (at == keys->end())
                continue;
            const auto s = (*state)[std::size_t(at - keys->begin())];
            Building of{actor, s == Murmur3("Lock") || s == Murmur3("New") || s == Murmur3("Arrived"), std::nullopt};
            if (const auto there = std::ranges::find(*island.placed, actor, &PlacedObject::actor); there != island.placed->end())
                of.cell = there->cell;
            buildings.push_back(of);
        }
    }
    return out;
}

const Known* Journal::Find(Id id) const {
    return By(names, &Known::id, id);
}
std::uint32_t Journal::Newest() const {
    std::uint32_t n = 0;
    for (const auto& e : events)
        n = std::max(n, e.number);
    return n;
}

Verdict Judge(const Facts& before, const Facts& now) {
    if (now.play < before.play || (before.lines >= 0 && now.lines >= 0 && now.lines < before.lines))
        return Verdict::Older;
    // What the save itself dates from before the last one, and that one did not have: another story of the same game.
    std::size_t stay = 0;
    for (const auto& p : now.people) {
        if (By(before.people, &Person::id, p.id))
            ++stay;
        else if (p.entered != 0 && std::int64_t(p.entered) <= before.time)
            return Verdict::Branch;
    }
    if (stay == 0 && before.people.size() > 1)
        return Verdict::Branch;
    if (before.ties && now.ties) {
        const auto was = PairsOf(*before.ties);
        for (const auto& t : *now.ties) {
            const auto at = was.find(PairOf(t));
            if (at == was.end() || t.set == 0 || at->second->set == 0)
                continue;
            if (t.set < at->second->set ||
                (t.social != at->second->social && KindOf(t.social) && std::int64_t(t.set) <= before.time))
                return Verdict::Branch;
        }
    }
    return Verdict::Next;
}

namespace {

std::vector<Event> Compare(const Facts& before, const Facts& now, const Foods* foods) {
    std::vector<Event> out;
    const auto add = [&](Kind kind, std::vector<Id> who, std::uint64_t own = 0, std::uint32_t thing = 0) -> Event& {
        Event e;
        e.kind = kind, e.who = std::move(who), e.thing = thing, e.play = now.play;
        if (e.who.size() > MostWho)
            e.who.resize(MostWho);
        const auto t = std::int64_t(own);
        const bool exact = own != 0 && t > before.time && t <= now.time;
        e.at = exact ? t : now.time;
        e.day = DayOf(e.at, now.offset);
        e.since = exact ? e.day : std::min(e.day, DayOf(before.time, now.offset));
        out.push_back(std::move(e));
        return out.back();
    };
    const auto old = [&](Id id) { return By(before.people, &Person::id, id); };
    const auto here = [&](Id id) { return By(now.people, &Person::id, id); };

    for (const auto& p : before.people)
        if (!here(p.id))
            add(Kind::Left, {p.id});
    for (const auto& p : now.people)
        if (!old(p.id)) {
            std::vector<Id> who{p.id};
            for (std::size_t i = 0; i < p.parents.size() && i < 2; ++i)
                who.push_back(p.parents[i]);
            add(Kind::Arrived, std::move(who), p.entered);
        }

    if (before.ties && now.ties) {
        const auto was = PairsOf(*before.ties);
        for (const auto& t : *now.ties) {
            const auto at = was.find(PairOf(t));
            const bool known = at != was.end();
            // With someone who has just come: only what was tied after they came, not what the player said of them.
            const bool later = t.set > std::max(here(t.a)->entered, here(t.b)->entered) && std::int64_t(t.set) > before.time;
            if (const auto kind = KindOf(t.social); kind && (known ? at->second->social != t.social : later))
                add(*kind, {t.a, t.b}, t.set);
            if (t.fight && known && !at->second->fight)
                add(Kind::Fight, {t.a, t.b});
        }
    }

    // A house of another number, at another place: they went there. Those who live in it now live together.
    std::set<std::int32_t> full;
    for (const auto& p : now.people) {
        const auto* was = old(p.id);
        if (!was || !was->house || !p.house || !was->door || !p.door || *was->house == *p.house || full.contains(*p.house) ||
            (was->door->x == p.door->x && was->door->y == p.door->y))
            continue;
        std::vector<Id> who{p.id};
        for (const auto& q : now.people)
            if (q.id != p.id && q.house == p.house)
                who.push_back(q.id);
        full.insert(*p.house);
        const auto kind = who.size() > 1 ? Kind::Together : Kind::Moved;
        add(kind, std::move(who));
    }

    for (const auto& p : now.people)
        if (const auto* was = old(p.id); was && was->level && p.level && *was->level >= 0 && *p.level > *was->level)
            add(Kind::Level, {p.id}, 0, std::uint32_t(*p.level));

    if (before.buildings && now.buildings)
        for (const auto& b : *now.buildings)
            if (const auto* was = By(*before.buildings, &Building::actor, b.actor); was && was->locked && !was->cell && b.cell)
                add(Kind::Building, {}, 0, b.actor);

    for (const auto& p : now.people) {
        const auto* was = old(p.id);
        if (!foods || !p.given || (was && !was->given))
            continue;
        for (std::size_t i = 0; i < p.tastes.size(); ++i) {
            const auto food = p.tastes[i] ? foods->find(p.tastes[i]) : foods->end();
            if (food == foods->end() || !Gave(*p.given, food->second) || (was && Gave(*was->given, food->second)))
                continue;
            auto& e = add(Kind::Food, {p.id}, 0, p.tastes[i]);
            e.taste = std::uint8_t(i);
            e.since = std::min(e.since, DayOf(before.fed, now.offset));
        }
    }
    std::ranges::stable_sort(out, {}, &Event::at);
    return out;
}

} // namespace

Verdict Take(Journal& j, const Facts& now, const Foods* foods) {
    const auto verdict = j.last ? Judge(*j.last, now) : Verdict::First;
    Facts next = now;
    if (verdict == Verdict::Next) {
        for (auto& e : Compare(*j.last, now, foods)) {
            if (e.kind == Kind::Level) // one line a day for each, with the last level
                std::erase_if(j.events, [&](const Event& o) { return o.kind == e.kind && o.who == e.who && o.day == e.day && o.since == e.since; });
            e.number = j.next++;
            j.events.push_back(std::move(e));
        }
        if (!foods) { // what was given stays as it was: the next comparison sees it
            next.fed = j.last->fed;
            for (auto& p : next.people) {
                const auto* was = By(j.last->people, &Person::id, p.id);
                if (p.given)
                    p.given = was ? was->given : std::optional{std::vector<std::uint8_t>{}};
            }
        }
    } else if (verdict == Verdict::Older) {
        std::erase_if(j.events, [&](const Event& e) { return e.play > now.play; });
    }
    std::ranges::stable_sort(j.events, {}, &Event::at);
    if (j.events.size() > MostEvents)
        j.events.erase(j.events.begin(), j.events.end() - std::ptrdiff_t(MostEvents));
    for (const auto& p : next.people) {
        const auto at = std::ranges::find(j.names, p.id, &Known::id);
        (at == j.names.end() ? j.names.emplace_back() : *at) = {p.id, p.name, p.feminine};
    }
    std::erase_if(j.names, [&](const Known& k) {
        return !By(next.people, &Person::id, k.id) &&
               std::ranges::none_of(j.events, [&](const Event& e) { return std::ranges::find(e.who, k.id) != e.who.end(); });
    });
    j.last = std::move(next);
    return verdict;
}

// ---- The file -------------------------------------------------------------------------------------
namespace {

constexpr std::uint32_t Magic = 0x4A434C54, Version = 1; // "TLCJ"
constexpr std::int32_t None = INT32_MIN;

struct Out {
    std::vector<std::uint8_t> bytes;
    template <class T>
    void Put(T v) {
        for (std::size_t i = 0; i < sizeof(T); ++i)
            bytes.push_back(std::uint8_t(std::uint64_t(v) >> (8 * i)));
    }
    void Bytes(const void* p, std::size_t n) {
        n = std::min<std::size_t>(n, 255);
        Put(std::uint8_t(n));
        const auto* b = static_cast<const std::uint8_t*>(p);
        bytes.insert(bytes.end(), b, b + n);
    }
};
struct In {
    const std::vector<std::uint8_t>& bytes;
    std::size_t at = 0, end = 0;
    bool ok = true;
    template <class T>
    T Get() {
        if (end - at < sizeof(T)) {
            ok = false, at = end;
            return T{};
        }
        std::uint64_t v = 0;
        for (std::size_t i = 0; i < sizeof(T); ++i)
            v |= std::uint64_t(bytes[at++]) << (8 * i);
        return T(v);
    }
    template <class T>
    T Bytes() {
        const std::size_t n = Get<std::uint8_t>();
        if (end - at < n) {
            ok = false;
            return T{};
        }
        T out(bytes.begin() + std::ptrdiff_t(at), bytes.begin() + std::ptrdiff_t(at + n));
        at += n;
        return out;
    }
    std::size_t Count(std::size_t most) {
        const std::size_t n = Get<std::uint16_t>();
        ok &= n <= most;
        return ok ? n : 0;
    }
};
std::uint32_t Sum(const std::vector<std::uint8_t>& b, std::size_t n) {
    return Murmur3(std::string_view{reinterpret_cast<const char*>(b.data()), n});
}

} // namespace

std::vector<std::uint8_t> Write(const Journal& j) {
    if (!j.last)
        return {};
    const auto& f = *j.last;
    Out o;
    o.Put(Magic), o.Put(Version), o.Put(f.island), o.Put(f.play), o.Put(f.time), o.Put(f.offset), o.Put(f.lines), o.Put(f.fed);
    o.Put(j.next), o.Put(j.opened);
    o.Put(std::uint16_t(f.people.size()));
    for (const auto& p : f.people) {
        o.Put(p.id), o.Put(p.slot), o.Put(p.entered);
        o.Put(p.level.value_or(None)), o.Put(p.house.value_or(None));
        o.Put(p.door ? p.door->x : None), o.Put(p.door ? p.door->y : None);
        o.Put(std::uint8_t(p.given.has_value()));
        if (p.given)
            o.Bytes(p.given->data(), p.given->size());
    }
    o.Put(std::uint8_t(f.ties.has_value()));
    if (f.ties) {
        const auto place = [&](Id id) { return std::uint8_t(std::ranges::find(f.people, id, &Person::id) - f.people.begin()); };
        o.Put(std::uint16_t(f.ties->size()));
        for (const auto& t : *f.ties)
            o.Put(place(t.a)), o.Put(place(t.b)), o.Put(std::uint8_t(t.social)), o.Put(std::uint8_t(t.fight)), o.Put(t.set);
    }
    o.Put(std::uint8_t(f.buildings.has_value()));
    if (f.buildings) {
        o.Put(std::uint16_t(f.buildings->size()));
        for (const auto& b : *f.buildings)
            o.Put(b.actor), o.Put(std::uint8_t(b.locked)), o.Put(b.cell ? b.cell->x : None), o.Put(b.cell ? b.cell->y : None);
    }
    o.Put(std::uint16_t(j.names.size()));
    for (const auto& k : j.names)
        o.Put(k.id), o.Put(std::uint8_t(k.feminine)), o.Bytes(k.name.data(), k.name.size());
    o.Put(std::uint16_t(j.events.size()));
    for (const auto& e : j.events) {
        o.Put(e.number), o.Put(std::uint8_t(e.kind)), o.Put(e.taste), o.Put(e.thing);
        o.Put(e.at), o.Put(e.day), o.Put(e.since), o.Put(e.play);
        o.Put(std::uint8_t(e.who.size()));
        for (const auto id : e.who)
            o.Put(id);
    }
    o.Put(Sum(o.bytes, o.bytes.size()));
    return std::move(o.bytes);
}

std::optional<Journal> Read(const std::vector<std::uint8_t>& bytes, std::uint64_t island) {
    if (bytes.size() < 12 || bytes.size() > MostFile)
        return std::nullopt;
    In sum{bytes, bytes.size() - 4, bytes.size()}, in{bytes, 0, bytes.size() - 4};
    if (sum.Get<std::uint32_t>() != Sum(bytes, in.end) || in.Get<std::uint32_t>() != Magic || in.Get<std::uint32_t>() != Version)
        return std::nullopt;
    Journal j;
    auto& f = j.last.emplace();
    f.island = in.Get<std::uint64_t>(), f.play = in.Get<std::uint64_t>(), f.time = in.Get<std::int64_t>();
    f.offset = in.Get<std::int32_t>(), f.lines = in.Get<std::int64_t>(), f.fed = in.Get<std::int64_t>();
    j.next = in.Get<std::uint32_t>(), j.opened = in.Get<std::uint32_t>();
    if (f.island != island)
        return std::nullopt;
    const auto number = [&]() -> std::optional<std::int32_t> {
        const auto v = in.Get<std::int32_t>();
        return v == None ? std::nullopt : std::optional{v};
    };
    const auto cell = [&]() -> std::optional<Position> {
        const auto x = number(), y = number();
        return x && y ? std::optional{Position{*x, *y}} : std::nullopt;
    };
    for (std::size_t i = 0, n = in.Count(MostPeople); in.ok && i < n; ++i) {
        Person p;
        p.id = in.Get<Id>(), p.slot = in.Get<std::uint32_t>(), p.entered = in.Get<std::uint64_t>();
        p.level = number(), p.house = number(), p.door = cell();
        if (in.Get<std::uint8_t>())
            p.given = in.Bytes<std::vector<std::uint8_t>>();
        f.people.push_back(std::move(p));
    }
    if (in.Get<std::uint8_t>()) {
        f.ties.emplace();
        for (std::size_t i = 0, n = in.Count(MostPeople * MostPeople); in.ok && i < n; ++i) {
            const auto a = in.Get<std::uint8_t>(), b = in.Get<std::uint8_t>();
            const auto social = in.Get<std::uint8_t>(), fight = in.Get<std::uint8_t>();
            const auto set = in.Get<std::uint64_t>();
            if (a >= f.people.size() || b >= f.people.size() || social > std::uint8_t(Relation::Relative))
                return std::nullopt;
            f.ties->push_back({f.people[a].id, f.people[b].id, Relation(social), fight != 0, set});
        }
    }
    if (in.Get<std::uint8_t>()) {
        f.buildings.emplace();
        for (std::size_t i = 0, n = in.Count(Facilities.size()); in.ok && i < n; ++i) {
            Building b;
            b.actor = in.Get<std::uint32_t>(), b.locked = in.Get<std::uint8_t>() != 0, b.cell = cell();
            f.buildings->push_back(b);
        }
    }
    for (std::size_t i = 0, n = in.Count(MostPeople + MostEvents * MostWho); in.ok && i < n; ++i) {
        Known k;
        k.id = in.Get<Id>(), k.feminine = in.Get<std::uint8_t>() != 0, k.name = in.Bytes<std::string>();
        j.names.push_back(std::move(k));
    }
    for (std::size_t i = 0, n = in.Count(MostEvents); in.ok && i < n; ++i) {
        Event e;
        e.number = in.Get<std::uint32_t>();
        const auto kind = in.Get<std::uint8_t>();
        e.taste = in.Get<std::uint8_t>(), e.thing = in.Get<std::uint32_t>(), e.at = in.Get<std::int64_t>();
        e.day = in.Get<std::int32_t>(), e.since = in.Get<std::int32_t>(), e.play = in.Get<std::uint64_t>();
        const auto who = in.Get<std::uint8_t>();
        if (kind >= std::uint8_t(Kind::Count) || e.taste > std::uint8_t(Taste::UltraWorst) || who > MostWho)
            return std::nullopt;
        e.kind = Kind(kind);
        for (std::size_t k = 0; k < who; ++k)
            e.who.push_back(in.Get<Id>());
        j.events.push_back(std::move(e));
    }
    if (!in.ok || in.at != in.end)
        return std::nullopt;
    for (auto& p : f.people) // kept once, with the names
        if (const auto* k = j.Find(p.id))
            p.name = k->name, p.feminine = k->feminine;
    return j;
}

std::filesystem::path FileOf(const std::filesystem::path& folder, std::uint64_t island) {
    char name[48];
    std::snprintf(name, sizeof name, "journal_%016llx.bin", static_cast<unsigned long long>(island));
    return folder / name;
}

std::optional<Journal> Load(const std::filesystem::path& folder, std::uint64_t island) {
    if (folder.empty())
        return std::nullopt;
    std::ifstream in{FileOf(folder, island), std::ios::binary};
    std::vector<std::uint8_t> bytes;
    std::array<char, 4096> part;
    while (in && bytes.size() <= MostFile) {
        in.read(part.data(), std::streamsize(part.size()));
        bytes.insert(bytes.end(), part.begin(), part.begin() + in.gcount());
    }
    return Read(bytes, island);
}

bool Store(const std::filesystem::path& folder, const Journal& j) {
    const auto bytes = Write(j);
    if (folder.empty() || bytes.empty() || bytes.size() > MostFile)
        return false;
    const auto file = FileOf(folder, j.last->island);
    auto partial = file;
    partial += ".tmp"; // renamed once complete, as the portraits
    std::error_code error;
    {
        std::ofstream out{partial, std::ios::binary | std::ios::trunc};
        out.write(reinterpret_cast<const char*>(bytes.data()), std::streamsize(bytes.size()));
        out.close();
        if (!out) {
            std::filesystem::remove(partial, error);
            return false;
        }
    }
    std::filesystem::rename(partial, file, error);
    return !error;
}

// Howard Hinnant's civil_from_days, a published formula.
Date DateOf(std::int32_t day) {
    const std::int64_t z = std::int64_t{day} + 719468, era = (z >= 0 ? z : z - 146096) / 146097;
    const auto doe = unsigned(z - era * 146097);
    const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
    const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
    const unsigned d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    return {int(std::int64_t(yoe) + era * 400 + (m <= 2)), int(m), int(d)};
}

} // namespace tlc::journal
