// SPDX-License-Identifier: GPL-3.0-or-later
#include "draw_page.h"

#include <algorithm>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <utility>

#include "canvas.h"

namespace tlc {
namespace {

using brush::Tile;
using pad::Key;
using pad::Ms;
using pad::Owner;
using pad::Us;
using pad::Verdict;
using Canvas = GameArt::Canvas;

constexpr const char* Prefix = "module:tlc:draw:";
constexpr pad::Screens Drawing = pad::In(Screen::Drawing, Screen::DrawAimed);
// Ours, to be measured.
constexpr Us NoPicture = 2500 * Ms;  // none showed the screen for so long: nothing is allowed any more
constexpr Us Recent = 700 * Ms;      // two pictures alike, the last one that recent: no stroke under way
constexpr Us CalmLimit = 2500 * Ms;  // a stroke under way is waited for so long
constexpr Us SmallAfter = 1200 * Ms; // then what moves no more than the game's own cursor is let through
constexpr int CursorSide = 132;
constexpr Us ArriveLimit = 1800 * Ms;
constexpr Us Settle = 120 * Ms;      // after a key, before the picture is believed
constexpr int MostRounds = 4;
constexpr std::size_t MostQueued = 4;

std::string Name(const char* stem, std::size_t i) { return std::string("draw.") + stem + std::to_string(i); }

} // namespace

bool DrawPage::Live() const { return last_.mode != brush::Mode::None && now_ - live_at_ <= NoPicture; }

// [MII] Film: the bar stays lit under an open panel of options, which hides the colours. Nothing then.
bool DrawPage::Covered() const {
    return last_.mode == brush::Mode::Artist && std::ranges::all_of(last_.slots, [](auto t) { return t == Tile::Unread; });
}

bool DrawPage::Can(bool slot, std::size_t which) const {
    if (!Live() || Covered() || (last_.mode == brush::Mode::Simple ? slot || !SimpleTools : !ArtistTools))
        return false;
    const auto tile = slot ? last_.slots[which] : last_.tools[which];
    return tile != Tile::Unread && tile != Tile::Pale;
}

void DrawPage::Look(const std::uint8_t* frame, std::uint64_t sample, std::int64_t asked_at) {
    sight_ = brush::SightOf({frame, 1});
    sample_ = sample;
    asked_at_ = asked_at;
    if (sight_.mode == brush::Mode::None)
        return;
    changed_ = last_.mode == sight_.mode ? brush::Changed(last_, sight_) : CursorSide + 1;
    last_ = sight_;
    live_at_ = asked_at;
    if (!fetch_)
        return;
    const auto place = sight_.Aimed(fetch_->slot);
    if (place != fetch_->target)
        fetch_->aimed = false;
    else if (fetch_->pushed && fetch_->from != fetch_->target) // it was not there, our cross brought it
        fetch_->aimed = true;
}

void DrawPage::Aim(pad::Picture& picture) const {
    if (picture.screen == Screen::Drawing && picture.sample == sample_ && sight_.mode != brush::Mode::None && fetch_ && fetch_->aimed)
        picture.screen = Screen::DrawAimed;
}

// The cross from one place of the row to the wanted one, after the key of the row if `open`; then a look.
std::vector<pad::Step> DrawPage::Walk(std::optional<std::size_t> from, bool open) {
    auto& f = *fetch_;
    std::vector<pad::Step> steps;
    if (open)
        steps.push_back(pad::Tap(f.slot ? Key::Y : Key::X, Drawing)), f.opened = true;
    if (from) {
        int by = int(f.target) - int(*from);
        if (by == 0) // it must be seen to answer: one aside, and back after the next look
            by = f.target ? -1 : 1, f.aside = f.target + std::size_t(by);
        else
            f.aside.reset();
        const Key key = f.slot ? (by < 0 ? Key::Up : Key::Down) : (by < 0 ? Key::Left : Key::Right);
        steps.insert(steps.end(), std::size_t(std::abs(by)), pad::Tap(key, Drawing));
        f.pushed = true;
    }
    f.from = sight_.Aimed(f.slot);
    f.aimed = false;
    steps.push_back(pad::Ask([this](const pad::Picture&, pad::Driver& pad) { return Arrive(pad); }, Drawing, ArriveLimit, Settle));
    return steps;
}

std::vector<pad::Step> DrawPage::Begin() {
    const bool slot = fetch_->slot;
    if (const auto place = sight_.Aimed(slot))
        return Walk(place, false);
    // It stands on what is in use, where it cannot be seen, or it is not in this row. If it may still be there, the
    // cross alone first: the key of the row would open the settings of what is in use.
    const auto active = sight_.Active(slot);
    return Walk(active, !(active && inside_[slot]));
}

Verdict DrawPage::Calm(const pad::Picture& picture, pad::Driver& pad) {
    if (!fetch_)
        return Verdict::Stop;
    if (changed_ > 0 && (changed_ > CursorSide || picture.asked_at - fetch_->began < SmallAfter))
        return Verdict::Wait; // the hand above is drawing
    return pad.Then(Owner::Draw, Begin()) ? Verdict::Next : Verdict::Stop;
}

Verdict DrawPage::Arrive(pad::Driver& pad) {
    if (!fetch_ || changed_ > CursorSide) // a stroke has begun
        return Verdict::Stop;
    auto& f = *fetch_;
    if (f.aimed) {
        const auto taken = [this](const pad::Picture&, pad::Driver&) {
            return fetch_ && sight_.Active(fetch_->slot) == fetch_->target ? Verdict::Done : Verdict::Wait;
        };
        return pad.Then(Owner::Draw, {pad::Tap(Key::A, pad::In(Screen::DrawAimed)), pad::Ask(taken, Drawing, ArriveLimit, Settle)})
                   ? Verdict::Next
                   : Verdict::Stop;
    }
    const auto place = sight_.Aimed(f.slot);
    const auto active = sight_.Active(f.slot);
    if (++f.rounds > MostRounds)
        return Verdict::Stop;
    if (!place && f.aside && f.aside == active) // brought onto what is in use, where it cannot be seen
        return pad.Then(Owner::Draw, Walk(active, false)) ? Verdict::Next : Verdict::Stop;
    if (!place && f.opened) // the key of the row did not do what was expected: never twice
        return Verdict::Stop;
    return pad.Then(Owner::Draw, place ? Walk(place, false) : Walk(active, true)) ? Verdict::Next : Verdict::Stop;
}

bool DrawPage::Past(PageTick& tick, bool redo) {
    auto* pad = tick.Pad();
    const auto tile = redo ? last_.redo : last_.undo;
    if (!pad || !Live() || Covered() || fetch_ || (tile != Tile::Plain && tile != Tile::Aimed))
        return false;
    // A single key, at once, and several in a row: nothing opens, even under a stroke.
    const auto tap = pad::Tap(redo ? Key::R : Key::L, Drawing);
    if (pad->Running() == Owner::Draw)
        return pad->Left() < MostQueued && pad->Then(Owner::Draw, {tap});
    return pad->Start(Owner::Draw, tick.now, tick.now, {tap});
}

bool DrawPage::Take(PageTick& tick, bool slot, std::int64_t which) {
    auto* pad = tick.Pad();
    if (which < 0 || std::size_t(which) >= (slot ? brush::Slots : brush::Tools) || !pad || !Can(slot, std::size_t(which)))
        return false;
    const auto target = std::size_t(which);
    if (fetch_ ? fetch_->slot == slot && fetch_->target == target : last_.Active(slot) == target) // on its way, or in use
        return tick.Same(), true;
    if (fetch_)
        inside_[fetch_->slot] = true;
    const auto before = std::exchange(fetch_, Fetch{.slot = slot, .target = target, .began = tick.now});
    const bool calm = changed_ == 0 && sight_.mode != brush::Mode::None && tick.now - asked_at_ <= Recent;
    auto steps = calm ? Begin()
                      : std::vector{pad::Ask([this](const pad::Picture& p, pad::Driver& d) { return Calm(p, d); }, Drawing, CalmLimit)};
    if (pad->Start(Owner::Draw, tick.now, tick.now, std::move(steps))) {
        end_ = pad->Last().serial; // the plan it took the place of has ended
        return true;
    }
    fetch_ = before;
    return false;
}

bool DrawPage::Act(PageTick& tick, std::string_view action, std::int64_t argument) {
    now_ = tick.now;
    if (action == "draw_past")
        return (argument == 0 || argument == 1) && Past(tick, argument == 1);
    if (action == "draw_tool")
        return Take(tick, false, argument);
    if (action == "draw_slot")
        return Take(tick, true, argument);
    return false;
}

void DrawPage::Judge(PageTick& tick) {
    const auto* pad = tick.Pad();
    if (!fetch_ || !pad || pad->Last().serial == end_)
        return;
    end_ = pad->Last().serial;
    // A tool taken gives the hand back to the canvas; a colour may keep it, and a plan cut short leaves it anywhere.
    inside_[fetch_->slot] = fetch_->slot || pad->Last().why != pad::Why::Done;
    fetch_.reset();
}

void DrawPage::Publish(PageTick& tick) {
    now_ = tick.now;
    looking_ = tick.shown;
    Judge(tick);
    const bool live = Live() && tick.Pad();
    const bool there = last_.mode != brush::Mode::None;
    const bool artist = ArtistTools && last_.mode == brush::Mode::Artist;
    const bool slots = artist && std::ranges::any_of(last_.slots, [](auto t) { return t != Tile::Unread; });

    std::array<std::string, Pictures> want;
    // What is asked for wears the game's highlight until it is in use.
    const auto state = [&](Tile seen, bool wanted) {
        return std::to_string(int(wanted                 ? Tile::Aimed
                                  : seen == Tile::Active ? Tile::Active
                                  : live && seen != Tile::Unread && seen != Tile::Pale ? Tile::Plain
                                                                                        : Tile::Pale)) +
               tick.Tag();
    };
    const auto wanted = [&](bool slot, std::size_t i) { return fetch_ && fetch_->slot == slot && fetch_->target == i; };
    for (std::size_t i = 0; artist && i < brush::Tools; ++i)
        want[i] = std::string(Prefix) + "tool:" + std::to_string(i) + ":" + state(last_.tools[i], wanted(false, i));
    for (std::size_t i = 0; slots && i < brush::Slots; ++i) {
        char colour[8] = "none";
        if (last_.colours[i])
            std::snprintf(colour, sizeof colour, "%06x", unsigned(*last_.colours[i] & 0xFFFFFF));
        want[brush::Tools + i] = std::string(Prefix) + "slot:" + colour + ":" + state(last_.slots[i], wanted(true, i));
    }
    for (std::size_t i = 0; there && i < 2; ++i)
        want[brush::Tools + brush::Slots + i] =
            std::string(Prefix) + "past:" + std::to_string(i) + ":" + state(i ? last_.redo : last_.undo, false);

    opening_.clear();
    loaded_ = true;
    std::size_t ahead = 0;
    for (std::size_t i = 0; i < Pictures; ++i) { // the old picture stays until the new one has come
        if (want[i] != shown_[i]) {
            if (want[i].empty() || shown_[i].empty() || tick.Here(want[i]))
                shown_[i] = want[i];
            else
                tick.Text(Name("a", ahead++).c_str(), want[i]);
        }
        if (want[i].empty())
            continue;
        opening_.push_back(want[i]);
        loaded_ &= tick.Here(want[i]);
        tick.Text((i < brush::Tools                  ? Name("t", i)
                   : i < brush::Tools + brush::Slots ? Name("s", i - brush::Tools)
                                                     : Name("p", i - brush::Tools - brush::Slots))
                      .c_str(),
                  shown_[i]);
    }
    tick.I64("draw.ahead", std::int64_t(ahead));
    tick.I64("draw.tools", artist);
    tick.I64("draw.slots", slots);
    tick.I64("draw.past", there);
}

// ------------------------------------------------------------------------------------------------- asset worker

namespace {

constexpr int ToolSide = 220, SlotWidth = 132, SlotHeight = 116, PastSide = 240;

// A mask, `side` pixels for its longer side, four samples a pixel.
void Mark(Canvas& c, const Mask& m, float cx, float cy, float side, const draw::Colour& colour, bool mirror = false) {
    const float k = float(std::max(m.width, m.height)) / side, w = float(m.width) / k, h = float(m.height) / k;
    c.Paint(cx - w / 2, cy - h / 2, w, h, [&](float x, float y, draw::Colour& out) {
        out = colour;
        float sum = 0;
        for (const float dy : {-.25f, .25f})
            for (const float dx : {-.25f, .25f}) {
                const float u = (x + dx - cx) * (mirror ? -k : k) + float(m.width) / 2, v = (y + dy - cy) * k + float(m.height) / 2;
                if (u >= 0 && v >= 0 && u < float(m.width) && v < float(m.height))
                    sum += m.At(u, v);
            }
        return sum / 4;
    });
}
// The colours of the game's tiles, as draw_sight.cpp reads them.
draw::Colour GroundOf(Tile tile) {
    return tile == Tile::Active  ? draw::Seen(0xFF8000)
           : tile == Tile::Aimed ? draw::Seen(0xFFE98A)
           : tile == Tile::Pale  ? draw::Raw(255, 255, 255, 50)
                                 : draw::Colour(draw::White);
}
draw::Colour InkOf(Tile tile) {
    draw::Colour ink = draw::Ink;
    if (tile == Tile::Pale)
        ink.a = 50 / 255.f;
    return ink;
}

} // namespace

std::optional<Picture> DrawPage::Draw(const PageDraw& page, const std::string& rest) {
    const auto a = rest.find(':'), b = rest.rfind(':');
    if (a == std::string::npos || b == a || b + 2 != rest.size() || rest[b + 1] < '1' || rest[b + 1] > '4')
        return std::nullopt;
    const auto kind = rest.substr(0, a), what = rest.substr(a + 1, b - a - 1);
    const auto tile = Tile(rest[b + 1] - '0');
    const auto load = [&](std::vector<Mask>& into, const char* layout, const std::vector<std::string>& names) {
        if (into.empty())
            if (auto masks = LayoutMasks(page.Rom(), layout, names))
                into = std::move(*masks);
        return !into.empty();
    };
    if (kind == "tool") { // the pen is the only icon the button's own file holds
        if (what.size() != 1 || what[0] < '0' || what[0] > '9' || !load(tiles_, "Button_UETool_00", {"BtnUETool_00^s", "UGCEditor_Icon01^d"}) ||
            !load(icons_, "UGCEditor_DrawSpace_00",
                  {"UGCEditor_Icon09^d", "UGCEditor_Icon05^d", "UGCEditor_Icon07^d", "UGCEditor_Icon03^d", "UGCEditor_Icon06^d",
                   "UGCEditor_Icon02^d", "UGCEditor_Icon00^d", "UGCEditor_Icon04^d", "UGCEditor_Icon08^d"}))
            return std::nullopt;
        const auto tool = std::size_t(what[0] - '0'), pen = std::size_t(brush::Tool::Pen);
        Canvas c{page.Art(), ToolSide, ToolSide};
        constexpr float M = ToolSide / 2.f;
        if (tile != Tile::Pale)
            Mark(c, tiles_[0], M, M + 4, ToolSide - 10, draw::Shadow);
        Mark(c, tiles_[0], M, M - 3, ToolSide - 10, GroundOf(tile));
        Mark(c, tool == pen ? tiles_[1] : icons_[tool - (tool > pen)], M, M - 8, 170, InkOf(tile));
        return c.Finish();
    }
    if (kind == "past") {
        std::vector<Mask> masks;
        const bool redo = what == "1";
        if ((what != "0" && !redo) ||
            !load(masks, "Button_UEUnDo_00", {redo ? "BtnUEUnDoR_00^s" : "BtnUEUnDoL_00^s", "UGCEditor_IconUndo^d"}))
            return std::nullopt;
        Canvas c{page.Art(), PastSide, PastSide};
        constexpr float M = PastSide / 2.f;
        if (tile != Tile::Pale)
            Mark(c, masks[0], M, M + 4, PastSide - 10, draw::Shadow);
        Mark(c, masks[0], M, M - 3, PastSide - 10, GroundOf(tile));
        Mark(c, masks[1], M + (redo ? -9.f : 8.f), M - 3, 180, InkOf(tile), redo);
        return c.Finish();
    }
    if (kind != "slot" || !load(rings_, "Button_UEColor_01", {"BtnUEColor_00^s", "BtnUEColor_02^s"}))
        return std::nullopt;
    std::uint32_t rgb = 0;
    const auto* end = what.data() + what.size();
    const bool known = what != "none";
    if (known && (what.size() != 6 || std::from_chars(what.data(), end, rgb, 16).ptr != end))
        return std::nullopt;
    Canvas c{page.Art(), SlotWidth, SlotHeight};
    constexpr float X = SlotWidth / 2.f, Y = SlotHeight / 2.f - 2;
    if (tile != Tile::Pale)
        Mark(c, rings_[0], X, Y + 5, 122, draw::Shadow);
    if (known)
        Mark(c, rings_[1], X, Y, 122, draw::Seen(rgb, tile == Tile::Pale ? .35f : 1.f));
    Mark(c, rings_[0], X, Y, 122, GroundOf(tile));
    return c.Finish();
}

} // namespace tlc
