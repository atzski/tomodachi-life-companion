// SPDX-License-Identifier: GPL-3.0-or-later
// What each shop of the island has for the player, from the save and the game's tables: the goods already
// discovered, which the game's shops sell again at any time, and the offers of the day or of the week,
// with the game day they belong to. [SHOP]. No dependency on Eden, no drawing.
//
// Field names and their meaning: docs/MEMORY_MAP.md, "Boutiques". Nothing here says that a shop is open:
// that, and whether an offer may be shown now, is the page's (shop_page.h).
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "catalog.h"
#include "save_container.h"
#include "screen_context.h"

namespace tlc::shop {

// In the order of Screen::ShopFood .. ShopTreasure.
enum class Store : std::uint8_t { Food, Clothes, Interior, Goods, Building, Treasure };
inline constexpr std::size_t StoreCount = 6;
constexpr std::optional<Store> StoreOf(Screen s) {
    return IsShop(s) ? std::optional{Store(int(s) - int(Screen::ShopFood))} : std::nullopt;
}
static_assert(StoreOf(Screen::ShopTreasure) == Store::Treasure && StoreOf(Screen::ShopInterior) == Store::Interior);

// The categories of each shop, in the order of its buttons (Menu_Shop*_00, N_Category).
// Food: foods, desserts, drinks. Clothes: outfits, tops, one-pieces, bottoms, hats, accessories, socks,
// shoes, jumpsuits. Building: objects, fences, plants, facilities. The others have one.
inline constexpr std::size_t MostCategories = 9;
inline constexpr std::array<std::uint8_t, StoreCount> CategoryCount{3, 9, 1, 1, 4, 1};

struct Good {
    Shelf shelf = Shelf::Food;
    std::uint32_t hash = 0; // CatalogItem::hash
    std::uint8_t color = 0;
    std::uint8_t category = 0;
    // In stock; of all its colours where one tile stands for them (clothes and outdoor objects, not offers).
    std::int32_t count = 0;
    bool fresh = false; // ItemState::New: on offer and not looked at yet (probable)
    // "<shelf>:<hash>:<colour>:<e, s or n>": what a picture of it needs to be drawn from the game's tables
    // alone. e: its price, s: what the shop gives for it, n: neither can be told.
    std::string key;
    std::optional<std::uint32_t> index; // Food: CatalogItem::save_index
    bool operator==(const Good&) const = default;
};

struct Person; // shop_choice.h

struct Stock {
    std::uint32_t generation = 0;
    std::string language;
    std::array<std::vector<Good>, StoreCount> goods; // discovered; Treasure: owned
    // Food: the four of the day. Clothes: outfits, then pieces, of the day. Interior: the variants of the
    // one room style of the week. Empty elsewhere, and when they cannot be read.
    std::array<std::vector<Good>, StoreCount> offers;
    std::optional<std::int64_t> restocked; // CommonDailyItem.LastUpdateTime, Unix seconds
    std::optional<std::int64_t> saved;     // LastClockSnapshot: when the game wrote this save
    std::optional<std::int64_t> offset;    // of the console's time zone, seconds
    // The player's own creations on sale (ItemShopDisplayItem): true, some; nullopt: cannot be read.
    std::optional<bool> creations;
    // The room styles: each group is one room in several colours (RoomStyleVariationGroupData), in the
    // table's order; and the styles bought once (State Obtained: their OwnNum may be negative).
    std::vector<std::vector<std::uint32_t>> room_groups;
    std::vector<std::uint32_t> rooms_had;
    std::shared_ptr<const std::vector<Person>> people; // null: nobody read them
};

// The game's day changes at 5:00 (ClockSystem.TimeUpdateDaily.Hour), its week with the day of Monday (the
// tutorial: "every Monday"; that the exact moment is 5:00 is probable).
std::int64_t GameDay(std::int64_t unix_seconds, std::int64_t offset);
std::int64_t GameWeek(std::int64_t unix_seconds, std::int64_t offset);
// The offers of `store` are still the ones the game shows at `now`.
bool OffersHold(const Stock& stock, Store store, std::int64_t now);

// Slow (the game's tables): asset worker only.
std::shared_ptr<const Stock> ReadStock(const SaveContainer& player, const Catalog& catalog, const CatalogReader& read,
                                       std::uint32_t generation);

// Good::key, read back; nullopt when it is not one.
struct GoodKey {
    Shelf shelf;
    std::uint32_t hash;
    std::uint8_t color;
    char price;
};
std::optional<GoodKey> ParseGood(std::string_view key);
std::string GoodKeyOf(const Good& good, char price);
// A garment's button in the clothes shop (Good::category).
std::uint8_t ClothesCategory(const CatalogItem& item);

} // namespace tlc::shop
