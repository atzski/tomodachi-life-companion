// SPDX-License-Identifier: GPL-3.0-or-later
#include "mii_list.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace tlc::mii_list {
namespace {

constexpr int Half = 123, Top = NameY - 22, Height = 50; // T_Text_00: 245 x 45, and the tail of its letters
constexpr int LeastInk = 20;                             // pixels, as on a resident's card
constexpr int LeastPaper = 2 * Half * Height / 2;        // half of the name's box at least
constexpr std::array<int, 3> Amber{255, 184, 0};         // capture: #FFB800

bool IsInk(const std::uint8_t* p) { // #002240 and its edges (name_match.cpp)
    return p[0] < 40 && std::abs(p[1] - 34) < 26 && std::abs(p[2] - 64) < 30;
}
bool IsAmber(const std::uint8_t* p) {
    return p[0] >= 250 && std::abs(p[1] - Amber[1]) <= 8 && p[2] <= 12;
}
bool IsPaper(const std::uint8_t* p) { return p[0] >= 250 && p[1] >= 215 && p[2] >= 170 && p[2] <= 215; }
// How much of a pixel is letters, from the channel where they and the paper are furthest apart: the paper is red 254 or
// 255, the ink 0; the paper is blue 202, 186 in its drawings (capture), the amber 0. The game blends in linear light.
std::array<std::uint8_t, 256> CoverTable(double paper) {
    const auto linear = [](double v) { return std::pow((v / 255 + 0.055) / 1.055, 2.4); };
    std::array<std::uint8_t, 256> t{};
    for (std::size_t i = 0; i < t.size(); ++i)
        t[i] = std::uint8_t(std::lround(255 * std::clamp((linear(paper) - linear(double(i))) / (linear(paper) - linear(0)), 0.0, 1.0)));
    return t;
}

constexpr int ColumnOf(int place) { return (place % Columns + Columns) % Columns; }
constexpr int PageOf(int place) { return (place - ColumnOf(place)) / Columns; }

} // namespace

std::optional<Label> FindName(const std::uint8_t* frame) {
    const auto at = [&](int x, int y) { return frame + (std::size_t(y) * 1920 + std::size_t(x)) * 4; };
    // Two names at once (film of 2026-12-17): the one under the hand in ink, the one the game follows in amber. Alone, the
    // amber one is under the hand.
    std::optional<int> inked, followed;
    for (int c = 0; c < Columns; ++c) {
        const int middle = FirstX + c * StepX;
        int ink = 0, amber = 0, paper = 0;
        for (int y = Top; y < Top + Height; ++y)
            for (int x = middle - Half; x < middle + Half; ++x)
                ink += IsInk(at(x, y)), amber += IsAmber(at(x, y)), paper += IsPaper(at(x, y));
        if (paper < LeastPaper)
            return std::nullopt; // the whole row lies on it
        if (ink < LeastInk && amber < LeastInk)
            continue;
        auto& one = ink >= LeastInk ? inked : followed;
        if (one || (ink >= LeastInk && amber >= LeastInk)) // the hand between two, or something else on that paper
            return std::nullopt;
        one = c;
    }
    if (!inked && !followed)
        return std::nullopt;
    std::optional<Label> out{Label{inked.value_or(followed.value_or(0)), !inked, {2 * Half, Height, {}, {}}}};
    static const auto ink = CoverTable(254), amber = CoverTable(202);
    const int left = FirstX + out->column * StepX - Half;
    out->name.r.reserve(std::size_t(2 * Half) * Height);
    for (int y = Top; y < Top + Height; ++y)
        for (int x = left; x < left + 2 * Half; ++x)
            out->name.r.push_back(out->chosen ? amber[at(x, y)[2]] : ink[at(x, y)[0]]);
    return out;
}

std::optional<std::size_t> WhoIs(const GameArt& art, const Label& label, const std::vector<std::string>& names) {
    const auto& look = label.chosen ? ChosenName : ListName;
    if (const auto who = WhichName(art, label.name, names, look))
        return who;
    // Less sharp than expected: the nearest name all the same, if it is where the save's order puts it. Film of
    // 2026-12-17 (720p, enlarged): the right one every time, at 0.20 to 0.30, of which that film alone costs 0.16 to 0.20.
    const auto near = WhichName(art, label.name, names, {look.scale, look.width, BlurredError});
    return near && int(*near % Columns) == label.column ? near : std::nullopt;
}

Finder::Finder(std::vector<std::uint32_t> slots, std::uint32_t target, Places known)
    : slots_{std::move(slots)}, target_{target}, known_{std::move(known)}, begin_{-int(slots_.size()) - Columns},
      end_{2 * int(slots_.size()) + Columns} {}

std::optional<int> Finder::Expect(std::uint32_t slot) const {
    if (const auto it = known_.find(slot); it != known_.end())
        return it->second;
    const auto it = std::ranges::find(slots_, slot);
    return it == slots_.end() ? std::nullopt : std::optional{int(it - slots_.begin())};
}
bool Finder::Free(int place) const { return place >= begin_ && place < end_ && !been_.contains(place); }
// The nearest place not read yet, among those of the save first.
std::optional<int> Finder::Nearest(int from) const {
    const int count = int(slots_.size());
    for (const auto& [low, high] : {std::pair{0, count}, std::pair{begin_, end_}})
        for (int d = 1; d < end_ - begin_; ++d)
            for (const int p : {from + d, from - d})
                if (p >= low && p < high && Free(p))
                    return p;
    return std::nullopt;
}

Finder::Move Finder::Next(const Look& look) {
    ++looks_;
    const auto expected = look.slot ? Expect(*look.slot) : std::nullopt;
    if (at_ && look.slot && look.slot == before_.slot && look.column == before_.column) {
        // The hand has not moved: no such key here, or an end of the list.
        if (++still_ > 3)
            return last_ = {};
        if (last_.to == Move::To::Page)
            pages_ = false;
        else if (last_.by > 0)
            end_ = std::min(end_, *at_ + 1);
        else
            begin_ = std::max(begin_, *at_);
    } else {
        int place = at_ ? *at_ + (last_.to == Move::To::Page ? last_.by * Columns : last_.by) : expected.value_or(look.column);
        const auto again = std::ranges::find_if(been_, [&](const auto& b) { return look.slot && b.second == look.slot; });
        if (again != been_.end()) { // the list goes round, or stopped at its end
            if (++rounds_ > 4)
                return last_ = {};
            place = again->first;
        } else if (ColumnOf(place) != look.column) {
            // A page may open on another column; else stopped short, by an end of the list: the nearest in that column.
            const int off = ColumnOf(look.column - ColumnOf(place));
            place = !at_ || last_.to == Move::To::Page ? place - ColumnOf(place) + look.column : off * 2 > Columns ? place + off - Columns : place + off;
            if (!Free(place) && expected && ColumnOf(*expected) == look.column)
                place = *expected;
        }
        at_ = place;
    }
    been_[*at_] = look.slot;
    before_ = look;
    if (look.slot)
        known_[*look.slot] = *at_;
    if (look.slot == target_)
        return last_ = {Move::To::Them, 0};
    const auto target = Expect(target_);
    if (!target)
        return last_ = {};
    // The one read here is so many places from where we thought: so is the one we look for, perhaps.
    std::optional<int> want = *target + (expected ? *at_ - *expected : 0);
    const auto likely = [&](int place) { return Free(place) && place >= 0 && place < int(slots_.size()); };
    if (!likely(*want))
        want = likely(*target) ? target : Nearest(*at_);
    if (!want)
        return last_ = {};
    const int by = *want - *at_, pages = PageOf(*want) - PageOf(*at_);
    if (pages_ && pages != 0 && std::abs(by) > 3)
        return last_ = {Move::To::Page, pages};
    return last_ = {Move::To::Along, std::clamp(by, -MostSteps, MostSteps)};
}

std::optional<Start> StartOf(Screen seen, bool going) {
    if (seen == Screen::Island && !going)
        return Start::Place;
    const bool drawer = seen == Screen::Drawer || seen == Screen::MiiList;
    if (drawer && !going)
        return Start::Open;
    return going && (drawer || seen == Screen::Island || seen == Screen::Unknown || seen == Screen::Wipe) ? std::optional{Start::Between}
                                                                                                : std::nullopt;
}

namespace {
// They are reached: the list goes by one B, then what follows. Films (S/try4, in a room and outside): the game stays on
// them after it. One only, whatever happens: in a room a second one would leave the house. And only while the picture is
// still that list with them in amber: not the yellow screen on the way, nor a list the player has moved in.
pad::Step Leave(const std::shared_ptr<Journey>& journey, bool pressed) {
    using namespace pad;
    return Ask([journey, pressed](const pad::Picture& p, Driver& d) {
        if (p.screen == Screen::Island) {
            if (!journey->then)
                return Verdict::Done;
            return d.Then(Owner::GoTo, journey->then()) ? Verdict::Next : Verdict::Stop;
        }
        if (pressed || p.screen != Screen::MiiList || p.sample != journey->sample || !journey->look.chosen ||
            journey->look.slot != journey->target)
            return Verdict::Wait;
        return d.Then(Owner::GoTo, {Tap(Key::B, In(Screen::MiiList)), Leave(journey, true)}) ? Verdict::Next : Verdict::Stop;
    }, In(Screen::Unknown, Screen::Wipe, Screen::Drawer, Screen::MiiList, Screen::Island), pressed ? OpenLimit : TravelLimit,
       pressed ? CloseSettle : ArriveSettle);
}
} // namespace

std::vector<pad::Step> Plan(const std::shared_ptr<Journey>& journey, Start from) {
    using namespace pad;
    constexpr Screens List = In(Screen::MiiList), Drawn = In(Screen::MiiList, Screen::Drawer);
    constexpr Screens Between = In(Screen::Unknown, Screen::Wipe, Screen::Drawer, Screen::MiiList);
    constexpr Screens Place = In(Screen::Island);
    // Not there: the list is left as it was found.
    const auto close = [journey](Driver& driver) {
        if (!journey->opened)
            return Verdict::Stop;
        return driver.Then(Owner::GoTo, {Tap(Key::B, List), See(Place, Between, OpenLimit)}) ? Verdict::Next : Verdict::Stop;
    };
    const auto there = [journey](Driver& driver) {
        journey->arrived = true;
        return driver.Then(Owner::GoTo, {Leave(journey, false)}) ? Verdict::Next : Verdict::Stop;
    };
    const auto after = [journey, close, there](const pad::Picture& picture, Driver& driver) {
        if (picture.screen == Screen::Island) { // the list has gone by itself
            return there(driver);
        }
        if (picture.screen != Screen::MiiList || picture.sample != journey->sample)
            return Verdict::Wait;
        if (journey->look.chosen && journey->look.slot == journey->target)
            return there(driver);
        // Film: for two images after A, the one followed until then is alone in amber. Not a refusal yet.
        return ++journey->waits < RefusedLooks ? Verdict::Wait : close(driver);
    };
    // Looks, moves, and asks for itself again.
    struct Search {
        std::function<Verdict(const pad::Picture&, Driver&)> look;
    };
    const auto search = std::make_shared<Search>();
    // `search` holds the function and the function only a weak link to it: the steps keep it alive.
    search->look = [journey, close, after, there, weak = std::weak_ptr<Search>{search}](const pad::Picture& picture, Driver& driver) {
        const auto self = weak.lock();
        if (!self || picture.screen != Screen::MiiList || picture.sample != journey->sample)
            return Verdict::Wait;
        const auto again = [self](const pad::Picture& p, Driver& d) { return self->look(p, d); };
        journey->sure |= journey->look.slot.has_value();
        // Perhaps still on its way in: once. And not a key in a list that may be another one.
        if (journey->look.slot)
            journey->unread = 0;
        else if (++journey->unread == 1 || !(journey->opened || journey->sure))
            return Verdict::Wait;
        else if (journey->unread > MostUnread)
            return close(driver);
        if (journey->look.chosen && journey->look.slot == journey->target) {
            return there(driver);
        }
        const auto move = journey->finder.Next(journey->look);
        std::vector<pad::Step> steps;
        switch (move.to) {
        case Finder::Move::To::Them:
            steps = {Tap(Key::A, List), Ask(after, Between | Place, TravelLimit, MoveSettle)};
            break;
        case Finder::Move::To::Along:
            steps.assign(std::size_t(std::abs(move.by)), Tap(move.by > 0 ? Key::Right : Key::Left, Drawn));
            steps.push_back(Ask(again, Between, LookLimit, MoveSettle));
            break;
        case Finder::Move::To::Page:
            steps.assign(std::size_t(std::abs(move.by)), Tap(move.by > 0 ? Key::ZR : Key::ZL, Drawn, PressTicks, PageGap));
            steps.push_back(Ask(again, Between, LookLimit, PageSettle));
            break;
        case Finder::Move::To::Nowhere:
            return close(driver);
        }
        return driver.Then(Owner::GoTo, std::move(steps)) ? Verdict::Next : Verdict::Stop;
    };
    const auto first = [search](const pad::Picture& p, Driver& d) { return search->look(p, d); };
    const std::vector<pad::Step> open{Tap(Key::Y, Place), Ask(first, Between | Place, OpenLimit, OpenSettle)};
    if (from == Start::Place) {
        journey->opened = true;
        return open;
    }
    if (from == Start::Open)
        return {Ask(first, Drawn, LookLimit)};
    return {Ask([journey, first, open](const pad::Picture& p, Driver& d) {
        if (p.screen != Screen::Island)
            return first(p, d);
        journey->opened = true;
        return d.Then(Owner::GoTo, open) ? Verdict::Next : Verdict::Stop;
    }, Between | Place, OpenLimit, CloseSettle)};
}

} // namespace tlc::mii_list
