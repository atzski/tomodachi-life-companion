// SPDX-License-Identifier: GPL-3.0-or-later
// What a page with its own files (build_page, shop_page, studio_page, logo_page) gets from module.cpp and
// gives it. Pure interfaces, no dependency on Eden: a test can stand in for the module
// (tests/page_test.inc). docs: ARCHITECTURE.md, "Une page dans ses propres fichiers".
//
// Three threads call a page, never two at once for the same method:
//   the tick (Publish, Act)     60 Hz, competes with the game: publish and compute little, no file, no
//                               drawing, no lock held by the others for long;
//   the asset worker (Draw)     one picture at a time, seconds allowed but everyone waits behind;
//   the save worker (Save, Work) reads the save and the companion's own files.
// What they share is the page's, under a mutex of its own held for a copy of a pointer.
#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "catalog.h"
#include "context_nav.h"
#include "game_art.h"
#include "language.h"
#include "motion.h"
#include "pad_driver.h"
#include "save_container.h"
#include "screen_context.h"

namespace tlc {

// What the game is doing, as its picture says.
struct GameContext {
    // The context the pages follow: Building or a shop, Unknown outside. It stays through what hides it
    // for a moment, and says nothing of what is on the page (the player may have opened it by hand). Unknown
    // too after the second screen was hidden, until a picture shows it again: what was open may have ended.
    Screen screen = Screen::Unknown;
    std::int64_t since = 0;       // when it settled, as PageTick::now
    Seen seen{};                  // the last picture
    std::int64_t seen_at = 0;     // when it was read; 0: none yet
    bool can_see = false;         // the host lets us look at all
    bool operator==(const GameContext&) const = default;
};

// One tick, on the tick thread. Everything published is forgotten by the host at the next tick: publish
// it all every time, with names that begin with the page's own prefix ("build.", "shop.", "studio.",
// "journal.", "logo.": the opacity of the right page is found from it).
class PageTick {
public:
    virtual void I64(const char* name, std::int64_t value) = 0;
    virtual void F64(const char* name, double value) = 0;
    virtual void Text(const char* name, const std::string& value) = 0;
    // An opacity, 0 to 255, for a tint_bind of the manifest; multiplied by the page's own (fx.<page>).
    // Its name ends with "fx" or "veil" (tools/build.py gives such images their table of tints).
    virtual void Alpha(const char* name, int alpha) = 0;
    // Something of this page moves at this tick: 60 Hz instead of 30. Not while the page is hidden.
    virtual void Moving(bool moving = true) = 0;
    // A number of the host, one tick old ("@view_zoom:<id>"...); NaN without it.
    virtual double Value(const char* name) = 0;
    // The host has had that picture (its whole key, tag included) for long enough to draw it.
    virtual bool Here(const std::string& key) const = 0;
    // "#<n>", to end the key of a picture that must not have been forgotten by the host's cache: the
    // same key is kept as long as it was sent recently. Everything after '#' is cut before Draw.
    virtual std::string Tag() const = 0;
    // The companion turns to a page (nav::Page), as a tab would.
    virtual void Open(int page) = 0;
    // The island's page, on one of its cells, as the cards of things do.
    virtual void Locate(const Position& cell) { (void)cell; }
    // [JOURNAL] The game goes to that resident (its slot), as from the map; when it cannot from where it is, their
    // sheet opens. False: they are not in the save on screen.
    virtual bool GoTo(std::uint32_t slot) { return (void)slot, false; }
    // The face of a resident (its slot) as a number, for the key of a picture that shows it: it changes when
    // the companion has seen that face. 0: never seen.
    virtual std::uint64_t FaceKey(std::uint32_t slot) const { return (void)slot, 0; }
    // [JOURNAL] Whether `name` is who has that place in the save now shown: for a page that keeps names of its own.
    virtual bool Lives(std::uint32_t slot, const std::string& name) const { return (void)slot, (void)name, true; }
    // [SOUND] In Act: what was chosen was chosen already, nothing is heard.
    virtual void Same() {}
    // Work() soon, on the save worker.
    virtual void Wake() = 0;
    // [PAD] The keys of the game's pad; null where nothing can be pressed (an old host, a test).
    virtual pad::Driver* Pad() { return nullptr; }
    virtual void Log(const char* line) = 0; // rarely, and nothing personal

    std::int64_t now = 0;     // microseconds, for motion::Card and motion::FramesOf(now - start)
    bool shown = false;       // the page is on screen
    bool coming = false;      // it is not, and is about to be: what it opens with is asked for from the page before
    bool art = false;         // the game's files are read: "ui.ready"
    bool can_build = false;   // the building page can be opened: it has an island to show
    GameContext context;
    Lang lang = DefaultLang;  // the end of a key of a picture with words that has no Tag(), which holds it
    std::uint32_t generation = 0; // of the save the companion shows; 0: none yet
    int island = 0;           // changes when PageDraw::Island() has a better picture of that save; 0: the quick one

protected:
    ~PageTick() = default;
};

// The island of the save on screen from above, without its balloons: `cell` pixels a cell from (x0, z0).
struct IslandPicture {
    std::shared_ptr<const Picture> picture;
    float x0 = 0, z0 = 0, cell = 20;
};

// A picture being drawn, on the asset worker.
class PageDraw {
public:
    virtual const GameArt& Art() const = 0;
    virtual RomReader Rom() const = 0;                       // whole files of the game
    virtual IconSource Icons() const = 0;                    // "Icon/....bntx.zs" at a size, cached
    virtual std::shared_ptr<const Catalog> Tables() const = 0; // the game's tables; null: not yet, or never
    virtual std::shared_ptr<const Messages> Words() const = 0; // the words GameArt::LoadWords reads
    virtual Lang Language() const = 0;                       // of Words(), and of our own: Say(Language(), ...)
    virtual AstcDecoder Astc() const = 0;
    // From the game's models once they are drawn, else the quick map (see PageTick::island); no picture: not yet.
    virtual IslandPicture Island() const { return {}; }
    // The portrait of a resident (its slot), null when it has not been seen yet; valid during the call.
    virtual const Picture* Face(std::uint32_t slot) const { return (void)slot, nullptr; }
    virtual bool Lives(std::uint32_t slot, const std::string& name) const { return (void)slot, (void)name, true; } // [JOURNAL]

protected:
    ~PageDraw() = default;
};

// A new save, on the save worker: valid during the call, copy what is needed.
struct PageSave {
    std::uint32_t generation = 0;
    const Island& island;
    const SaveContainer &player, &mii, &map;
    // Another file of the save by its path ("Ugc/..."), read only; nullopt: missing or unreadable.
    const std::function<std::optional<ByteVector>(const std::string& path)>& file;
    // The game wrote it a few seconds ago: the previous one was still there when we last looked, just before.
    // False for the first one, and for one found after a sleep of the console.
    bool watched = false;
};

class ContextPage {
public:
    virtual ~ContextPage() = default;
    // Every tick, shown or not, once the module runs: what the manifest's page binds.
    virtual void Publish(PageTick&) {}
    // The pictures the page opens with are there, as of the last Publish: until then the page that has just
    // been turned to shows its ground only, OpenWait() at most, microseconds (module.cpp).
    virtual bool Loaded(const PageTick&) const { return true; }
    // Those pictures, as of the last Publish: asked for ahead while the page is coming (PageTick::coming). Empty
    // ones are passed over.
    virtual std::vector<std::string> Opening() const { return {}; }
    virtual std::int64_t OpenWait() const { return 900'000; } // ours
    // [PAD] Each copy of the game's picture (1920 x 1080, RGBA; null: none came), before that tick's Publish, shown or
    // not: the number the pad's driver knows it by, and when the host was asked for it. Compute little.
    virtual void Look(const std::uint8_t* frame, std::uint64_t sample, std::int64_t asked_at) {
        (void)frame, (void)sample, (void)asked_at;
    }
    // An action of the manifest whose name begins with the page's prefix and '_' ("build_tool"): whole
    // name. Called between two ticks; false: refused.
    virtual bool Act(PageTick&, std::string_view action, std::int64_t argument) {
        (void)action, (void)argument;
        return false;
    }
    // The picture of a key "module:tlc:<prefix>:<rest>": `rest`, without what follows '#'.
    virtual std::optional<Picture> Draw(const PageDraw&, const std::string& rest) {
        (void)rest;
        return std::nullopt;
    }
    virtual void Save(const PageSave&) {}
    // [LIVE] Between two saves, on the save worker too: the Player.sav of that save with what the player owns now, null
    // when only `now` changes. `now` false: the game cannot be read any more, and what was last known stays.
    virtual void Owned(const SaveContainer* player, bool now) { (void)player, (void)now; }
    // The companion's own files, in its folder beside the portraits (created if needed, empty path: no
    // place to write): once at the start, then after each Wake(). Never the game's files nor the save's.
    virtual void Work(const std::filesystem::path& folder) { (void)folder; }
};

} // namespace tlc
