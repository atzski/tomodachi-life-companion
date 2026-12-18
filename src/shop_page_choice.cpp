// SPDX-License-Identifier: GPL-3.0-or-later
// The page "boutique" while the game shows a shop: what helps to choose (shop_choice.h). Cards of the
// residents, a counter of articles under them. One thing is chosen at a time: an article asks something of
// everyone, a resident turns the counter to them, the same touch again takes it back.
//
// The residents and the counter each have two scroll regions at the same place: the first one at rest, the second
// for an answer in another order. Back from the second, the first is where the finger had left it.
#include <algorithm>
#include <cstdio>

#include "canvas.h"
#include "shop_page.h"
#include "transitions.h"

namespace tlc {
namespace {

using namespace shop;
using namespace motion;

constexpr const char* Prefix = "module:tlc:shop:";
constexpr int FadeOut = fx::Frames(fx::ItemsOut), FadeIn = fx::Frames(fx::ItemsIn);
// Of the cards (manifest.json): it ends where the troughs of the counter's wave do; the last row stops above its crests.
constexpr int RegionTop = ListTop, RegionHeight = 660, RegionFoot = 96;
constexpr std::int64_t FacesEvery = 1'000'000;          // a portrait seen meanwhile: ours
constexpr std::size_t MostRecipes = 600;

std::string IdOf(const Ware& w) { // the same whatever colour of a room is shown
    return w.family.empty() ? w.good.key : "g" + std::to_string(w.family.front());
}
int CellWidth(const Ware& w) {
    return w.good.shelf == Shelf::RoomStyle ? WareWide : WareSide;
}
struct Row { // where the counter's cells stand
    int left, pitch, cell, width;
    std::size_t offers; // a wider gap after them; 0: none
    int At(std::size_t i) const { return left + int(i) * pitch + (offers && i >= offers ? OfferGap : 0); }
};
Row RowOf(const std::vector<Ware>& list) {
    Row r{};
    r.cell = list.empty() ? WareSide : CellWidth(list.front());
    r.pitch = r.cell + WareGap;
    // Only while the offers stand together, at the head.
    const auto n = std::size_t(std::ranges::find(list, false, &Ware::offer) - list.begin());
    const bool split = n > 0 && n < list.size() && std::none_of(list.begin() + std::ptrdiff_t(n), list.end(), [](const Ware& w) { return w.offer; });
    r.offers = split ? n : 0;
    const int all = int(list.size()) * r.pitch - WareGap + (split ? OfferGap : 0);
    r.left = all <= PageWidth - 2 * WareLeft ? (PageWidth - all) / 2 : WareLeft;
    r.width = all <= PageWidth - 2 * WareLeft ? PageWidth : all + 2 * WareLeft;
    return r;
}

// The things of `list`, as they are now, in the order of `order`.
std::vector<Ware> FollowOrder(const std::vector<Ware>& order, const std::vector<Ware>& list) {
    std::vector<Ware> out;
    for (const auto& w : order)
        if (const auto at = std::ranges::find(list, IdOf(w), IdOf); at != list.end())
            out.push_back(*at);
    return out;
}

} // namespace

int ShopPage::Turn::Alpha(std::int64_t at) const {
    const int f = FramesOf(at - since);
    return now == Still ? 255 : now == Out ? fx::At(fx::ItemsOut, f) : fx::At(fx::ItemsIn, f);
}

const std::vector<Person>& ShopPage::People() const {
    static const std::vector<Person> none;
    return view_.stock && view_.stock->people ? *view_.stock->people : none;
}
const Person* ShopPage::Chosen() const {
    const auto& people = People();
    const auto at = who_ ? std::ranges::find(people, *who_, &Person::slot) : people.end();
    return at == people.end() ? nullptr : &*at;
}
bool ShopPage::Wardrobe() const {
    const auto* who = Chosen();
    return view_.store == Store::Clothes && who && who->wardrobe;
}
const Ware* ShopPage::Touched() const {
    if (!ware_ || Wardrobe())
        return nullptr;
    const auto at = std::ranges::find(wares_, *ware_, IdOf);
    return at == wares_.end() ? nullptr : &*at;
}
bool ShopPage::Fits(std::size_t n) const {
    const int cell = view_.store == Store::Interior ? WareWide : WareSide;
    return int(n) * (cell + WareGap) - WareGap + OfferGap <= PageWidth - 2 * WareLeft;
}

std::pair<std::vector<Ware>, bool> ShopPage::NextCounter() const {
    const auto* who = Chosen();
    if (Wardrobe())
        return {WardrobeOf(*who, view_.category), true};
    if (who && view_.store != Store::Clothes) {
        auto list = WaresFor(*who, wares_, *view_.store);
        if (!Fits(list.size()))
            return {std::move(list), true};
        // Everything is on screen: each thing stays in its place.
        return {FollowOrder(wares_, list), false};
    }
    if (ware_ && counter_back_ && std::ranges::find(counter_, *ware_, IdOf) != counter_.end())
        return {FollowOrder(counter_, wares_), true}; // chosen there: it does not run away from the finger
    return {wares_, false};
}
std::pair<std::vector<std::size_t>, bool> ShopPage::NextCards() const {
    if (Scrolls(rest_.size())) {
        if (const auto* ware = Touched())
            return {OrderFor(People(), rest_, *ware, *view_.store), true};
        if (who_ && cards_back_)
            return {cards_, true};
    }
    return {rest_, false};
}

void ShopPage::Forget() {
    ware_.reset();
    who_.reset();
    tip_ = {};
    stale_ = true;
}
void ShopPage::LayChoice() {
    wares_.clear(), rest_.clear();
    counter_turn_ = cards_turn_ = {};
    if (view_.choice && view_.store && view_.stock) {
        wares_ = WaresOf(*view_.stock, *view_.store, view_.category, view_.offers);
        rest_ = OrderOf(People(), *view_.store);
        if (rest_.size() > MostPeople)
            rest_.resize(MostPeople);
        cards_back_ &= ware_ || who_;
        if (cards_.size() != rest_.size())
            cards_back_ = false;
    } else {
        cards_back_ = counter_back_ = false;
    }
    std::tie(counter_, counter_back_) = NextCounter();
    if (counter_back_)
        back_width_ = RowOf(counter_).width;
    if (ware_ && std::ranges::find(counter_, *ware_, IdOf) == counter_.end())
        ware_.reset(); // not there any more
    std::tie(cards_, cards_back_) = NextCards();
    stale_ = true;
}
void ShopPage::Retarget(std::int64_t now) {
    const auto [list, back] = NextCounter();
    if (back != counter_back_ || !std::ranges::equal(list, counter_, {}, [](const Ware& w) { return w.good.key; }, [](const Ware& w) { return w.good.key; }))
        counter_turn_ = {Turn::Out, now};
    const auto [order, behind] = NextCards();
    if (behind != cards_back_ || order != cards_)
        cards_turn_ = {Turn::Out, now};
    stale_ = true;
}

void ShopPage::Compose(PageTick& tick) {
    if (tick.now - composed_at_ >= FacesEvery || stale_) {
        std::uint64_t h = 0;
        for (const auto& p : People())
            h = (h ^ tick.FaceKey(p.slot)) * 1099511628211ull;
        stale_ |= h != faces_;
        faces_ = h;
        composed_at_ = tick.now;
    }
    if (!stale_)
        return;
    stale_ = false;
    who_keys_.clear(), who_marks_.clear(), ware_keys_.clear(), ware_marks_.clear();
    if (!view_.choice || !view_.store || !view_.stock)
        return;
    const auto store = *view_.store;
    const auto& people = People();
    const auto seat = SeatOf(cards_.size(), store);
    const auto* touched = Touched();
    const auto mark = [&](Mark m, int side) {
        return m == Mark::None ? std::string{} : Prefix + ("mark:" + std::to_string(side)) + ":" + std::to_string(int(m)) + tag_;
    };
    std::vector<std::pair<std::string, shop::Card>> asked;
    for (const auto i : cards_) {
        auto card = CardOf(people[i], store, touched, fresh_);
        char rest[80];
        std::snprintf(rest, sizeof rest, "who:%d:%d:%u:%016llx:%016llx", int(store), int(seat), unsigned(card.slot),
                      static_cast<unsigned long long>(PrintOf(card)), static_cast<unsigned long long>(tick.FaceKey(card.slot)));
        who_keys_.push_back(Prefix + std::string{rest} + tag_);
        who_marks_.push_back(mark(touched ? MarkOf(people[i], *touched, store) : Mark::None, MarkSide(seat)));
        asked.emplace_back(rest, std::move(card));
    }
    const bool wardrobe = counter_back_ && store == Store::Clothes;
    const auto* who = Chosen();
    for (const auto& w : counter_) {
        const auto m = wardrobe ? Mark::None : who ? MarkOf(*who, w, store) : MarkOf(w, store);
        ware_keys_.push_back(Prefix + std::string{m == Mark::Bad ? "ware:1:" : "ware:0:"} + w.good.key + tag_);
        ware_marks_.push_back(mark(m, TickSide));
    }
    std::scoped_lock lock{mutex_};
    if (recipes_.size() > MostRecipes)
        recipes_.clear();
    for (auto& [key, card] : asked)
        recipes_.insert_or_assign(key, std::move(card));
}

// Only what stands on the page before any scroll: the host asks for nothing else.
std::vector<std::string> ShopPage::ChoiceKeys() const {
    std::vector<std::string> out;
    if (!view_.store)
        return out;
    const auto add = [&](const std::vector<std::string>& keys, std::size_t most) {
        out.insert(out.end(), keys.begin(), keys.begin() + std::ptrdiff_t(std::min(most, keys.size())));
    };
    const auto& s = Seats[std::size_t(SeatOf(cards_.size(), *view_.store))];
    const auto row = RowOf(counter_);
    const int rows = (RegionTop + RegionHeight - s.top + s.height + s.gap - 1) / (s.height + s.gap);
    add(who_keys_, std::size_t(rows * s.columns));
    add(ware_keys_, std::size_t((PageWidth - row.left - OfferGap) / row.pitch));
    return out;
}

void ShopPage::PublishChoice(PageTick& tick, int cards_fx, int counter_fx) {
    for (auto* turn : {&counter_turn_, &cards_turn_}) {
        const int f = FramesOf(tick.now - turn->since);
        if (turn->now == Turn::Out && f >= FadeOut) {
            if (turn == &counter_turn_) {
                std::tie(counter_, counter_back_) = NextCounter();
                if (counter_back_) {
                    ++counter_back_page_;
                    back_width_ = RowOf(counter_).width;
                }
            } else {
                std::tie(cards_, cards_back_) = NextCards();
                people_back_page_ += cards_back_;
            }
            *turn = {Turn::In, tick.now};
            stale_ = true;
        } else if (turn->now == Turn::In && f >= FadeIn) {
            *turn = {};
        }
        tick.Moving(turn->now != Turn::Still);
    }
    const bool drawn = tick.art && view_.choice && view_.store && view_.stock;
    Compose(tick);
    const auto store = view_.store.value_or(Store::Food);
    const auto grid = LayOut(drawn ? cards_.size() : 0, store);
    const bool scrolls = Scrolls(cards_.size());
    char name[24];
    const auto number = [&](const char* format, std::size_t i, std::int64_t v) {
        std::snprintf(name, sizeof name, format, i);
        tick.I64(name, v);
    };
    const auto text = [&](const char* format, std::size_t i, const std::string& v) {
        std::snprintf(name, sizeof name, format, i);
        tick.Text(name, v);
    };

    // --- The residents ---
    const int people_fx = fx::Mul(std::uint8_t(cards_fx), std::uint8_t(cards_turn_.Alpha(tick.now)));
    const auto since = [&](std::int64_t at) { return fx::At(fx::ItemsIn, FramesOf(tick.now - at)); };
    tick.Alpha("shop.people_fx", people_fx);
    tick.Alpha("shop.mark_fx", fx::Mul(std::uint8_t(people_fx), since(ware_at_)));
    const auto n = drawn ? std::int64_t(cards_.size()) : 0;
    for (std::size_t s = 0; s < Seats.size(); ++s) {
        number("shop.pa%zu", s, std::size_t(grid.seat) == s && !cards_back_ ? n : 0);
        number("shop.pb%zu", s, std::size_t(grid.seat) == s && cards_back_ ? n : 0);
    }
    const bool region = drawn && grid.seat >= Seat::Small; // the small cards stand in it even when they all fit
    tick.I64("shop.people_a", region && !cards_back_);
    tick.I64("shop.people_b", region && cards_back_);
    tick.I64("shop.people_dy", grid.dy);
    tick.I64("shop.people_h", scrolls ? grid.bottom - RegionTop + RegionFoot : RegionHeight); // the last row clears the wave
    tick.I64("shop.people_page", people_page_);
    tick.I64("shop.people_back", people_back_page_);
    if (drawn) {
        const auto seat = Prefix + ("seat:" + std::to_string(int(grid.seat)));
        for (std::size_t i = 0; i < cards_.size(); ++i) {
            const bool on = who_ && People()[cards_[i]].slot == *who_ && FramesOf(tick.now - who_at_) >= ShelfLights;
            text("shop.seat%zu", i, seat + (on ? ":1" : ":0") + tag_);
            text("shop.who%zu", i, who_keys_[i]);
            if (!who_marks_[i].empty())
                text("shop.mark%zu", i, who_marks_[i]);
            number("shop.ps%zu", i, grid.shift.empty() ? 0 : grid.shift[i]);
        }
        tick.Text("shop.seat_on", seat + ":1" + tag_); // asked for ahead
    }
    tick.Moving(FramesOf(tick.now - ware_at_) <= FadeIn || FramesOf(tick.now - who_at_) <= FadeIn);

    // --- The counter ---
    const auto row = RowOf(counter_);
    const bool wide = row.cell == WareWide;
    const int wares_fx = fx::Mul(std::uint8_t(counter_fx), std::uint8_t(counter_turn_.Alpha(tick.now)));
    tick.Alpha("shop.wares_fx", wares_fx);
    tick.Alpha("shop.tick_fx", fx::Mul(std::uint8_t(wares_fx), since(who_at_)));
    const auto wares = drawn ? std::int64_t(counter_.size()) : 0;
    tick.I64("shop.ca", !wide && !counter_back_ ? wares : 0);
    tick.I64("shop.cb", !wide && counter_back_ ? wares : 0);
    tick.I64("shop.ra", wide && !counter_back_ ? wares : 0);
    tick.I64("shop.rb", wide && counter_back_ ? wares : 0);
    tick.I64("shop.counter_a", drawn && !counter_back_);
    tick.I64("shop.counter_b", drawn && counter_back_);
    tick.I64("shop.counter_w", drawn ? RowOf(wares_).width : PageWidth);
    tick.I64("shop.back_w", counter_back_ ? row.width : std::max(back_width_, PageWidth));
    tick.I64("shop.counter_page", page_);
    tick.I64("shop.back_page", counter_back_page_);
    std::optional<std::size_t> picked;
    for (std::size_t i = 0; drawn && i < counter_.size(); ++i) {
        text("shop.w%zu", i, ware_keys_[i]);
        if (!ware_marks_[i].empty())
            text("shop.wm%zu", i, ware_marks_[i]);
        number("shop.wx%zu", i, row.offers && i >= row.offers ? row.left + OfferGap : row.left);
        if (ware_ && IdOf(counter_[i]) == *ware_)
            picked = i;
    }
    const int press = FramesOf(tick.now - ware_at_);
    const bool lit = picked && counter_turn_.now != Turn::Out && press >= ShelfLights;
    tick.I64("shop.pick_ca", lit && !wide && !counter_back_);
    tick.I64("shop.pick_cb", lit && !wide && counter_back_);
    tick.I64("shop.pick_ra", lit && wide && !counter_back_);
    tick.I64("shop.pick_rb", lit && wide && counter_back_);
    tick.I64("shop.pick_x", picked ? row.At(*picked) : 0);
    tick.I64("shop.pick_s", At(ShelfPress, press));
    // What is shown is of the last save, and something may have changed since.
    tick.I64("shop.old", drawn && !fresh_ && n > 0);
    if (picked) {
        const auto key = Prefix + ("tip:" + counter_[*picked].good.key) + tag_;
        if (key != tip_key_ || counter_back_ != tip_back_) {
            tip_ = {};
            tip_key_ = key;
            tip_back_ = counter_back_;
        }
        tip_x_ = row.At(*picked) + row.cell / 2;
    }
    if (!drawn)
        tip_ = {};
    else if (!picked)
        tip_.Leave(tick.now, BalloonAlpha);
    PublishTip(tick, counter_fx);
}

// The bubble with the name, over the chosen cell. The manifest moves it with the scroll of the counter, which a
// module cannot read ("derived": shop.tip_at), and keeps it within the page: hence its width.
void ShopPage::PublishTip(PageTick& tick, int counter_fx) {
    tip_.Step(tick.now, BalloonAlpha);
    const bool wanted = ware_ && !tip_key_.empty() && view_.choice && counter_turn_.now == Turn::Still;
    if (wanted && !tip_.Live() && tick.Here(tip_key_)) {
        std::scoped_lock lock{mutex_};
        const auto rest = tip_key_.substr(std::string_view{Prefix}.size());
        if (const auto at = tip_widths_.find(rest.substr(0, rest.find('#'))); at != tip_widths_.end()) {
            tip_width_ = at->second;
            tip_.Enter(tick.now, BalloonAlpha);
        }
    }
    if (ware_ && !tip_key_.empty() && view_.choice)
        tick.Text("shop.tip", tip_key_);
    else if (tip_.Drawn())
        tick.Text("shop.tip", tip_key_);
    tick.I64("shop.has_tip", tip_.Drawn());
    tick.I64("shop.tip_live", tip_.Live());
    tick.I64("shop.tip_cx", tip_x_);
    tick.I64("shop.tip_half", tip_width_ / 2);
    tick.I64("shop.tip_back", tip_back_);
    tick.I64("shop.tip_s", tip_.Value(tick.now, BalloonScale));
    tick.Alpha("shop.tip_fx", fx::Mul(std::uint8_t(counter_fx), std::uint8_t(tip_.Value(tick.now, BalloonAlpha))));
    tick.Moving(tip_.Moving());
}

bool ShopPage::ActChoice(PageTick& tick, std::string_view action, std::int64_t argument) {
    if (!view_.choice || !tick.shown || phase_.now != Phase::Still || chosen_ != view_.store)
        return false;
    if (action == "shop_tip") { // the thing's own card, with what the game says of it
        const auto at = ware_ ? std::ranges::find(counter_, *ware_, IdOf) : counter_.end();
        if (at == counter_.end())
            return false;
        card_goods_.clear();
        for (const auto& w : counter_)
            card_goods_.push_back(w.good);
        return OpenCard(tick, false, at - counter_.begin());
    }
    if (argument < 0)
        return false;
    const auto i = std::size_t(argument);
    if (action == "shop_ware") {
        if (i >= counter_.size() || counter_turn_.now == Turn::Out)
            return false;
        const bool wardrobe = Wardrobe();
        const auto id = IdOf(counter_[i]);
        if (ware_ == id)
            ware_.reset();
        else
            ware_ = id;
        if (!wardrobe)
            who_.reset();
        ware_at_ = tick.now;
        const auto store = *view_.store;
        if (ware_ && !wardrobe && shop::GameGridOf(store) && tick.context.seen.screen == shop::ScreenOf(store)) {
            std::scoped_lock lock{mutex_};
            if (const auto& all = articles_[std::size_t(store)])
                wanted_ = Sought{store, counter_[i].good.hash, all};
        }
    } else {
        if (i >= cards_.size() || cards_turn_.now == Turn::Out)
            return false;
        const auto slot = People()[cards_[i]].slot;
        if (who_ == slot)
            who_.reset();
        else
            who_ = slot;
        ware_.reset();
        who_at_ = tick.now;
    }
    Retarget(tick.now);
    return true;
}

} // namespace tlc
