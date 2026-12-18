// SPDX-License-Identifier: GPL-3.0-or-later
#include "shop_choice.h"

#include <algorithm>
#include <bit>
#include <numeric>
#include <unordered_set>

namespace tlc::shop {
namespace {

std::uint64_t Coloured(std::uint32_t key, unsigned color) {
    return std::uint64_t(key) << 8 | (color & 255);
}
std::uint8_t CategoryOfPart(ClothPart p) { // the shop's: shop_stock.cpp, ClothTypes
    switch (p) {
    case ClothPart::Coordinate: return 0;
    case ClothPart::Tops: return 1;
    case ClothPart::Topslong: return 2;
    case ClothPart::BottomsA: return 3;
    case ClothPart::Headwear: return 4;
    case ClothPart::Accessory: return 5;
    case ClothPart::BottomsB: return 6;
    case ClothPart::Shoes: return 7;
    case ClothPart::All: return 8;
    }
    return 0;
}
// Tops, one-pieces and jumpsuits cover the same body: one takes the place of another (ours).
int PlaceOf(std::uint8_t category) {
    return category == 2 || category == 8 ? 1 : category;
}
// On a card at rest: the body, the legs, the hat, the shoes. Socks and accessories only when one is touched.
constexpr std::array<int, 4> AtRest{1, 3, 4, 7};

template <class T>
std::optional<std::vector<T>> Slice(const std::optional<std::vector<T>>& all, std::size_t row, std::size_t width, std::size_t rows) {
    if (!all || all->size() != width * rows || row >= rows)
        return std::nullopt;
    return std::vector<T>{all->begin() + std::ptrdiff_t(row * width), all->begin() + std::ptrdiff_t((row + 1) * width)};
}
int Rank(Mark m) {
    return m == Mark::Like ? 0 : m == Mark::Has ? 2 : m == Mark::Bad ? 3 : 1;
}

} // namespace

std::vector<PersonRaw> GatherPeople(const Island& island, const SaveContainer& mii, const SaveContainer& map) {
    std::vector<PersonRaw> out;
    if (!island.residents)
        return out;
    const auto clothes = mii.Words("Mii.Belongings.ClothOwnInfo"), outfits = mii.Words("Mii.Belongings.CoordinateOwnInfo");
    const auto homes = mii.Words("Mii.Location.HouseMapId"), bedrooms = mii.Words("Mii.Location.RoomIndex");
    const auto houses = map.Words("House.MapId"), styles = map.Words("House.RoomSettings.BaseStyleId");
    const auto home = [&](std::uint32_t slot) -> std::optional<std::uint32_t> {
        if (!homes || slot >= homes->size() || (*homes)[slot] == 0 || (*homes)[slot] == 0xFFFFFFFFu)
            return std::nullopt;
        return (*homes)[slot];
    };
    for (const auto& r : *island.residents) {
        if (out.size() >= MostPeople)
            break;
        PersonRaw p;
        p.slot = r.slot;
        p.name = r.name;
        p.fullness = r.fullness;
        p.food = r.food;
        p.given = r.given_food;
        p.outfit = r.outfit;
        p.personality = r.personality;
        p.clothes = Slice(clothes, r.slot, ClothSlots, MostPeople);
        p.outfits = Slice(outfits, r.slot, OutfitSlots, MostPeople);
        if (const auto id = home(r.slot)) {
            const bool shared = std::ranges::count_if(*island.residents, [&](const Resident& o) { return home(o.slot) == id; }) > 1;
            if (shared) { // which of its rooms is whose is not proven (docs/KNOWN_ISSUES.md): nothing is said
                out.push_back(std::move(p));
                continue;
            }
            p.facade = r.personality;
            // The bedrooms follow the living room in House.RoomSettings.
            const auto at = houses ? std::ranges::find(*houses, *id) : std::vector<std::uint32_t>::const_iterator{};
            if (houses && at != houses->end() && bedrooms && r.slot < bedrooms->size() && styles &&
                styles->size() == houses->size() * HouseRooms) {
                const auto room = std::int32_t((*bedrooms)[r.slot]);
                if (room >= 0 && std::size_t(room) + 1 < HouseRooms)
                    p.room = (*styles)[std::size_t(at - houses->begin()) * HouseRooms + std::size_t(room) + 1];
            }
        }
        out.push_back(std::move(p));
    }
    return out;
}

std::vector<Person> ReadPeople(const std::vector<PersonRaw>& raw, const SaveContainer& player, const Catalog& catalog) {
    const auto had = [&](InventoryShelf shelf) -> std::optional<std::unordered_set<std::uint64_t>> {
        const auto entries = ReadInventory(player, shelf);
        if (!entries)
            return std::nullopt;
        std::unordered_set<std::uint64_t> out;
        for (const auto& e : *entries)
            if (e.state == ItemState::Obtained)
                out.insert(Coloured(e.key, e.color));
        return out;
    };
    const auto clothes = had(InventoryShelf::Cloth), outfits = had(InventoryShelf::Coordinate);
    std::vector<Person> out;
    for (const auto& r : raw) {
        Person p;
        p.slot = r.slot;
        p.name = r.name;
        p.fullness = r.fullness;
        p.given = r.given;
        p.facade = r.facade;
        const auto taste = [&](std::uint32_t hash, std::vector<std::uint32_t>& list) {
            const auto* item = hash ? catalog.Find(Shelf::Food, hash) : nullptr;
            if (item && item->save_index && r.given && *item->save_index < r.given->size() && (*r.given)[*item->save_index] &&
                std::ranges::find(list, hash) == list.end())
                list.push_back(hash);
        };
        taste(r.food.ultra_best.value_or(0), p.liked);
        taste(r.food.best.value_or(0), p.liked);
        for (const auto hash : r.food.ranked.value_or(std::array<std::uint32_t, 3>{}))
            taste(hash, p.liked);
        taste(r.food.worst.value_or(0), p.hated);
        taste(r.food.ultra_worst.value_or(0), p.hated);
        std::erase_if(p.liked, [&](std::uint32_t hash) { return std::ranges::find(p.hated, hash) != p.hated.end(); }); // ranked and hated: no heart
        if (r.outfit) {
            p.outfit.emplace();
            for (const auto& g : *r.outfit) {
                const auto shelf = g.part == ClothPart::Coordinate ? Shelf::Coordinate : Shelf::Cloth;
                const auto type = TypeColorOf(g.key, r.personality);
                if (catalog.Find(shelf, g.key) && g.color && *g.color >= 0 && *g.color < 16)
                    p.outfit->push_back({shelf, g.key, type ? type->icon : std::uint8_t(*g.color), CategoryOfPart(g.part)});
            }
        }
        if (r.clothes && r.outfits && clothes && outfits) {
            p.wardrobe.emplace();
            const auto add = [&](const std::vector<std::uint32_t>& words, Shelf shelf, const std::unordered_set<std::uint64_t>& known) {
                for (std::size_t i = 0; i < words.size(); ++i)
                    for (auto bits = words[i] & 0xFFFFu; bits; bits &= bits - 1) {
                        const auto color = unsigned(std::countr_zero(bits));
                        const auto* item = known.contains(Coloured(std::uint32_t(i), color)) ? catalog.AtSaveIndex(shelf, std::uint32_t(i)) : nullptr;
                        if (item)
                            p.wardrobe->push_back({shelf, item->hash, std::uint8_t(color), ClothesCategory(*item)});
                    }
            };
            add(*r.outfits, Shelf::Coordinate, *outfits);
            add(*r.clothes, Shelf::Cloth, *clothes);
            // What they wear first, then as the shop sorts.
            const auto worn = [&](const Piece& g) { return p.outfit && std::ranges::find(*p.outfit, g) != p.outfit->end(); };
            std::ranges::stable_sort(*p.wardrobe, {}, [&](const Piece& g) { return std::pair{!worn(g), g.category}; });
        }
        if (r.room && (*r.room == 0 || catalog.Find(Shelf::RoomStyle, *r.room)))
            p.room = r.room;
        out.push_back(std::move(p));
    }
    return out;
}

// --- The counter ---

std::vector<Ware> WaresOf(const Stock& stock, Store store, int category, bool offers) {
    std::vector<Ware> out;
    const auto s = std::size_t(store);
    if (store == Store::Interior) {
        const auto group = [&](const std::vector<std::uint32_t>& styles, bool offer) {
            Ware w;
            w.offer = offer;
            for (const auto hash : styles) {
                const auto find = [&](const std::vector<Good>& list) {
                    const auto at = std::ranges::find(list, hash, &Good::hash);
                    return at == list.end() ? nullptr : &*at;
                };
                const auto* good = find(stock.goods[s]);
                if (!good && offer)
                    good = find(stock.offers[s]);
                w.owned |= std::ranges::find(stock.rooms_had, hash) != stock.rooms_had.end();
                if (!good)
                    continue; // a colour not seen yet
                if (w.family.empty())
                    w.good = *good;
                w.family.push_back(hash);
            }
            if (!w.family.empty() && out.size() < MostWares)
                out.push_back(std::move(w));
        };
        const auto week = offers && !stock.offers[s].empty() ? std::optional{stock.offers[s].front().hash} : std::nullopt;
        const auto has_week = [&](const std::vector<std::uint32_t>& g) { return week && std::ranges::find(g, *week) != g.end(); };
        for (const auto& g : stock.room_groups)
            if (has_week(g))
                group(g, true);
        for (const auto& g : stock.room_groups)
            if (!has_week(g))
                group(g, false);
        return out;
    }
    const auto add = [&](const Good& g, bool offer) {
        if ((category >= 0 && g.category != category) || out.size() >= MostWares)
            return;
        // A dish on offer is the one of the list; a garment too, unless in another colour.
        if (std::ranges::any_of(out, [&](const Ware& w) { return w.good.shelf == g.shelf && w.good.hash == g.hash && w.good.color == g.color; }))
            return;
        out.push_back({g, {}, offer, false, g.index});
    };
    if (offers)
        for (const auto& g : stock.offers[s])
            add(g, true);
    for (const auto& g : stock.goods[s])
        add(g, false);
    return out;
}

std::vector<Ware> WardrobeOf(const Person& person, int category) {
    std::vector<Ware> out;
    for (const auto& p : person.wardrobe.value_or(std::vector<Piece>{}))
        if ((category < 0 || p.category == category) && out.size() < MostWares) {
            Ware w;
            w.good = {p.shelf, p.hash, p.color, p.category, 0, false, {}};
            w.good.key = GoodKeyOf(w.good, 'n'); // theirs: not for sale
            out.push_back(std::move(w));
        }
    return out;
}

Mark MarkOf(const Person& person, const Ware& ware, Store store) {
    switch (store) {
    case Store::Food:
        // Given first: before it, nothing else is looked at.
        if (!person.given || !ware.index || *ware.index >= person.given->size())
            return Mark::None;
        if (!(*person.given)[*ware.index])
            return Mark::New;
        if (std::ranges::find(person.hated, ware.good.hash) != person.hated.end())
            return Mark::Bad;
        return std::ranges::find(person.liked, ware.good.hash) != person.liked.end() ? Mark::Like : Mark::Has;
    case Store::Clothes:
        return person.wardrobe && std::ranges::any_of(*person.wardrobe, [&](const Piece& p) {
                   return p.shelf == ware.good.shelf && p.hash == ware.good.hash && p.color == ware.good.color;
               })
                   ? Mark::Has
                   : Mark::None;
    case Store::Interior:
        return person.room && *person.room && std::ranges::find(ware.family, *person.room) != ware.family.end() ? Mark::Has : Mark::None;
    default:
        return Mark::None;
    }
}
Mark MarkOf(const Ware& ware, Store store) {
    return store == Store::Interior && ware.owned ? Mark::Has : Mark::None;
}

// --- The cards ---

Card CardOf(const Person& person, Store store, const Ware* touched, bool stomachs) {
    Card out;
    out.slot = person.slot;
    out.name = person.name;
    if (store == Store::Food) {
        if (stomachs)
            out.fullness = person.fullness;
        out.foods = person.liked;
        out.alone = !out.fullness && person.liked.empty(); // also when the stomach is only hidden: no half-empty card
    } else if (store == Store::Interior) {
        if (person.room && *person.room)
            out.room = person.room;
        else if (person.room)
            out.facade = person.facade;
        out.alone = !out.room && !out.facade;
    } else if (store == Store::Clothes && !person.outfit) {
        out.alone = true;
    } else if (store == Store::Clothes) {
        const auto& worn = *person.outfit;
        const auto whole = std::ranges::find(worn, 0, &Piece::category);
        if (whole != worn.end()) { // an outfit hides the rest
            out.pieces.push_back(*whole);
        } else if (touched && touched->good.category != 0) {
            for (const auto& p : worn)
                if (PlaceOf(p.category) == PlaceOf(touched->good.category))
                    out.pieces.push_back(p);
        } else {
            for (const auto place : AtRest)
                for (const auto& p : worn)
                    if (PlaceOf(p.category) == place)
                        out.pieces.push_back(p);
        }
        // Theirs in another colour: beside what they wear, without a mark.
        if (touched && person.wardrobe && MarkOf(person, *touched, store) == Mark::None && out.pieces.size() < 2)
            for (const auto& p : *person.wardrobe)
                if (p.shelf == touched->good.shelf && p.hash == touched->good.hash &&
                    std::ranges::find(out.pieces, p) == out.pieces.end()) {
                    out.pieces.push_back(p);
                    break;
                }
    }
    return out;
}

std::uint64_t PrintOf(const Card& card) { // FNV-1a
    std::uint64_t h = 14695981039346656037ull;
    const auto add = [&](std::uint64_t v) {
        for (int i = 0; i < 8; ++i)
            h = (h ^ (v >> (8 * i) & 255)) * 1099511628211ull;
    };
    add(card.slot);
    for (const unsigned char c : card.name)
        add(c);
    add(card.alone);
    add(card.fullness ? std::uint64_t(std::uint32_t(*card.fullness)) : ~0ull);
    for (const auto f : card.foods)
        add(1ull << 32 | f);
    for (const auto& p : card.pieces)
        add(2ull << 60 | std::uint64_t(p.hash) << 16 | std::uint64_t(p.shelf) << 8 | p.color);
    add(card.room ? 3ull << 60 | *card.room : 3);
    add(card.facade ? 4ull << 60 | *card.facade : 4);
    return h;
}

Grid2 LayOut(std::size_t people, Store store) {
    Grid2 out{SeatOf(people, store), 0, {}, 0};
    const auto& s = Seats[std::size_t(out.seat)];
    const int n = int(people), rows = (n + s.columns - 1) / s.columns;
    if (n > 0 && !Scrolls(people)) {
        const int full = out.seat == Seat::Small ? 3 : out.seat == Seat::Medium ? 2 : 1;
        out.dy = (full - rows) * (s.height + s.gap) / 2;
        if (const int last = n % s.columns; last) {
            out.shift.assign(people, 0);
            for (int i = n - last; i < n; ++i)
                out.shift[std::size_t(i)] = (s.columns - last) * (s.width + s.gap) / 2;
        }
    }
    out.bottom = s.top + out.dy + rows * (s.height + s.gap) - (rows ? s.gap : 0);
    return out;
}

std::vector<std::size_t> OrderOf(const std::vector<Person>& people, Store store) {
    std::vector<std::size_t> out(people.size());
    std::iota(out.begin(), out.end(), std::size_t(0));
    if (store == Store::Food)
        std::ranges::stable_sort(out, {}, [&](std::size_t i) { return people[i].fullness.value_or(INT32_MAX); });
    return out;
}
std::vector<std::size_t> OrderFor(const std::vector<Person>& people, const std::vector<std::size_t>& rest, const Ware& ware, Store store) {
    auto out = rest;
    std::ranges::stable_sort(out, {}, [&](std::size_t i) { return Rank(MarkOf(people[i], ware, store)); });
    return out;
}
std::vector<Ware> WaresFor(const Person& person, const std::vector<Ware>& wares, Store store) {
    auto out = wares;
    for (auto& w : out) // their room in its own colour
        if (store == Store::Interior && MarkOf(person, w, store) == Mark::Has) {
            w.good.hash = *person.room;
            w.good.key = GoodKeyOf(w.good, w.good.key.empty() ? 'n' : w.good.key.back());
        }
    std::ranges::stable_sort(out, {}, [&](const Ware& w) {
        const auto m = MarkOf(person, w, store);
        return m == Mark::Like || (store == Store::Interior && m == Mark::Has) ? 0 : 1;
    });
    return out;
}

} // namespace tlc::shop
