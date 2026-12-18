// SPDX-License-Identifier: GPL-3.0-or-later
#include "inventory.h"

#include <algorithm>
#include <cstdio>

#include "island.h"
#include "profile.h"

namespace tlc {

std::optional<std::vector<OwnedItem>> Owned(const SaveContainer& player, const Catalog* catalog, ItemsShelf shelf) {
    // Creations live in UGC.* and in files of their own (research/objets.md §1): not read yet.
    if (shelf == ItemsShelf::Creations || !catalog)
        return std::nullopt;
    // The seven shelves of the game have one order in the catalogue and in the save.
    const auto kind = Shelf(shelf);
    const auto raw = InventoryShelf(shelf);
    if (!catalog->Has(kind))
        return std::nullopt;
    std::vector<const CatalogItem*> named; // treasures and room styles: one field per name
    std::optional<std::vector<StockEntry>> stock;
    if (kind == Shelf::Goods || kind == Shelf::RoomStyle) {
        std::vector<std::string> names;
        for (const auto& item : catalog->Items()) {
            if (item.shelf == kind) {
                named.push_back(&item);
                names.push_back(item.key);
            }
        }
        stock = ReadNamedInventory(player, raw, names);
    } else {
        stock = ReadInventory(player, raw);
    }
    if (!stock)
        return std::nullopt;
    const bool prices = kind != Shelf::Goods && PricesShown(player, catalog->Language());
    std::vector<OwnedItem> out;
    for (const auto& e : *stock) {
        if (e.count.value_or(0) <= 0)
            continue; // seen, sold, given or eaten: not in stock (research/objets.md §7, rule 1)
        // The save's key: a position in `names`, a Murmur3 of the actor, or the item's save index.
        const CatalogItem* item = nullptr;
        if (!named.empty())
            item = e.key < named.size() ? named[e.key] : nullptr;
        else if (kind == Shelf::MapObject || kind == Shelf::MapFloor)
            item = catalog->Find(kind, e.key);
        else
            item = catalog->AtSaveIndex(kind, e.key);
        OwnedItem owned;
        owned.shelf = shelf;
        owned.actor = shelf == ItemsShelf::MapObject ? e.key : 0;
        owned.count = *e.count;
        owned.color = e.color;
        owned.fresh = e.fresh.value_or(false);
        if (e.last_obtained.value_or(0) != 0)
            owned.last_obtained = e.last_obtained;
        if (item) { // an item the game's tables do not have keeps no word and no icon
            if (item->name)
                owned.name = ShownName(*item->name);
            owned.reading = item->reading;
            if (item->caption)
                owned.caption = ShownCaption(*item->caption);
            owned.icon = IconPath(*item, item->by_color ? std::optional{e.color} : std::nullopt).value_or("");
            if (prices && item->price.value_or(0) > 0)
                owned.price = item->price;
        }
        out.push_back(std::move(owned));
    }
    return out;
}

std::optional<std::string> ShownCaption(const std::string& text) {
    if (text.find('\x01') != std::string::npos)
        return std::nullopt;
    // Japanese and Chinese have no spaces: their lines are put end to end.
    const auto wide = [&](std::size_t at) { // a letter of three bytes
        const auto b = [&](std::size_t i) { return std::uint32_t(static_cast<unsigned char>(text[i])); };
        return at + 3 <= text.size() && b(at) >> 4 == 0xE && WideLetter((b(at) & 15) << 12 | (b(at + 1) & 63) << 6 | (b(at + 2) & 63));
    };
    std::string flat;
    for (std::size_t i = 0; i < text.size(); ++i) {
        if (text[i] != '\n' && text[i] != '\r')
            flat += text[i];
        else if (i < 3 || !wide(i - 3) || !wide(i + 1))
            flat += ' ';
    }
    auto word = PlainWord(flat);
    if (word.empty())
        return std::nullopt;
    return word;
}

const char* SortLabel(ItemsSort sort) {
    switch (sort) {
    case ItemsSort::Dictionary: return "Sort_Dictionary";
    case ItemsSort::StockNumDec: return "Sort_StockNumDec";
    case ItemsSort::Arrival: return "Sort_Arrival";
    case ItemsSort::RecentObtained: return "Sort_RecentObtained";
    case ItemsSort::PriceHighToLow: return "Sort_PriceHighToLow";
    case ItemsSort::PriceLowToHigh: return "Sort_PriceLowToHigh";
    case ItemsSort::Save: break;
    }
    return "";
}

namespace {

// Latin letters with their accents taken off, lower case; any other code point as it is. Enough for
// the languages of the game written in Latin letters (ours: Latin-1, Latin Extended-A's Œ œ).
void Fold(std::u32string& out, char32_t c, bool spanish) {
    if (spanish && (c == 0xD1 || c == 0xF1)) { // a letter of its own, after n
        out += U"n\U0010FFFF";
        return;
    }
    if (c >= 0x30A1 && c <= 0x30F6) { // katakana with the same hiragana
        out += c - 0x60;
        return;
    }
    if (c < 0x80) {
        out += c >= 'A' && c <= 'Z' ? c + 32 : c;
        return;
    }
    // U+00C0..U+00FF, then lower case: one letter each ('\0': keep as it is).
    static constexpr char Latin1[] = "aaaaaaaceeeeiiii" "dnooooo\0ouuuuy\0s" "aaaaaaaceeeeiiii" "dnooooo\0ouuuuy\0y";
    if (c >= 0xC0 && c <= 0xFF) {
        if (c == 0xC6 || c == 0xE6) {
            out += U"ae";
        } else if (c == 0xDF) {
            out += U"ss";
        } else if (const char base = Latin1[c - 0xC0]) {
            out += char32_t(base);
        } else {
            out += c;
        }
        return;
    }
    if (c == 0x152 || c == 0x153) {
        out += U"oe";
        return;
    }
    out += c;
}

std::u32string Folded(const std::string& s, bool spanish) {
    std::u32string out;
    for (std::size_t i = 0; i < s.size();) {
        const auto b = static_cast<unsigned char>(s[i]);
        const int extra = b < 0x80 ? 0 : b >= 0xF0 ? 3 : b >= 0xE0 ? 2 : b >= 0xC0 ? 1 : 0;
        char32_t c = extra == 0 ? b : b & (0x3F >> extra);
        std::size_t k = 1;
        for (; k <= std::size_t(extra) && i + k < s.size(); ++k)
            c = c << 6 | (static_cast<unsigned char>(s[i + k]) & 0x3F);
        i += k;
        Fold(out, c, spanish);
    }
    return out;
}

} // namespace

bool SortOffered(ItemsSort sort, Lang lang) {
    return sort != ItemsSort::Dictionary || (lang != Lang::CNzh && lang != Lang::TWzh);
}

std::vector<std::size_t> SortedOrder(const std::vector<OwnedItem>& items, ItemsSort sort, Lang lang) {
    std::vector<std::size_t> order(items.size());
    for (std::size_t i = 0; i < order.size(); ++i)
        order[i] = i;
    switch (sort) {
    case ItemsSort::Save:
        break;
    case ItemsSort::Dictionary: {
        std::vector<std::u32string> keys(items.size());
        for (std::size_t i = 0; i < items.size(); ++i)
            if (items[i].name)
                keys[i] = Folded(items[i].reading.empty() ? *items[i].name : items[i].reading, lang == Lang::EUes || lang == Lang::USes);
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            const auto &na = items[a].name, &nb = items[b].name;
            if (!na || !nb)
                return na.has_value() && !nb.has_value();
            if (keys[a] != keys[b])
                return keys[a] < keys[b];
            return *na < *nb;
        });
        break;
    }
    case ItemsSort::StockNumDec:
        std::stable_sort(order.begin(), order.end(),
                         [&](std::size_t a, std::size_t b) { return items[a].count > items[b].count; });
        break;
    case ItemsSort::Arrival:
        std::stable_sort(order.begin(), order.end(),
                         [&](std::size_t a, std::size_t b) { return items[a].fresh && !items[b].fresh; });
        break;
    case ItemsSort::RecentObtained:
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            const auto &ta = items[a].last_obtained, &tb = items[b].last_obtained;
            if (!ta || !tb)
                return ta.has_value() && !tb.has_value();
            return *ta > *tb;
        });
        break;
    case ItemsSort::PriceHighToLow:
    case ItemsSort::PriceLowToHigh:
        std::stable_sort(order.begin(), order.end(), [&](std::size_t a, std::size_t b) {
            const auto pa = ShownPrice(items[a]), pb = ShownPrice(items[b]);
            if (!pa || !pb)
                return pa.has_value() && !pb.has_value();
            return sort == ItemsSort::PriceHighToLow ? *pa > *pb : *pa < *pb;
        });
        break;
    }
    return order;
}

bool PricesShown(const SaveContainer& player, const std::string& language) {
    return player.UInt("Player.Currency") == Murmur3("Euro") && language == "EUfr";
}

std::optional<std::int32_t> ShownPrice(const OwnedItem& item) {
    return item.price;
}

std::string PriceText(std::int32_t price) {
    char text[24];
    std::snprintf(text, sizeof text, "%d,%02d \u20ac", price / 100, price % 100);
    return text;
}

} // namespace tlc
