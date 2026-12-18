// SPDX-License-Identifier: GPL-3.0-or-later
// What the player owns, shelf by shelf, named with the game's own tables: the page "Objets".
// Only what is in stock leaves this file (docs/DATA_MODELS.md, "Inventaire"): never a slot the
// player has not got, never a count of the game's catalogue. No dependency on Eden.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "catalog.h"
#include "language.h"
#include "save_container.h"

namespace tlc {

// The categories of the game's inventory (Menu_Item_00, in its order), then the player's creations.
enum class ItemsShelf : std::uint8_t { Food, Cloth, Coordinate, Goods, MapObject, MapFloor, RoomStyle, Creations };
inline constexpr std::size_t ItemsShelfCount = 8;

struct OwnedItem {
    ItemsShelf shelf = ItemsShelf::Food;
    std::optional<std::string> name; // ShownName; nullopt: the game has none, or not showable as it is
    std::string reading;             // CatalogItem::reading
    // The game's description (Food_Caption, Goods_Caption, MapObject*_Caption...), see ShownCaption;
    // nullopt: the game has none, or it holds a tag that cannot be shown as it is.
    std::optional<std::string> caption;
    std::string icon;                // "Icon/....bntx.zs", "" when there is no rule for it
    std::uint32_t actor = 0;         // MapObject: as PlacedObject::actor; else 0
    std::int32_t count = 0;          // always > 0
    std::uint8_t color = 0;          // Cloth and Coordinate: the colour of the slot, else 0
    bool fresh = false;              // IsNewlyOwned: the game's red dot (Common_NewSmall_00)
    // LastObtainedSec, Unix seconds; nullopt: not in the save, or 0 (never written).
    std::optional<std::uint64_t> last_obtained;
    // What a shop asks for one, in the units of Player.Money; only where PricesShown and the game has a
    // price: never for an outfit (no row), nor a treasure (its value is the buy-back shop's to tell).
    std::optional<std::int32_t> price;
};

// What the player has in stock on a shelf, in the order of the save's own table. nullopt: cannot
// be told (the save has no readable table, no catalogue, or creations, which are not read yet);
// empty: nothing in stock.
std::optional<std::vector<OwnedItem>> Owned(const SaveContainer& player, const Catalog* catalog, ItemsShelf shelf);

// A description of the game as it may be shown: tags taken out, line breaks made spaces. nullopt
// when the text is empty or holds a control tag ('\x01', MsbtTexts): the tag may stand for a word
// of the game (a name, a number), and a text with a hole is not shown.
std::optional<std::string> ShownCaption(const std::string& text);

// The orders of the page, named by the game's Common_Footer_00 (SortLabel). Save: the order of the
// save's own table, which the game does not name.
enum class ItemsSort : std::uint8_t {
    Save, Dictionary, StockNumDec, Arrival, RecentObtained, PriceHighToLow, PriceLowToHigh
};
inline constexpr std::size_t ItemsSortCount = 7;
constexpr bool ByPrice(ItemsSort sort) { // means nothing on a shelf without prices
    return sort == ItemsSort::PriceHighToLow || sort == ItemsSort::PriceLowToHigh;
}

// Label of the mode's word in LayoutMsg/Common_Footer_00.msbt, "" for Save.
const char* SortLabel(ItemsSort sort);

// Positions in `items`, in the order of `sort`; equal items keep the order of the save (stable).
// Dictionary: by name, accents and case aside (then as written), in Japanese by its reading, in Spanish with ñ after n;
// unnamed last. Not offered in Chinese (SortOffered). StockNumDec: most
// first. Arrival: new ones (fresh) first. RecentObtained: latest LastObtainedSec first, unknown last.
// PriceHighToLow, PriceLowToHigh: without a price last, both ways.
std::vector<std::size_t> SortedOrder(const std::vector<OwnedItem>& items, ItemsSort sort, Lang lang = DefaultLang);
// The game's files do not say how a Chinese name is read: no order by name in Chinese.
bool SortOffered(ItemsSort sort, Lang lang);

// Whether a price may be shown: the unit is proven for the euro only (Price.Price is taken from
// Player.Money one for one: 13100, the one room style ever bought; docs/MEMORY_MAP.md), and the game has
// been seen writing an amount in French only.
bool PricesShown(const SaveContainer& player, const std::string& language);
// The price that may be shown, as PriceText writes it: OwnedItem::price.
std::optional<std::int32_t> ShownPrice(const OwnedItem& item);
// "1,50 \u20ac", as the game writes the player's money.
std::string PriceText(std::int32_t price);

} // namespace tlc
