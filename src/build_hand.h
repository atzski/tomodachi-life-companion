// SPDX-License-Identifier: GPL-3.0-or-later
// The way from a card of the companion to the same thing in hand in the game: which key to press on what the game
// shows (build_sight.h), one look after each. Pure: it only gives steps to the pad (pad_driver.h), which holds the
// time limits, the fingers and the emergency stop. Tick thread.
//
// "A" is pressed at one place only: on an element whose name was read as the one wanted, with one left and without the
// game's word to buy it. "X" opens the elements, from the editor's root only: in the drawer it goes to the shop.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "build_sight.h"
#include "pad_driver.h"

namespace tlc {

// A thing as the drawer has it.
struct DrawerThing {
    std::uint32_t key = 0; // the actor the others are colours of
    EditShelf shelf = EditShelf::Object;
    int sort = 0;
    bool listed = false; // the player has had one: it has its place in the drawer, even with none left (captures)
    int colours = 1;     // in stock or known
};

struct EditReading {
    enum class Name : std::uint8_t { None, Pending, Strange, Known }; // none written; not read yet; not one of ours
    EditSight sight;
    Name name = Name::None;
    std::uint32_t key = 0; // DrawerThing::key, when Known
    std::uint64_t sample = 0;
};

namespace hand {
// To be measured on the console (docs of the report): the captures do not say them.
inline constexpr pad::Us DrawerSettle = 300 * pad::Ms; // the drawer slides, a category changes: a look before that is of the past
inline constexpr int MostBurst = 12;                   // presses on the cross between two looks
inline constexpr int MostLooks = 60;
inline constexpr pad::Screens Around = pad::In(Screen::Building, Screen::NameBar, Screen::Unknown); // while its screens change

enum class Result : std::uint8_t { Under, Taken, NoneLeft, Lost };

// Goes and takes `target`. `things`: those of the drawer; `read`: what the picture of that number says, as far as it
// is known. The plan ends Done with Result::Taken.
struct Errand {
    std::uint32_t target = 0;
    std::vector<DrawerThing> things;
    std::function<EditReading()> read;
    Result result = Result::Under;

    static std::vector<pad::Step> Steps(std::shared_ptr<Errand> errand);

private:
    pad::Verdict Look(pad::Driver& pad, const std::shared_ptr<Errand>& self);
    pad::Verdict Press(pad::Driver& pad, const std::shared_ptr<Errand>& self, pad::Key key, int times = 1);
    pad::Verdict Give(Result why);
    const DrawerThing* Find(std::uint32_t key) const;
    int Distance(const DrawerThing& from, const DrawerThing& to) const; // in the drawer; < 0: to the left

    int empty_ = 0, looks_ = 0, opened_ = 0, left_ = 0, shelves_ = 0, blind_ = 0, spent_ = 0, turns_ = 0, still_ = 0, after_ = 0;
    bool back_ = false; // past the last of its colours: the other way, once
    int way_ = 0, forced_ = 0; // of the last move: -1, 1; of all the next ones
    std::optional<std::uint32_t> from_; // the name there was before it
    bool pressed_a_ = false;
};
} // namespace hand

} // namespace tlc
