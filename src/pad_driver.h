// SPDX-License-Identifier: GPL-3.0-or-later
// The buttons the companion presses on the host's virtual pad, as the player would: a queue of steps (a key, a hold, a
// look at the game's picture), one owner at a time. Nothing is written in the game. docs: ARCHITECTURE.md, "Le bas
// commande le haut"; DECISIONS.md, D37. Pure, no dependency on Eden: module.cpp only publishes Out().
//
// How a key goes down (host: mod_state.cpp ApplyEnforceRules, mod_actions.cpp PressToken, UpdateHeldButtons): while
// "pad.on" is 1, the rules of the manifest run the action "pad.press.<key>" at every tick where "pad.<key>" is 1, and each
// run holds that key for 2 ticks. So a key published for n ticks is down for n + 1, and goes up by itself 2 ticks
// after the last one published, whatever happened to us: a stopped plan, an exception, a module destroyed.
//
// Everything here runs on the tick thread or in an action of the player, which the host never runs at once.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <optional>
#include <vector>

#include "context_nav.h" // nav::Us, nav::Ms
#include "screen_context.h"

namespace tlc::pad {

using nav::Ms;
using nav::Us;

// Plus and Minus are left out on purpose: they leave or open what the player must decide. Sticks: pushed fully; a slanted
// way is one key too.
enum class Key : std::uint8_t {
    A, B, X, Y, L, R, ZL, ZR, Up, Down, Left, Right, StickUp, StickDown, StickLeft, StickRight,
    StickUpLeft, StickUpRight, StickDownLeft, StickDownRight, Count
};
struct KeyName {
    const char *bind, *action, *token; // published name, action of the manifest, its "button"
};
const KeyName& NameOf(Key key);

// A set of screens of the game.
using Screens = std::uint32_t;
static_assert(std::size_t(Screen::Count) <= 32);
template <class... S>
constexpr Screens In(S... s) { return (0u | ... | (1u << unsigned(s))); }
inline constexpr Screens Anything = ~Screens{0};
constexpr bool Has(Screens set, Screen s) { return (set & In(s)) != 0; }

// Ours, to be measured on the console. The game reads the pad once a frame, 30 or 60 a second.
inline constexpr int PressTicks = 5; // the host's own companions use 5
inline constexpr int GapTicks = 9;   // between two presses: long enough to be two presses
inline constexpr int LeastGap = 3;   // the host holds a key 2 ticks after us
inline constexpr int MostTicks = 180; // of one hold
inline constexpr int MostViewTicks = 600; // of ZR, which only hides what is written over the scene
inline constexpr Us TouchAge = 250 * Ms;  // a plan starts with a touch that recent, or not at all
inline constexpr Us PictureAge = 1600 * Ms; // a key is pressed on a picture that recent (two copies a second at most)
inline constexpr Us Sleep = 500 * Ms;     // no tick for so long: the second screen was hidden, everything stops
inline constexpr Us StepLimit = 4000 * Ms, PlanLimit = 20'000 * Ms;

// One copy of the game's picture, read. A look only believes a copy asked for after the last key went up.
struct Picture {
    Screen screen = Screen::Unknown;
    std::uint64_t sample = 0; // changes with each copy; 0: none yet
    Us asked_at = 0;          // when the host was asked for it
};

enum class Owner : std::uint8_t { None, GoTo, Build, Gesture, Shop, Brush, Draw };
enum class Why : std::uint8_t { None, Done, GaveUp, Unexpected, TooLong, Player, Replaced, Hidden };
const char* WhyName(Why why); // for the log

enum class Verdict : std::uint8_t {
    Wait, // look at the next picture
    Next, // go on with the next step (those given to Then() first)
    Done, // the plan has done what it was for; what is left is dropped
    Stop  // give up
};

class Driver;
struct Step {
    std::optional<Key> key; // a press; else a look
    int hold = PressTicks, gap = GapTicks;
    Screens on = 0;         // press: the last picture must be one of these. Look: goes on once one of them is seen
    Screens through = Anything; // any other screen seen meanwhile ends the plan
    Us limit = StepLimit;
    Us settle = 0;          // look: pictures asked for sooner after the last key do not count (an animation)
    std::function<Verdict(const Picture&, Driver&)> check; // look: instead of `on`
};
// A short press. The screens it is allowed on, always said. A is refused outside the two places below (MayPressA).
Step Tap(Key key, Screens on, int hold = PressTicks, int gap = GapTicks);
// A long one: stops as soon as a picture shows something else.
Step Hold(Key key, Screens on, int ticks);
Step See(Screens wanted, Screens through, Us limit = StepLimit, Us settle = 0);
Step Ask(std::function<Verdict(const Picture&, Driver&)> check, Screens through, Us limit = StepLimit, Us settle = 0);
// A buys, sells, deletes or answers: it is pressed by us in the list of the Miis and while building, nowhere else.
inline constexpr Screens MayPressA = In(Screen::MiiList, Screen::Building, Screen::OnMii, Screen::MenuLine, Screen::GiftDisc,
                                        Screen::DrawAimed /* [DESSIN] */);
// In a shop, whoever asks: the cross and nothing else. The player buys.
inline constexpr Screens Shops = In(Screen::ShopFood, Screen::ShopClothes, Screen::ShopInterior, Screen::ShopGoods, Screen::ShopBuilding,
                                    Screen::ShopTreasure, Screen::ShopPaper);

class Driver {
public:
    // From an action of the player only: `touch` is when the finger acted. False: nothing starts (an old touch, no
    // step, a step that is not allowed, somebody else's plan under way). One's own plan under way is replaced.
    bool Start(Owner owner, Us touch, Us now, std::vector<Step> steps, Us limit = PlanLimit);
    // More steps: in a check, right after it; else at the end of one's own plan. False: not allowed, the plan stops.
    bool Then(Owner owner, std::vector<Step> steps);
    void Stop(Why why);           // everything goes up at the next tick
    // Every action of the player and every finger on a view: ends the plan of anyone but `by`.
    void Touched(Owner by = Owner::None);

    // Once a tick: what to publish. `seen`: the last picture read.
    void Step(Us now, const Picture& seen);
    std::optional<Key> Down() const { return down_; } // "pad.<key>" = 1 at this tick, "pad.on" = 1

    Owner Running() const { return owner_; } // None: idle
    bool Busy() const { return owner_ != Owner::None; }
    std::size_t Left() const { return steps_.size(); }
    // How the last plan ended, and whose it was; `serial` changes with each end.
    struct End {
        Owner owner = Owner::None;
        Why why = Why::None;
        std::uint32_t serial = 0;
    };
    const End& Last() const { return last_; }

private:
    static bool Allowed(const std::vector<pad::Step>& steps);
    void Finish(Why why);

    Owner owner_ = Owner::None;
    std::deque<pad::Step> steps_;
    std::vector<pad::Step> added_;
    bool checking_ = false;
    Us ends_ = 0;
    std::optional<Us> step_since_, tick_;
    std::optional<Key> down_;
    int hold_ = 0, rest_ = 0, gap_ = 0; // ticks left: of the key down, before the next one may go; after the one down
    Us up_at_ = 0;                      // when the last key went up, or the plan began
    std::uint64_t sample_ = 0;          // the last picture looked at
    End last_;
};

} // namespace tlc::pad
