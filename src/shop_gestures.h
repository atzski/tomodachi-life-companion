// SPDX-License-Identifier: GPL-3.0-or-later
// A touch on an article of our shop page takes the game's own cursor onto it, with the cross only: never "A", "X",
// "Plus" nor anything else, the player buys. Pure: it reads a copy of the game's picture and gives steps to the pad
// (pad_driver.h), which holds the limits, the finger and the emergency stop.
//
// The order of the game's shelves is NOT the one of our page (captures of 2026-12-15 against a save of the day before:
// foods, trousers and room styles differ), and no table read so far explains it. So nothing relies on an order: the
// name in the bubble over the chosen article is read after every move, and where each name was is remembered.
//
// Left out: building (a tile per colour, all with one name), treasures and goods (never captured), the flyers and the
// books of the offers (no bubble): there no bubble is found, or not on our grid, and not a key is pressed.
#pragma once

#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "build_sight.h" // EditLabel: read by EditNames (build_names.h), EditText::Balloon, the same layout
#include "pad_driver.h"
#include "shop_stock.h"

namespace tlc::shop {

// The grid of a shelf (captures; layouts: N_SlidePage_00): the middle of its first column, the step, how many.
struct GameGrid {
    int x = 0, step = 0, columns = 0;
};
constexpr std::optional<GameGrid> GameGridOf(Store s) {
    switch (s) {
    case Store::Food: return GameGrid{250, 300, 4};
    case Store::Clothes: return GameGrid{180, 270, 5};
    case Store::Interior: return GameGrid{304, 410, 3};
    default: return std::nullopt;
    }
}
constexpr Screen ScreenOf(Store s) { return Screen(int(Screen::ShopFood) + int(s)); }

// The bubble over the chosen article: which column its point is in, and its name.
struct Bubble {
    int column = 0, y = 0;
    EditLabel label;
};
// On the tick: some thousands of pixels, then the bubble. 1920 x 1080, RGBA. nullopt: none whole, or not on the grid.
std::optional<Bubble> BubbleOf(const std::uint8_t* frame, Store store);

struct Article {
    std::uint32_t hash = 0; // Good::hash; Interior: of the first colour known, as Ware::good
    std::uint8_t category = 0;
    std::string name; // as the game shows it
};
// All that a bubble of that shop may say, each once. Asset worker.
std::vector<Article> ArticlesOf(const Stock& stock, const Catalog& catalog, Store store);

struct ShopReading {
    enum class Name : std::uint8_t { None, Pending, Strange, Known } name = Name::None; // no bubble; not read yet; not ours
    int column = 0;
    std::uint64_t ink = 0;  // EditLabel::hash
    std::uint32_t hash = 0; // Article::hash, when Known
};

// Where each article was seen: one per store and category, kept by the page. Rows are counted from wherever the cursor
// was first seen, so they may be negative.
struct ShelfPlaces {
    using Cell = std::pair<int, int>; // row, column
    std::map<std::uint32_t, Cell> at;
    std::set<Cell> been, none; // seen; where there is nothing
    void Forget() { at.clear(), been.clear(), none.clear(); }
};

// To be measured on the console.
inline constexpr pad::Us CursorSettle = 200 * pad::Ms, CursorLimit = 3000 * pad::Ms, SeekLimit = 40'000 * pad::Ms;
inline constexpr int MostSeekBurst = 12, MostSeekLooks = 70;

enum class Sought : std::uint8_t { Under, There, Elsewhere, NotThere, Lost }; // Elsewhere: the game shows another category

struct Seek {
    pad::Owner owner = pad::Owner::None;
    Store store = Store::Food;
    std::uint32_t target = 0;
    std::vector<Article> articles;
    std::shared_ptr<ShelfPlaces> places;
    std::function<ShopReading()> read; // of the picture the driver is looking at
    Sought result = Sought::Under;

    // Empty: not a shop we can do, an article we do not know, or one that shares its name with another of its shelf.
    static std::vector<pad::Step> Steps(std::shared_ptr<Seek> seek);

private:
    using Cell = ShelfPlaces::Cell;
    pad::Step LookStep(const std::shared_ptr<Seek>& self) const;
    pad::Verdict Look(pad::Driver& pad, const std::shared_ptr<Seek>& self);
    pad::Verdict Give(Sought why);
    const Article* Find(std::uint32_t hash) const;
    bool Nothing(Cell c) const { return c.first < top_ || places->none.contains(c); }
    std::optional<Cell> Nearest(Cell from) const;
    void Refused(Cell from, Cell at, Cell to);
    void Keep(Cell cell, const Article* here);

    struct Before {
        Cell cell;
        std::uint64_t ink;
        int column;
    };
    std::optional<Before> before_;
    Cell aim_{};
    int top_ = INT32_MIN; // no row above it
    int looks_ = 0, same_ = 0, strange_ = 0, direct_ = 0;
};

} // namespace tlc::shop
