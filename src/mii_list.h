// SPDX-License-Identifier: GPL-3.0-or-later
// The game's own list of Miis, opened by Y on the island or in a house (Menu_MiiList_00), and the way through it to one
// resident: reading which Mii its hand is on, choosing where to go next, and the plan of keys (pad_driver.h).
// What is known of that list, and how: docs/UI_SCREENS.md, "Aller voir". No dependency on Eden.
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "game_files.h"
#include "name_match.h"
#include "pad_driver.h"

namespace tlc::mii_list {

using nav::Us;

// Layout: L_Tum_00 to 05, a page is one row; the name of the Mii under the hand alone is drawn (Button_MiiList_00:
// T_Text_00 in ink by its animation Select; T_Text_01 in amber by Check, once chosen). Capture: 2026-12-16, 09:27:24.
inline constexpr int Columns = 6, FirstX = 310, StepX = 260, NameY = 1018;
// Amber on that paper says less than ink: the one real name is at 0.21, and it only tells that the game has left already.
inline constexpr NameLook ListName{0.6f, 245, 0.22f}, ChosenName{0.6f, 245, 0.27f};
inline constexpr float BlurredError = 0.32f;

struct Label {
    int column = 0;
    bool chosen = false; // amber: A has been pressed on them, the game has gone there
    Mask name;           // 0 the paper, 255 the letters
};
// On the tick: some 70 000 pixels. nullopt: no name there, two under the hand, or not on the list's paper.
std::optional<Label> FindName(const std::uint8_t* frame); // 1920 x 1080, RGBA
std::optional<std::size_t> WhoIs(const GameArt& art, const Label& label, const std::vector<std::string>& names); // worker

// One look at the list.
struct Look {
    int column = 0;
    std::optional<std::uint32_t> slot; // nullopt: a name that is nobody's in the save, or cannot be told
    bool chosen = false;
};

// Where each resident was last seen in the list, by slot. Until then: their place in the save, which is the order of the
// list on our one capture (six residents). The player can change the order of the game's list of residents by hand,
// and nothing says whether this one follows: every place is checked by the name read there.
using Places = std::map<std::uint32_t, int>;

class Finder {
public:
    Finder(std::vector<std::uint32_t> slots, std::uint32_t target, Places known = {});
    struct Move {
        enum class To : std::uint8_t { Them, Along, Page, Nowhere } to = To::Nowhere; // Nowhere: not in the list
        int by = 0; // Along: residents; Page: pages; negative: towards the beginning
    };
    Move Next(const Look& look);
    const Places& Known() const { return known_; }
    int Looks() const { return looks_; }

private:
    std::optional<int> Expect(std::uint32_t slot) const;
    bool Free(int place) const;
    std::optional<int> Nearest(int from) const;

    std::vector<std::uint32_t> slots_;
    std::uint32_t target_;
    Places known_;
    // Places are counted from where the save puts the first resident read: in a list in another order they may all be
    // whole pages off, below zero too, until an end of the list is met.
    std::map<int, std::optional<std::uint32_t>> been_; // read in this search
    int begin_, end_;                                  // none before, none from there on
    std::optional<int> at_;
    int looks_ = 0, still_ = 0, rounds_ = 0;
    Move last_;
    Look before_;
    bool pages_ = true; // ZL and ZR do turn the pages
};

// Ours, all of them: to be measured on the console (docs/PROGRESS.md, 0.10.0).
inline constexpr Us OpenSettle = 400 * pad::Ms;  // Menu_MiiList_00_In: 20 frames, and the sheet's own time
inline constexpr Us MoveSettle = 150 * pad::Ms, PageSettle = 400 * pad::Ms;
inline constexpr int PageGap = 24;               // ticks between two pages
inline constexpr int MostSteps = 24;             // presses without a look
// Once there. Film: the yellow "let's go and see" is there 0.9 s after A or never; the list is gone 0.2 s after B.
inline constexpr Us ArriveSettle = 900 * pad::Ms, CloseSettle = 500 * pad::Ms;
inline constexpr Us OpenLimit = 5000 * pad::Ms, LookLimit = 3000 * pad::Ms, TravelLimit = 10'000 * pad::Ms;
inline constexpr Us SearchLimit = 30'000 * pad::Ms;
inline constexpr int MostUnread = 5;             // names in a row: we cannot read that list
inline constexpr int RefusedLooks = 4;           // the list still there, nobody chosen: the game does not want to

// One journey. The plan holds it; module.cpp tells it what each picture of the list says before the driver sees it.
struct Journey {
    Journey(std::vector<std::uint32_t> slots, std::uint32_t target, Places known)
        : finder{std::move(slots), target, std::move(known)}, target{target} {}
    Finder finder;
    std::uint32_t target;
    std::uint64_t sample = 0; // of `look`
    Look look;
    bool opened = false;      // by us: closed by us when they are not found
    bool arrived = false;     // proved by the picture: the list says whom the game went to, or has gone by itself
    bool sure = false;        // a resident of the save has been read: it is that list
    int unread = 0, waits = 0;
    // What follows once there and the list closed (one B, and the island seen again); none: the plan is done.
    std::function<std::vector<pad::Step>()> then;
};
// Where the game is when the finger touches. Nothing else is a place to start from.
enum class Start : std::uint8_t {
    Place,  // the island or a house (Screen::Island: the two look the same to us)
    Open,   // a drawer: the list, if a resident's name is read there; else not a key is pressed
    Between // on the way to somebody else, by us, our B perhaps pressed already: wait for one or the other
};
std::optional<Start> StartOf(Screen seen, bool going);
std::vector<pad::Step> Plan(const std::shared_ptr<Journey>& journey, Start from);

} // namespace tlc::mii_list
