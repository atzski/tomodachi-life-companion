// SPDX-License-Identifier: GPL-3.0-or-later
#include "shop_stock.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <map>
#include <string_view>
#include <tuple>
#include <unordered_map>
#include <unordered_set>

#include "byml.h"
#include "inventory.h"
#include "island.h"
#include "zstd_decode.h"

namespace tlc::shop {
namespace {

// One table of the game, as catalog.cpp reads them: the update's number first, then 1.0.0.
class Table {
public:
    Table(const CatalogReader& read, const std::string& name) {
        constexpr std::size_t Most = 64u << 20;
        std::string number;
        if (const auto mask = read("System/RegionLangMask.txt")) { // its third line
            const std::string text{mask->begin(), mask->end()};
            const auto one = text.find('\n'), two = one == std::string::npos ? one : text.find('\n', one + 1);
            if (two != std::string::npos)
                number = text.substr(two + 1, text.find_first_not_of("0123456789", two + 1) - two - 1);
        }
        const std::string last = "RSDB/" + name + ".Product.100.rstbl.byml.zs";
        for (const auto& path : {"RSDB/" + name + ".Product." + number + ".rstbl.byml.zs", last, "base:" + last}) {
            const auto packed = number.size() <= 6 ? read(path) : std::nullopt;
            if (packed && (bytes_ = ZstdDecode(*packed, Most)))
                break;
        }
        if (bytes_)
            doc_ = Byml::Parse(*bytes_);
        if (doc_ && doc_->Root().kind() == Byml::Kind::Array)
            root_ = doc_->Root();
    }
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;
    std::size_t Size() const { return root_.Size(); }
    Byml::Node Row(std::size_t i) const { return root_.At(i); }

private:
    std::optional<ByteVector> bytes_;
    std::optional<Byml> doc_;
    Byml::Node root_;
};

std::optional<std::uint32_t> Hash(const Byml::Node& row, std::string_view key) {
    const auto v = row.Get(key).Integer();
    return v && *v > 0 && *v <= INT64_C(0xFFFFFFFF) ? std::optional{std::uint32_t(*v)} : std::nullopt;
}
// "Work/.../Damask00.data__X.gyml" -> "Damask00".
std::string_view Stem(std::string_view path) {
    path.remove_prefix(path.rfind('/') + 1); // npos + 1 is 0
    return path.substr(0, path.find('.'));
}
std::optional<std::string_view> RowStem(const Byml::Node& row) {
    const auto id = row.Get("__RowId").String();
    return id ? std::optional{Stem(*id)} : std::nullopt;
}

bool Seen(const StockEntry& e) { // what its shop sells again: bought or looked at, never a bare "New"
    return e.state == ItemState::Opened || e.state == ItemState::Obtained || e.count.value_or(0) > 0;
}

// FoodParam.Type, the buttons of Menu_ShopFood_00.
constexpr std::array FoodTypes{Murmur3("Food"), Murmur3("Dessert"), Murmur3("Drinks")};
// Cloth.Type, from the second button of Menu_ShopClothes_00 (the first: outfits).
constexpr std::array ClothTypes{Murmur3("Tops"),      Murmur3("Topslong"), Murmur3("BottomsA"), Murmur3("Headwear"),
                                Murmur3("Accessory"), Murmur3("BottomsB"), Murmur3("Shoes"),    Murmur3("All")};
// MapObjectListUI.ShopTabCategory of the buttons of Menu_ShopBuilding_00: numbers of the table. The
// fourth, facilities, have none there: their actor's category says it.
constexpr std::array<std::uint32_t, 3> BuildingTabs{3349149161u, 186972261u, 1755971393u};

template <class A>
std::optional<std::uint8_t> PlaceIn(const A& list, std::optional<std::uint32_t> value) {
    for (std::size_t i = 0; value && i < list.size(); ++i)
        if (list[i] == *value)
            return std::uint8_t(i);
    return std::nullopt;
}

} // namespace

std::string GoodKeyOf(const Good& g, char price) {
    char key[40];
    std::snprintf(key, sizeof key, "%d:%08x:%d:%c", int(g.shelf), g.hash, int(g.color), price);
    return key;
}

std::uint8_t ClothesCategory(const CatalogItem& item) {
    return std::uint8_t(item.shelf == Shelf::Coordinate ? 0 : PlaceIn(ClothTypes, item.kind).value_or(0) + 1);
}

std::int64_t GameDay(std::int64_t unix_seconds, std::int64_t offset) {
    const std::int64_t t = unix_seconds + offset - 5 * 3600;
    return t >= 0 ? t / 86400 : -((-t + 86399) / 86400);
}

std::int64_t GameWeek(std::int64_t unix_seconds, std::int64_t offset) {
    const std::int64_t d = GameDay(unix_seconds, offset) + 3; // day 0 was a Thursday
    return d >= 0 ? d / 7 : -((-d + 6) / 7);
}

bool OffersHold(const Stock& stock, Store store, std::int64_t now) {
    if (!stock.restocked || *stock.restocked <= 0 || !stock.offset || stock.offers[std::size_t(store)].empty())
        return false;
    const auto when = store == Store::Interior ? GameWeek : GameDay;
    return when(*stock.restocked, *stock.offset) == when(now, *stock.offset);
}

std::optional<GoodKey> ParseGood(std::string_view key) {
    unsigned shelf = 0, hash = 0, color = 0;
    const auto one = key.find(':'), two = key.find(':', one + 1), three = key.find(':', two + 1);
    if (one == key.npos || two == key.npos || three == key.npos || key.size() != three + 2)
        return std::nullopt;
    const auto number = [&](std::size_t from, std::size_t to, unsigned& out, int base) {
        const auto r = std::from_chars(key.data() + from, key.data() + to, out, base);
        return r.ec == std::errc{} && r.ptr == key.data() + to;
    };
    const char price = key.back();
    if (!number(0, one, shelf, 10) || !number(one + 1, two, hash, 16) || !number(two + 1, three, color, 10) ||
        shelf >= ShelfCount || color > 255 || (price != 'e' && price != 's' && price != 'n'))
        return std::nullopt;
    return GoodKey{Shelf(shelf), hash, std::uint8_t(color), price};
}

std::shared_ptr<const Stock> ReadStock(const SaveContainer& player, const Catalog& catalog, const CatalogReader& read,
                                       std::uint32_t generation) {
    auto out = std::make_shared<Stock>();
    out->generation = generation;
    out->language = catalog.Language();
    const bool prices = PricesShown(player, catalog.Language());
    const auto priced = [&](const CatalogItem& item) { return item.price.value_or(0) > 0; };
    const auto add = [&](std::vector<Good>& list, Good g, const CatalogItem& item) {
        g.key = GoodKeyOf(g, prices && priced(item) ? 'e' : 'n');
        list.push_back(std::move(g));
    };
    auto& goods = out->goods;
    auto& offers = out->offers;
    const auto entries = [&](Shelf shelf) {
        return ReadInventory(player, InventoryShelf(shelf)).value_or(std::vector<StockEntry>{});
    };

    // --- Foods ---
    const auto food_good = [&](const CatalogItem& item, const StockEntry* e) {
        return Good{Shelf::Food, item.hash, 0, PlaceIn(FoodTypes, item.kind).value_or(0),
                    e ? std::max(0, e->count.value_or(0)) : 0, e && e->state == ItemState::New, {}, item.save_index};
    };
    const auto foods = entries(Shelf::Food);
    for (const auto& e : foods)
        if (const auto* item = Seen(e) ? catalog.AtSaveIndex(Shelf::Food, e.key) : nullptr; item && priced(*item))
            add(goods[std::size_t(Store::Food)], food_good(*item, &e), *item);
    for (const auto hash : player.Words("Player.FoodShopDailyItem.DailyFoodStringId").value_or(std::vector<std::uint32_t>{})) {
        const auto* item = hash ? catalog.Find(Shelf::Food, hash) : nullptr;
        if (!item)
            continue;
        const auto e = std::ranges::find_if(foods, [&](const auto& x) { return item->save_index == x.key; });
        add(offers[std::size_t(Store::Food)], food_good(*item, e != foods.end() ? &*e : nullptr), *item);
    }

    // --- Clothes: a Cloth row leads to its ClothParam row by ParamHash ---
    std::unordered_set<std::uint32_t> not_sold;
    {
        const Table params(read, "ClothParam"), cloths(read, "Cloth");
        std::unordered_set<std::uint32_t> rows;
        for (std::size_t i = 0; i < params.Size(); ++i)
            if (const auto id = Hash(params.Row(i), "__RowId"); id && params.Row(i).Get("IsNotForSale").Bool().value_or(false))
                rows.insert(*id);
        for (std::size_t i = 0; i < cloths.Size(); ++i) {
            const auto row = cloths.Row(i);
            if (const auto param = Hash(row, "ParamHash"), key = Hash(row, "KeyHash"); param && key && rows.contains(*param))
                not_sold.insert(*key);
        }
    }
    const auto cloth_good = [&](const CatalogItem& item, std::uint8_t color, const StockEntry* e) {
        return Good{item.shelf, item.hash, color, ClothesCategory(item), e ? std::max(0, e->count.value_or(0)) : 0,
                    e && e->state == ItemState::New, {}, {}};
    };
    std::map<std::pair<Shelf, std::uint32_t>, std::size_t> clothes; // where each is in the list
    for (const auto shelf : {Shelf::Coordinate, Shelf::Cloth}) {
        const auto list = entries(shelf);
        const bool outfit = shelf == Shelf::Coordinate;
        for (const auto& e : list) {
            const auto* item = Seen(e) ? catalog.AtSaveIndex(shelf, e.key) : nullptr;
            if (!item || (!outfit && (!priced(*item) || not_sold.contains(item->hash))))
                continue;
            // One tile for all the colours known, as the shop's (Menu_ColorSet_00): in the first one owned,
            // else the first one; its count is of them all.
            auto good = cloth_good(*item, e.color, &e);
            const auto same = clothes.find(std::pair{shelf, item->hash});
            if (same == clothes.end()) {
                clothes.emplace(std::pair{shelf, item->hash}, goods[std::size_t(Store::Clothes)].size());
                add(goods[std::size_t(Store::Clothes)], std::move(good), *item);
                continue;
            }
            auto& kept = goods[std::size_t(Store::Clothes)][same->second];
            const auto total = kept.count + good.count;
            if (!kept.count && good.count) {
                kept.color = good.color;
                kept.key = GoodKeyOf(kept, kept.key.back());
            }
            kept.count = total;
        }
        const std::string head = outfit ? "Player.ClothShopDailyItem.DailyCoordinateInfo." : "Player.ClothShopDailyItem.DailyClothInfo.";
        const auto ids = player.Words(head + (outfit ? "CoordinateStringId" : "ClothStringId"));
        const auto colors = player.Words(head + (outfit ? "Variation" : "Color"));
        for (std::size_t i = 0; ids && colors && i < ids->size() && i < colors->size(); ++i) {
            const auto* item = (*ids)[i] && (*colors)[i] < 16 ? catalog.Find(shelf, (*ids)[i]) : nullptr;
            if (!item)
                continue;
            const auto color = std::uint8_t((*colors)[i]);
            const auto e = std::ranges::find_if(list, [&](const auto& x) { return item->save_index == x.key && x.color == color; });
            add(offers[std::size_t(Store::Clothes)], cloth_good(*item, color, e != list.end() ? &*e : nullptr), *item);
        }
    }

    // --- Room styles and treasures: one field per name ---
    const auto named = [&](Shelf shelf, auto&& each) {
        std::vector<const CatalogItem*> items;
        std::vector<std::string> names;
        for (const auto& item : catalog.Items())
            if (item.shelf == shelf)
                items.push_back(&item), names.push_back(item.key);
        for (const auto& e : ReadNamedInventory(player, InventoryShelf(shelf), names).value_or(std::vector<StockEntry>{}))
            if (e.key < items.size())
                each(*items[e.key], e);
    };
    named(Shelf::RoomStyle, [&](const CatalogItem& item, const StockEntry& e) {
        if (e.state == ItemState::Obtained)
            out->rooms_had.push_back(item.hash);
        if (Seen(e) && priced(item))
            add(goods[std::size_t(Store::Interior)], {Shelf::RoomStyle, item.hash, 0, 0, std::max(0, e.count.value_or(0)), false, {}}, item);
    });
    named(Shelf::Goods, [&](const CatalogItem& item, const StockEntry& e) {
        if (e.count.value_or(0) <= 0 || item.resale.value_or(0) <= 0)
            return;
        Good g{Shelf::Goods, item.hash, 0, 0, *e.count, false, {}};
        g.key = GoodKeyOf(g, prices ? 's' : 'n');
        goods[std::size_t(Store::Treasure)].push_back(std::move(g));
    });
    {
        // The save names a RoomStyleVariationGroup; its data's row, of the same name, lists the styles.
        const auto week = player.UInt("Player.RoomStyleWeeklyItem.RoomStyleVariationGroupStringId");
        const Table groups(read, "RoomStyleVariationGroupData");
        for (std::size_t i = 0; i < groups.Size(); ++i) {
            const auto name = RowStem(groups.Row(i));
            if (!name)
                continue;
            const bool offered = week && *week && Murmur3(*name) == *week;
            const auto list = groups.Row(i).Get("Variation");
            std::vector<std::uint32_t> styles;
            for (std::size_t v = 0; v < list.Size(); ++v)
                if (const auto style = Hash(list.At(v), "RoomStyleHash"))
                    if (const auto* item = catalog.Find(Shelf::RoomStyle, *style)) {
                        styles.push_back(item->hash);
                        if (offered)
                            add(offers[std::size_t(Store::Interior)], {Shelf::RoomStyle, item->hash, 0, 0, 0, false, {}}, *item);
                    }
            if (!styles.empty())
                out->room_groups.push_back(std::move(styles));
        }
    }

    // --- Building: one tile for all the colours of an object (ActorParam.ParentActorHash) ---
    {
        struct Tab {
            std::uint32_t tab;
            std::int64_t sort;
        };
        std::unordered_map<std::uint32_t, Tab> tabs;
        const Table ui(read, "MapObjectListUI");
        for (std::size_t i = 0; i < ui.Size(); ++i) {
            const auto row = ui.Row(i);
            const auto name = RowStem(row);
            const auto tab = Hash(row, "ShopTabCategory");
            if (name && tab)
                tabs.emplace(Murmur3(*name), Tab{*tab, row.Get("ListSort").Integer().value_or(INT64_MAX)});
        }
        std::vector<std::pair<std::int64_t, Good>> found;
        const auto facility = [](const CatalogItem& item) { // ActorParam.Category
            return item.kind == Murmur3("MapObject_Facility_Shop") || item.kind == Murmur3("MapObject_Facility_Location") ||
                   item.kind == Murmur3("MapObject_Facility_Contents");
        };
        std::unordered_map<std::uint32_t, std::int32_t> owned; // by the object they vary
        std::unordered_set<std::uint32_t> seen, bought;
        for (const auto& e : entries(Shelf::MapObject)) {
            const auto* item = catalog.Find(Shelf::MapObject, e.key);
            if (!item)
                continue;
            const auto parent = item->parent.value_or(item->hash);
            owned[parent] += std::max(0, e.count.value_or(0));
            if (Seen(e))
                seen.insert(parent);
            if (e.state == ItemState::Obtained)
                bought.insert(parent);
        }
        for (const auto hash : seen) {
            const auto* item = catalog.Find(Shelf::MapObject, hash);
            if (!item || !priced(*item))
                continue;
            const auto tab = tabs.find(hash);
            auto place = PlaceIn(BuildingTabs, tab != tabs.end() ? std::optional{tab->second.tab} : std::nullopt);
            if (!place && facility(*item))
                place = std::uint8_t(BuildingTabs.size());
            if (!place)
                continue; // a floor, or something this shop does not have
            Good g{Shelf::MapObject, hash, 0, *place, owned[hash], false, {}};
            // A building already bought: that the shop would sell another is not known (its layout has
            // a "sold out" word), so it keeps its picture and loses its price.
            g.key = GoodKeyOf(g, prices && !(*place == BuildingTabs.size() && bought.contains(hash)) ? 'e' : 'n');
            found.emplace_back(tab != tabs.end() ? tab->second.sort : INT64_MAX, std::move(g));
        }
        std::ranges::sort(found, [](const auto& a, const auto& b) {
            return std::tie(a.second.category, a.first, a.second.hash) < std::tie(b.second.category, b.first, b.second.hash);
        });
        for (auto& [sort, g] : found)
            goods[std::size_t(Store::Building)].push_back(std::move(g));
    }

    // Every shop shows its goods category after category; inside one, in the order of the save.
    for (auto& list : goods)
        std::ranges::stable_sort(list, {}, &Good::category);

    if (const auto t = player.Int64("Player.CommonDailyItem.LastUpdateTime"))
        out->restocked = *t;
    else if (const auto u = player.UInt64("Player.CommonDailyItem.LastUpdateTime"))
        out->restocked = std::int64_t(*u);
    // Player.LastClockSnapshot, 208 bytes: UTC seconds at 0x40, the zone's offset in seconds at 0x74.
    if (const auto clock = player.Blob("Player.LastClockSnapshot"); clock && clock->size() == 208) {
        const auto word = [&](std::size_t at, int bytes) {
            std::uint64_t v = 0;
            for (int i = 0; i < bytes; ++i)
                v |= std::uint64_t((*clock)[at + std::size_t(i)]) << (8 * i);
            return v;
        };
        const auto utc = std::int64_t(word(0x40, 8));
        const auto offset = std::int32_t(std::uint32_t(word(0x74, 4)));
        if (utc > 0 && utc < INT64_C(1) << 40)
            out->saved = utc;
        if (offset >= -14 * 3600 && offset <= 14 * 3600)
            out->offset = offset;
    }
    if (const auto shown = player.Words("Player.ItemShopDisplayItem.ItemShopDisplayUgcGoodsHash"))
        out->creations = std::ranges::any_of(*shown, [](std::uint32_t h) { return h != 0; });
    return out;
}

} // namespace tlc::shop
