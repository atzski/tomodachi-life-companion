// SPDX-License-Identifier: GPL-3.0-or-later
// What a touch below makes the player's hand do above, beyond going to one resident (mii_list.h): the tour of those who
// have something to say, two residents brought together, one's clothes, a gift, four lines of the menu of X, the view
// without words. Plans of keys for pad_driver.h, and what they read in the game's picture first. Pure, no Eden.
//
// Nothing here buys, gives, drops, saves or answers: every plan stops before the key that would, the player's own. A key
// of consequence (A) is only pressed on a screen that Sight has just proved: OnMii, MenuLine, GiftDisc (screen_context.h).
// Where things are known from: FILM (2026-12-17, two of them, 720p), CAPTURE (1080p), TEXT (the game's own words),
// FILES (its layouts).
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <set>
#include <utility>
#include <vector>

#include "mii_list.h"
#include "pad_driver.h"

namespace tlc::gestures {

using nav::Us;

// What may start. False: not proved enough, its button is not published.
inline constexpr bool TourOn = true;      // only goes to residents
inline constexpr bool ShortcutsOn = true; // FILM: X, down, A, the builder
inline constexpr bool MeetOn = true;      // FILM: A held, the resident hangs from the hand
inline constexpr bool ClothesOn = true;   // TEXT, FILES; stops on the resident's menu, which nobody has filmed
inline constexpr bool GiveOn = true;      // FILM: X, the three discs, the list of clothes
inline constexpr bool MeetSecond = false; // TEXT only: the list of Miis with one in hand was not filmed
inline constexpr bool PhotoOn = false;    // TEXT only: ZR held was not filmed
// Choosing the thing itself in a drawer of gifts is not written: A buys what is not owned, X goes to the shop.

// --- The picture ----------------------------------------------------------------------------------------------------
// The lines of Island_Menu_00, from the top (FILES, CAPTURE). Only the four named may be asked for.
enum class Line : std::uint8_t { Residents = 1, Builder = 2, Houses = 3, Encyclopedia = 4 };
inline constexpr int MenuLines = 9, MenuY = 90;
inline constexpr float MenuStep = 112.5f;

struct Menu {
    std::optional<int> line; // the one the hand is on; nullopt: between two, or not a settled menu
    std::uint8_t icons = 0;  // bit n: line n has the icon it must have
};
enum class Foot : std::uint8_t { None, A, B }; // the first key of the footer, over the scene
Menu ReadMenu(const std::uint8_t* frame); // 1920 x 1080, RGBA; a picture of Screen::XMenu
Foot ReadFoot(const std::uint8_t* frame);
// "(hold) A: grab" in the footer: the hand is on a resident. First on the island; after "B, back" in a room (FILM).
bool ReadGrab(const std::uint8_t* frame);
bool ReadNamePlate(const std::uint8_t* frame); // the plate with the name of the resident followed, at the top
// Somebody hangs from the hand: the key Y shows two faces, X is faded (FILM). ScreenOf says Unknown there.
bool ReadCarry(const std::uint8_t* frame);
// What X opens facing a resident: three discs, the one under the hand yellow (FILM). ScreenOf says Unknown there.
enum class Gift : std::uint8_t { Food, Clothes, Treasure };
struct Discs {
    bool there = false;        // the three, with their icons
    std::optional<Gift> under; // the hand
};
Discs ReadDiscs(const std::uint8_t* frame);

// What the plans know of the last picture. One for the module, shared with the plans.
struct Sight {
    enum class Arm : std::uint8_t {
        None,
        Mii,     // Island becomes OnMii, or Carrying
        Carried, // with somebody in hand, the island is the island (MeetSecond)
        Line,    // XMenu becomes MenuLine
        Gift     // Unknown becomes GiftDisc
    } arm = Arm::None;
    Line line = Line::Builder; // Arm::Line: the one wanted
    Gift gift = Gift::Food;    // Arm::Gift: the same

    std::uint64_t sample = 0;
    Screen screen = Screen::Unknown; // before Read() changed it
    Foot foot = Foot::None;
    bool grab = false, plate = false, carry = false;
    Menu menu;
    Discs discs;

    // Each copy of the game's picture, before the driver sees it: `picture.screen` becomes one of the four screens
    // only we read, when a plan waits for it and it is there. `busy`: a plan is under way; else nothing is waited for any more.
    void Read(const std::uint8_t* frame, pad::Picture& picture, bool busy);
    void Judge(pad::Picture& picture) const; // its second half, on what has been read
    // The hand is on a resident (FILM: only then the footer says "hold A: grab"), or the camera follows one.
    bool OnSomebody() const { return screen == Screen::Island && (grab || plate); }
};
using SightPtr = std::shared_ptr<Sight>;

// Ours, to be measured on the console.
inline constexpr int GrabTicks = 60;                 // A held to grab; FILM: in hand within 1.2 s of the guide
inline constexpr int PhotoTicks = pad::MostViewTicks; // ZR held: ten seconds, or until the next touch
inline constexpr Us MenuSettle = 350 * pad::Ms, LineSettle = 120 * pad::Ms; // FILES: In, 16 frames; the hand's step
inline constexpr Us DiscSettle = 500 * pad::Ms;      // FILM: the discs are in within 0.4 s
inline constexpr Us HandLimit = 4000 * pad::Ms, TalkLimit = 8000 * pad::Ms;
inline constexpr Us TalkSettle = 900 * pad::Ms;      // facing the resident, before another key
inline constexpr Us MeetLimit = 70'000 * pad::Ms, VisitLimit = 45'000 * pad::Ms;

// --- 1. The tour of the bubbles ---------------------------------------------------------------------------------------
class Tour {
public:
    struct Person {
        std::uint32_t slot;
        std::uint64_t matter; // which bubble (MatterOf); 0: none now
    };
    struct Choice {
        std::optional<std::uint32_t> go; // nullopt: nobody left
        int left = 0;                    // others after this one
        int missed = 0;                  // nobody left: those we could not reach, to be said
        bool any = false;                // somebody has a bubble, seen or not
    };
    // From the button. `people`: everyone, in the order of the list; `after`: who is followed now, if known.
    // After "nobody left" the next touch begins again, with whoever still has a bubble in the save.
    Choice Next(const std::vector<Person>& people, std::optional<std::uint32_t> after);
    // The journey Next() asked for is over, or could not start. Not reached: offered once more, then counted as missed.
    void Ended(bool arrived, bool by_player);
    // How many are still to be seen: the number on the button.
    int Left(const std::vector<Person>& people) const;

private:
    using Key = std::pair<std::uint32_t, std::uint64_t>;
    std::set<Key> seen_, missed_;
    std::optional<Key> going_, failed_;
    std::optional<std::uint32_t> last_;
};
std::uint64_t MatterOf(const Resident& r, bool talks); // talks: thoughts::KindOf has a value

// --- 2. Two residents meet ----------------------------------------------------------------------------------------------
// Go to the first and hold A until he hangs from the hand (FILM). Then, with `second`, the list again and the other one
// (TEXT, MiiListFocusLeading_00). Never the A that lets go: FILM, it can start a scene of the game.
// Owner::GoTo; module.cpp keeps the meeting (the plan stops without it) and reads the list for Current().
struct Meeting {
    std::shared_ptr<mii_list::Journey> first, second;
    bool held = false; // in hand, read on the picture: "Y, then choose the other one"
    bool near = false; // in front of the second: "A lets go"
    const std::shared_ptr<mii_list::Journey>& Current() const { return held && second ? second : first; }
};
std::vector<pad::Step> Meet(const std::shared_ptr<Meeting>& meeting, mii_list::Start from, const SightPtr& sight,
                            bool second = MeetSecond);

// --- 3. A resident's clothes, a gift --------------------------------------------------------------------------------------
struct Sheet {
    std::optional<Gift> gift; // X, its disc, A: their list of foods, clothes or treasures. Not a key in there.
                              // nullopt: Y, the resident's menu, where "Vêtements" is (TEXT tips034, tips047)
};
// From anywhere a journey starts: go there, A (FILM: "A Parler"), then the keys above. Owner::GoTo.
std::vector<pad::Step> VisitFor(Sheet what, const std::shared_ptr<mii_list::Journey>& journey, mii_list::Start from,
                                const SightPtr& sight);
// The game already shows that resident, their name read on the card (resident_seen.h). Owner::Gesture.
std::vector<pad::Step> FacingFor(Sheet what, const SightPtr& sight, pad::Owner owner = pad::Owner::Gesture);

// --- 4. The lines of the menu ------------------------------------------------------------------------------------------------
// From the island or the open menu. nullopt: not from there; the list of houses is refused in a house, where the line is
// another one. Owner::Gesture.
std::optional<std::vector<pad::Step>> Shortcut(Line line, Screen now, const SightPtr& sight);

// --- 5. The view without words ------------------------------------------------------------------------------------------------
std::vector<pad::Step> Photo(const SightPtr& sight); // Owner::Gesture; offered while sight->OnSomebody()

} // namespace tlc::gestures
