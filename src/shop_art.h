// SPDX-License-Identifier: GPL-3.0-or-later
// The pictures of the page "boutique", made of the game's own: papers, waves, logos, flyers, price tags.
// [SHOP]. Asset worker only.
//
// Every place, size and colour is in this header and in the table at the top of shop_art.cpp. Colours are
// the materials' (linear light); places come from the layouts of each shop (docs/DESIGN_SYSTEM.md,
// "Boutiques"), brought from 1920 x 1080 to the page; what is ours is marked so.
#pragma once

#include <array>
#include <map>
#include <string>
#include <vector>

#include "page_kit.h"
#include "shop_choice.h"
#include "shop_stock.h"

namespace tlc::shop {

// The page (manifest.json, "boutique"), 1240 x 1080.
inline constexpr int PageWidth = 1240, PageHeight = 1080;
inline constexpr int HeadHeight = 176;                  // the wave and the shop's logo
inline constexpr int FootTop = 916, FootHeight = 164;   // the same wave, upside down: ours
inline constexpr int ListTop = 124, ListBottom = 980;   // the scroll region: it ends behind both waves, whose
                                                        // edges cut the things (the foot's troughs are at 975)
inline constexpr int FirstTop = 192;                    // the first picture of the list, at rest
inline constexpr std::size_t MostGoods = 1500;          // of a list: the manifest's "repeat"; the game has 1434 clothes and outfits
inline constexpr int CategoryWidth = 92, CategoryHeight = 110; // a button of the bar, its pitch
inline constexpr std::size_t MostButtons = MostCategories + 1;  // "everything" first

// A grid of goods: cells a row and their size, the icon in them. Pitches follow the columns of each shop
// (Menu_Shop*_00: 4 foods or objects a row, 5 clothes or treasures, 3 room styles).
struct Grid {
    int columns, width, height, icon;
    constexpr int Left() const { return (PageWidth - columns * width) / 2; }
};
inline constexpr std::array<Grid, 3> Grids{{{3, 388, 372, 300}, {4, 292, 344, 232}, {5, 236, 312, 200}}};
constexpr std::size_t GridOf(Store s) {
    return s == Store::Interior ? 0 : s == Store::Food || s == Store::Building ? 1 : 2;
}
inline constexpr int TileName = 44; // the name under a thing and its price, two lines at most (ours)

// --- The help to choose: cards of the residents, the counter under them. Places are ours; the papers, the
// marks and the bubble are the game's. ---
inline constexpr int RiseTop = 716, RiseHeight = PageHeight - RiseTop; // the foot raised into a counter
inline constexpr int WareSide = 128, WareWide = 184, WareGap = 12, WareTop = 808, OfferGap = 28; // a cell: 6 mm on the Thor
inline constexpr int WareLeft = 24;                 // of the first one when they do not all fit
inline constexpr int SeatDrop = 6;                  // the edge of a white tile, under it
inline constexpr int TickSide = 46;                 // a mark on a cell
inline constexpr int TipWidth = 800, TipHeight = 70, TipTop = 734, TailWidth = 36, TailHeight = 24; // the bubble over the chosen cell
inline constexpr int SaveSide = 44;                 // "as of the save"
constexpr int MarkSide(Seat s) { return s == Seat::Large || s == Seat::Medium ? 56 : s == Seat::Small ? 46 : 42; }

// What the clothes shop offers today, five a row (Button_ClothesToday_00), under the strip of their "new".
inline constexpr int OfferTop = 38;
inline constexpr Grid OfferGrid{5, 236, 336 + OfferTop, 224};
inline constexpr int OfferTitleWidth = 500, OfferTitleHeight = 64; // "Offre du jour" over them
// The flyers: ShopFoodToday^w and HouseWeekly_00^w, drawn as large as the page...
inline constexpr int FlyerDrawn = 1200, FlyerDrawnHeight = 670, WeekDrawnHeight = 612;
// ...and shown at 0.82, so that the first goods show under them (ours).
inline constexpr int FlyerWidth = 984, FlyerHeight = 549, WeekWidth = 984, WeekHeight = 502;
// The four foods: the middle of the first one's picture on the flyer as drawn, the way to the next, one degree down.
inline constexpr int FlyerFoodX = 170, FlyerFoodY = 306, FlyerStep = 284, FlyerDrop = 5;
// Between the offers and the rest: DottedLineRough^s (Menu_ShopClothes_00, P_Line_00).
inline constexpr int RuleWidth = 1160, RuleHeight = 40;

inline constexpr int HaveSide = 56;                  // N_ShopHave_00: the count in stock
inline constexpr int NewWidth = 150, NewHeight = 48; // Common_New_00
inline constexpr int GuideWidth = 900, GuideHeight = 200;

class Artist {
public:
    // rest: "paper:<shop>", "head:<shop>", "foot:<shop>", "cat:<shop>:<category>:<on|off>", "build",
    // "tile:<shop>:<good>", "offer:<good>", "flyer:<good>,...", "week:<good>,...", "title:<language>",
    // "rule:<shop>", "have:<n>", "new:<language>", "goods:<language>", "card:<count>:<good>".
    // Of the help to choose: "rise:<shop>", "seat:<0-5>:<0|1>" (the four Seats, a cell, a wide cell; chosen),
    // "ware:<0|1>:<good>" (dimmed), "mark:<side>:<Mark>", "tail", "save".
    std::optional<Picture> Draw(const PageDraw& draw, const std::string& rest);
    // The card of a resident, without its paper.
    std::optional<Picture> Who(const PageDraw& draw, Store store, Seat seat, const Card& card);
    // The name of a thing in the game's bubble, in the middle of TipWidth; its own width goes in `width`.
    std::optional<Picture> Tip(const PageDraw& draw, const std::string& good, int& width);

private:
    std::optional<Picture> Tile(const PageDraw& draw, Store store, const GoodKey& good);
    // The textures of one layout, kept: a tag is needed for every tile. Null: the game has not got them.
    const std::vector<Picture>* Kept(const PageDraw& draw, const std::string& layout, const std::vector<std::string>& names);
    std::map<std::string, std::vector<Picture>> kept_;
};

} // namespace tlc::shop
