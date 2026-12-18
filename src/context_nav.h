// SPDX-License-Identifier: GPL-3.0-or-later
// Which page the bottom screen shows: the player's tabs, what the game is doing, the lock.
// Pure: no Eden, no clock, no drawing. One Step() per tick, in microseconds.
//
// The host only turns a page on an edge of a published number, and holds that edge while a finger is
// down (eden-duo mod_pages.cpp:37-117); it has no query that says "a finger is down". So an automatic
// turn is asked for during ONE tick: if "__page" has not followed at the next tick a finger is there,
// the request is withdrawn (nothing is left pending) and counts as a touch.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "screen_context.h"

namespace tlc::nav {

using Us = std::int64_t;
inline constexpr Us Ms = 1000;

// Our numbers of the pages ("nav.tab", page_binds of the manifest). The tabs first; the logo is the
// first page of the manifest all the same.
enum Page : int { Island, Residents, Relations, Items, Build, Shop, Workshop, News, Journal /* [JOURNAL] */, Draw /* [DESSIN] */, Mii /* [MII] */, Logo, PageCount };
inline constexpr int TabCount = 4;
inline constexpr int NoPage = -1; // of a context that is followed, but turns nothing

// Ours, all of them: to be tuned on the console.
struct Tuning {
    Us leave = 600 * Ms;   // "no context" must last this long: covers a menu's own fades
    int leave_readings = 2;
    Us quiet = 1500 * Ms;  // never under a hand: after the last action of the player
    Us gap = 500 * Ms;     // no tick for so long (second screen hidden): start counting again
};

// What the game's picture says. `kind` 0: the game shows a screen that is no context. The absence of a
// Claim (nullopt) is "unknown", never 0.
struct Claim {
    int kind = 0;
    int page = 0;             // the page for it, or NoPage
    int readings = 1;         // so many different pictures before it counts
    Us enter = 0;             // and it must last this long
    Us unknown_hold = 0;      // unreadable for so long: as if it had ended. 0: never
    std::uint64_t sample = 0; // changes with each new picture: an old one seen twice is one reading
    std::uint32_t subject = 0; // whom it is about, in one and the same context (the slot of a resident)
    bool sure = false;         // kind 0: no second reading, no wait (doorway.h)
};

class ContextNav {
public:
    constexpr explicit ContextNav(Tuning t = {}) : t_(t) {}

    // The page after the logo, or one turned without us: not a touch of the player.
    constexpr void Start(int page) {
        asked_.reset(), wanted_.reset();
        at_ = page;
        by_context_ = false;
        if (page < TabCount)
            home_ = page;
    }
    // The player asked for a page (a tab, a button...). Always obeyed, locked or not.
    constexpr void Tab(Us now, int page) {
        Touched(now);
        Start(page);
        // Leaving the page of the context under way: not again until that context has ended. Opened by
        // hand, the end of the context still returns.
        if (kind_) {
            dismissed_ = page != page_;
            by_context_ = !dismissed_;
        }
    }
    // The player chose what the page shows: it is theirs now, and the context under way changes it no more.
    constexpr void Keep() {
        if (at_ < TabCount)
            home_ = at_;
        by_context_ = false;
        dismissed_ = kind_ != 0;
    }
    // Any other action of the player on the companion.
    constexpr void Touched(Us now) { touched_ = now; }

    // `shown`: the host's "__page", if it says. `locked`: the persisted flag. `finger`: one is known to
    // be down ("@view_touch_down:<id>" of the maps). `covered`: the wave hides the page (page_wave.h); until then
    // a turn is only wanted (Wanted). Returns the page to publish.
    constexpr int Step(Us now, const std::optional<Claim>& claim, std::optional<int> shown, bool locked, bool finger = false,
                       bool covered = true) {
        const bool resumed = last_ && now - *last_ > t_.gap;
        last_ = now;
        turned_ = false;
        wanted_.reset();
        if (finger)
            Touched(now);
        if (asked_) { // the turn asked for at the previous tick
            if (shown.value_or(*asked_) == *asked_) {
                at_ = *asked_;
                by_context_ = asked_for_; // a tab too, when a context asked for it: it gives way to the player's own
                turned_ = true;
            } else {
                Touched(now); // a finger held it
            }
            asked_.reset();
        }
        Follow(now, claim, resumed);
        held_ = locked || (touched_ && now - *touched_ < t_.quiet);
        if (held_)
            return at_;
        const bool turns = kind_ && page_ != NoPage;
        const int want = turns && !dismissed_ ? page_ : by_context_ && !turns ? home_ : at_;
        if (want == at_) {
            by_context_ |= kind_ && at_ == page_;
            return at_;
        }
        wanted_ = want;
        if (!covered)
            return at_;
        asked_ = want;
        asked_for_ = turns && want == page_;
        return want;
    }

    constexpr int Page() const { return at_; }
    constexpr int Home() const { return home_; }      // the player's last tab
    constexpr int Context() const { return kind_; }   // settled, 0: none
    constexpr bool Dismissed() const { return dismissed_; }
    // Whom the page shown follows; nullopt: the page is not that context's, or the player has the hand.
    constexpr std::optional<std::uint32_t> Subject(int page) const {
        return kind_ && page_ == page && at_ == page && by_context_ && !dismissed_ ? std::optional{subject_} : std::nullopt;
    }
    constexpr bool Held() const { return held_; } // the last Step: the lock, or a hand, kept everything as it is
    constexpr bool Asking() const { return asked_.has_value(); }
    // The page the last Step would turn to, or has asked for.
    constexpr std::optional<int> Wanted() const { return wanted_; }
    constexpr bool Turned() const { return turned_; } // the last Step saw its request obeyed
    constexpr bool Doubting() const { return candidate_.has_value(); } // a reading waits for its second

private:
    // The settled context, from readings that may flicker, be late or be missing.
    constexpr void Follow(Us now, const std::optional<Claim>& claim, bool resumed) {
        if (resumed) {
            candidate_.reset();
            unknown_.reset();
        }
        if (!claim) {
            candidate_.reset();
            if (!unknown_)
                unknown_ = now;
            if (kind_ && hold_ && now - *unknown_ >= hold_)
                Settle({});
            return;
        }
        unknown_.reset();
        if (claim->kind == kind_) {
            candidate_.reset();
            if (kind_ && page_ == NoPage) // it had nothing to say, and now it has (a save has been read)
                page_ = claim->page;
            if (claim->subject != subject_) { // the player's refusal was for the one before
                subject_ = claim->subject;
                dismissed_ = false;
            }
            return;
        }
        if (!candidate_ || candidate_->kind != claim->kind) {
            candidate_ = claim;
            since_ = now;
            readings_ = 1;
        } else if (candidate_->sample != claim->sample) {
            candidate_ = claim;
            ++readings_;
        }
        if (claim->sure ||
            (readings_ >= (claim->kind ? claim->readings : t_.leave_readings) && now - since_ >= (claim->kind ? claim->enter : t_.leave)))
            Settle(*claim);
    }
    constexpr void Settle(const Claim& c) {
        kind_ = c.kind;
        hold_ = c.unknown_hold;
        if (kind_)
            page_ = c.page, subject_ = c.subject;
        dismissed_ = false; // another context, or none: the player's refusal was for the one that ended
        candidate_.reset();
    }

    Tuning t_;
    int at_ = Island, home_ = Island;
    bool by_context_ = false, dismissed_ = false, turned_ = false, asked_for_ = false, held_ = false;
    std::uint32_t subject_ = 0;
    int kind_ = 0, page_ = 0;
    Us hold_ = 0;
    std::optional<Claim> candidate_;
    Us since_ = 0;
    int readings_ = 0;
    std::optional<Us> unknown_, touched_, last_;
    std::optional<int> asked_, wanted_;
};

// The workshop's paper is the Mii editor's too, and no second sign is proven: its page never opens by
// itself. True once a witness's frames give one.
inline constexpr bool WorkshopOpensAlone = false;
// Ours. Building: two readings (two pictures, 0.5 s apart), then for as long as no screen says it is over:
// a purchase or a fade may hide its signs for long. A shop: its band, its paper and its wallet are enough at
// once; a question over it or a gift being given may hide them for long.
inline constexpr Us BuildEnter = 150 * Ms, ShopHold = 30'000 * Ms;
inline constexpr Us NewsHold = 30'000 * Ms; // [NEWS] ours
inline constexpr Us MiiHold = 30'000 * Ms;  // [MII] ours: a dialog, the profile, the make-up's own transitions
inline constexpr Us DrawHold = 30'000 * Ms; // [DESSIN] ours: a dialog, the drawing full screen

// What a screen of the game asks for; nullopt: it says nothing.
constexpr std::optional<Claim> ClaimOf(Screen s, std::uint64_t sample) {
    const int kind = int(s) + 1;
    if (s == Screen::Building)
        return Claim{kind, Build, 2, BuildEnter, 0, sample};
    // The shop where one builds: the island itself, with what is on sale to place. The treasures and the player's
    // creations: nothing the companion knows helps there, the player's tab stays.
    if (IsShop(s))
        return Claim{kind, s == Screen::ShopBuilding ? Build : s == Screen::ShopGoods || s == Screen::ShopTreasure ? NoPage : Shop,
                     1, 0, ShopHold, sample};
    // [NEWS] From the studio to the reports and back, one context; between them, a wipe or a full picture says nothing.
    if (s == Screen::News)
        return Claim{kind, News, 1, 0, NewsHold, sample};
    if (s == Screen::Drawing) // [DESSIN]
        return Claim{kind, Draw, 2, BuildEnter, DrawHold, sample};
    if (s == Screen::MiiEditor) // [MII]
        return Claim{kind, Mii, 2, BuildEnter, MiiHold, sample};
    if (s == Screen::Workshop && WorkshopOpensAlone)
        return Claim{kind, Workshop, 2, BuildEnter, ShopHold, sample};
    if (s == Screen::Island || s == Screen::XMenu || s == Screen::Residents) // seen in real captures
        return Claim{0, 0, 1, 0, 0, sample};
    return std::nullopt;
}
// The screen of a settled context (ContextNav::Context); Unknown: none.
constexpr Screen ScreenOfContext(int kind) {
    return kind > 0 ? Screen(kind - 1) : Screen::Unknown;
}

// When to ask the host for the next copy of the game's picture. Its limit: two copies per second
// (eden-duo). One copy serves the pages and the portraits. From one request to the next:
struct LookPace {
    static constexpr Us Normal = 600 * Ms; // ours
    static constexpr Us Sure = 520 * Ms;   // a first reading waits for its second; a door may open. Even: two together would leave a second without any
    static constexpr Us Dark = 100 * Ms;    // ours: no picture of the game yet, and the logo waits for the first
    static constexpr Us Slow = 2000 * Ms;  // nothing will turn, or nothing to see
    static constexpr int Failures = 5;     // in a row: the game is not in 1920 x 1080
    static constexpr Us After(bool doubting, bool locked, bool list_open, int failures) {
        if (failures >= Failures)
            return Slow;
        if (list_open)
            return Sure; // the portraits, whatever the lock
        return locked ? Slow : doubting ? Sure : Normal;
    }
};

} // namespace tlc::nav
