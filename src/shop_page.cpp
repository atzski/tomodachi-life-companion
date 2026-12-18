// SPDX-License-Identifier: GPL-3.0-or-later
#include "shop_page.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <ranges>

#include "canvas.h"
#include "transitions.h"

namespace tlc {
namespace {

using namespace shop;
using namespace motion;

constexpr const char* Prefix = "module:tlc:shop:";
constexpr std::size_t MostOffers = 90; // the manifest's "repeat"; 72 pieces and 9 outfits a day
// A save is read within 5.5 s of being written (module.cpp, a look every 5 s): one that comes later than
// this after the last activity was written after it, or while it went on. Ours.
constexpr std::int64_t SaveDelay = 6'000'000;
constexpr std::int64_t AskEvery = 2'000'000; // between two tries to read the stock: ours
constexpr std::int64_t Patience = 4'000'000; // for a paper that does not come, before the rest shows: ours
constexpr std::int64_t ListPatience = 900'000; // the same for another category: ours
// Ours. No tick for so long: the second screen was hidden. No picture read for so long: nobody is looking
// (one comes every 2.6 s at worst, nav::LookPace). First tick so long after the game has started: it was played.
constexpr std::int64_t Gap = 500'000, Blind = 6'000'000;
constexpr auto LateStart = std::chrono::seconds(30);
constexpr std::size_t FirstTiles = 8;          // two rows of the widest grid: on screen before any scroll
constexpr std::int64_t Linger = 2'000'000;   // out of the shop, before the list takes the place of the help: ours
constexpr std::int64_t Aged = 3600;          // seconds: how full they are is not said of an older save (ours)
constexpr int SlideWidth = 66;               // as the card of the page of things (module.cpp)

constexpr int FadeOut = fx::Frames(fx::ItemsOut), FadeIn = fx::Frames(fx::ItemsIn);

std::string StoreKey(const char* word, Store store) {
    return std::string{Prefix} + word + ":" + std::to_string(int(store));
}
int Rows(std::size_t n, int columns) {
    return int((n + std::size_t(columns) - 1) / std::size_t(columns));
}

} // namespace

void ShopPage::Choose(Screen shop) {
    chosen_ = StoreOf(shop);
    category_ = -1;
}

bool ShopPage::Helps(Screen shop) const {
    const auto store = StoreOf(shop);
    // A stomach helps only while it is shown: without it nor any food given, the cards would say nothing.
    return store == Store::Food       ? helps_food_ || (helps_stomach_ && holds_)
           : store == Store::Clothes  ? helps_clothes_.load()
           : store == Store::Interior ? helps_rooms_.load()
                                      : false;
}

std::int64_t ShopPage::Now() const {
    const auto device = clock ? clock()
                              : std::int64_t(std::chrono::duration_cast<std::chrono::seconds>(
                                                 std::chrono::system_clock::now().time_since_epoch()).count());
    std::scoped_lock lock{mutex_};
    return device + drift_;
}

// --- Save worker ---

void ShopPage::Save(const PageSave& save) {
    auto raw = std::make_shared<const Raw>(Raw{save.generation, save.player, GatherPeople(save.island, save.mii, save.map)});
    helps_clothes_ = std::ranges::any_of(raw->people, [](const PersonRaw& p) { return p.outfit || (p.clothes && p.outfits); });
    helps_rooms_ = std::ranges::any_of(raw->people, [](const PersonRaw& p) { return p.room || p.facade; });
    helps_food_ = std::ranges::any_of(raw->people, [](const PersonRaw& p) {
        return p.given && std::ranges::find(*p.given, true) != p.given->end();
    });
    helps_stomach_ = std::ranges::any_of(raw->people, [](const PersonRaw& p) { return p.fullness.has_value(); });
    // The console's clock, seen through a save written while we watch: what the game wrote is "now", less
    // the few seconds it took to reach us. The first save says nothing: it may be days old. Ours: under
    // two minutes the two clocks are the same. Nor does one found after a sleep of the console: it was written
    // before it, at a time nobody knows; what was known stays.
    std::optional<std::int64_t> written;
    if (const auto blob = save.player.Blob("Player.LastClockSnapshot"); blob && blob->size() == 208) {
        std::uint64_t v = 0;
        for (std::size_t i = 0; i < 8; ++i)
            v |= std::uint64_t((*blob)[0x40 + i]) << (8 * i);
        if (v > 0 && v < std::uint64_t(1) << 40)
            written = std::int64_t(v);
    }
    const auto device = clock ? clock()
                              : std::int64_t(std::chrono::duration_cast<std::chrono::seconds>(
                                                 std::chrono::system_clock::now().time_since_epoch()).count());
    std::scoped_lock lock{mutex_};
    if (save.watched && written && last_saved_ && *written > *last_saved_) {
        const auto drift = *written - device;
        drift_ = drift > 120 || drift < -120 ? drift : 0;
    }
    if (written)
        last_saved_ = written;
    raw_ = std::move(raw);
    owned_now_ = false;
}

void ShopPage::Owned(const SaveContainer* player, bool now) {
    std::shared_ptr<const Raw> raw;
    {
        std::scoped_lock lock{mutex_};
        owned_now_ = now;
        raw = raw_;
    }
    if (!raw || !player)
        return;
    auto next = std::make_shared<const Raw>(Raw{raw->generation, *player, raw->people, raw->version + 1});
    std::scoped_lock lock{mutex_};
    raw_ = std::move(next);
}

// --- Asset worker ---

std::optional<Picture> ShopPage::Draw(const PageDraw& draw, const std::string& rest) {
    if (rest.starts_with("who:")) { // "who:<shop>:<seat>:<what it shows>"
        std::optional<shop::Card> card;
        {
            std::scoped_lock lock{mutex_};
            if (const auto at = recipes_.find(rest); at != recipes_.end())
                card = at->second;
        }
        if (!card || rest.size() < 8)
            return std::nullopt;
        const int store = rest[4] - '0', seat = rest[6] - '0';
        return store >= 0 && store < int(StoreCount) && seat >= 0 && seat < int(Seats.size())
                   ? artist_.Who(draw, Store(store), Seat(seat), *card)
                   : std::nullopt;
    }
    if (rest.starts_with("tip:")) {
        int width = 0;
        auto out = artist_.Tip(draw, rest.substr(4), width);
        std::scoped_lock lock{mutex_};
        if (tip_widths_.size() > 300)
            tip_widths_.clear();
        if (out)
            tip_widths_[rest] = width;
        return out;
    }
    if (!rest.starts_with("stock:"))
        return artist_.Draw(draw, rest);
    // A picture nobody sees: what asks for the stock to be read here, where the game's tables are.
    std::shared_ptr<const Raw> raw;
    {
        std::scoped_lock lock{mutex_};
        raw = raw_;
        if (raw && stock_ && stock_->generation == raw->generation && stock_version_ == raw->version && stock_lang_ == draw.Language())
            raw = nullptr; // already done
        else if (!raw)
            return std::nullopt;
    }
    if (raw) {
        const auto tables = draw.Tables();
        if (!tables)
            return std::nullopt;
        auto read = std::make_shared<shop::Stock>(*ReadStock(raw->player, *tables, draw.Rom(), raw->generation));
        read->people = std::make_shared<const std::vector<Person>>(ReadPeople(raw->people, raw->player, *tables));
        Stock stock = std::move(read);
        decltype(articles_) articles;
        for (std::size_t i = 0; i < articles.size(); ++i)
            articles[i] = std::make_shared<const std::vector<shop::Article>>(shop::ArticlesOf(*stock, *tables, shop::Store(i)));
        std::scoped_lock lock{mutex_};
        stock_ = std::move(stock);
        articles_ = std::move(articles);
        stock_lang_ = draw.Language();
        stock_version_ = raw->version;
    }
    return Picture{2, 2, std::vector<std::uint8_t>(16, 0)};
}

// --- Tick thread ---

void ShopPage::FollowGame(const PageTick& tick) {
    const auto& context = tick.context;
    // A shop that opens takes the page; another one chosen by hand meanwhile keeps it until the next.
    if (const auto store = StoreOf(context.screen); store && followed_ != std::pair{context.screen, context.since}) {
        followed_ = {context.screen, context.since};
        if (chosen_ != store) {
            chosen_ = store;
            category_ = -1;
        }
    }
    // What the player has may have changed, unless something proves it has not. Two readings in a row that say
    // nothing: one may be a fade. Over a shop, one is enough: the question before buying, the receipt.
    if (ticked_ ? tick.now - *ticked_ > Gap : std::chrono::steady_clock::now() - born_ > LateStart)
        busy_ = touched_ = tick.now;
    ticked_ = tick.now;
    if (context.seen_at && context.seen_at != read_at_) {
        read_at_ = context.seen_at;
        const auto seen = context.seen.screen;
        if (NothingDone(seen) || IsShop(seen)) {
            started_ = true, doubt_ = met_ = false;
            unsure_ = paper_seen_ = 0;
        } else {
            const bool known = seen != Screen::Unknown && seen != Screen::ShopPaper && seen != Screen::YellowMenu;
            started_ |= known;
            const bool doubt = known || IsShop(context.screen) || ++unsure_ >= 2;
            paper_seen_ = seen == Screen::ShopPaper ? paper_seen_ + 1 : 0;
            doubt_ |= doubt;
            // Over a shop, a screen that is not known is its question or its receipt; its paper alone may be a gift.
            met_ |= doubt && (known || !IsShop(context.screen) || paper_seen_ >= 2);
        }
    }
    // Before the first screen that is known, the game starts: no picture yet, or its titles.
    const bool lost = !context.can_see || tick.now - read_at_ > Blind;
    if (started_ && (doubt_ || lost))
        busy_ = tick.now;
    if (started_ && (met_ || lost))
        touched_ = tick.now;
    if (chosen_ && StoreOf(context.screen) == chosen_)
        live_at_ = tick.now;
    if (tick.generation != generation_) {
        generation_ = tick.generation;
        arrived_ = tick.now;
        asks_ = asked_ = 0;
        asked_at_ = tick.now;
    }
    bool now = false;
    {
        std::scoped_lock lock{mutex_};
        now = owned_now_ && raw_ && raw_->generation == generation_;
    }
    const bool counted = generation_ && started_ && (now || !busy_ || arrived_ > busy_ + SaveDelay);
    if (counted != counted_) {
        counted_ = counted;
        counted_at_ = tick.now;
        stale_ = true;
    }
    std::optional<std::int64_t> saved;
    {
        std::scoped_lock lock{mutex_};
        saved = raw_ && raw_->generation == generation_ ? last_saved_ : std::nullopt;
    }
    holds_ = generation_ && started_ && (!touched_ || arrived_ > touched_ + SaveDelay) && saved && Now() - *saved <= Aged;
    const bool fresh = holds_ && view_.choice && view_.stock && view_.stock->generation == generation_;
    stale_ |= fresh != fresh_;
    fresh_ = fresh;
}

ShopPage::View ShopPage::Wanted(const PageTick& tick) const {
    View out;
    out.store = chosen_;
    out.category = category_;
    out.live = chosen_ && StoreOf(tick.context.screen) == chosen_;
    {
        std::scoped_lock lock{mutex_};
        out.stock = stock_;
    }
    const auto screen = chosen_ ? Screen(int(Screen::ShopFood) + int(*chosen_)) : Screen::Unknown;
    out.choice = Helps(screen) && (out.live || (view_.choice && view_.store == chosen_ && tick.now - live_at_ < Linger));
    if (out.live && out.stock && (out.choice || out.category < 0) && OffersHold(*out.stock, *chosen_, Now()))
        out.offers = true;
    return out;
}

// The same things in the same places: the new save only changes their counts.
bool ShopPage::SameList(const View& a, const View& b) const {
    if (!a.SamePlace(b) || !a.stock != !b.stock)
        return false;
    if (a.stock == b.stock || !a.store)
        return a.store != Store::Treasure || a.live == b.live; // its prices come and go with the shop
    const auto same = [](const std::vector<Good>& x, const std::vector<Good>& y) {
        return std::ranges::equal(x, y, {}, &Good::key, &Good::key);
    };
    const auto s = std::size_t(*a.store);
    if (a.choice) {
        const auto id = [](const Ware& w) { return w.good.key; };
        const auto slots = [](const Stock& stock, Store store) {
            std::vector<std::uint32_t> out;
            if (stock->people)
                for (const auto i : OrderOf(*stock->people, store))
                    out.push_back((*stock->people)[i].slot);
            return out;
        };
        return std::ranges::equal(WaresOf(*a.stock, *a.store, a.category, a.offers), WaresOf(*b.stock, *b.store, b.category, b.offers), {}, id, id) &&
               slots(a.stock, *a.store) == slots(b.stock, *b.store) && a.stock->language == b.stock->language;
    }
    return same(a.stock->goods[s], b.stock->goods[s]) && (!a.offers || same(a.stock->offers[s], b.stock->offers[s])) &&
           (a.store != Store::Treasure || a.live == b.live) && a.stock->language == b.stock->language;
}

void ShopPage::Adopt(View view, const std::string& tag) {
    const bool moved = !view_.SamePlace(view) || !view_.stock, faced = !view_.SameFace(view) || !view_.stock;
    const bool left = view_.offers && !view.offers;
    page_ += moved;
    people_page_ += faced;
    view_ = std::move(view);
    goods_.clear(), offers_.clear(), tiles_.clear(), offer_tiles_.clear(), sheet_.clear();
    tag_ = tag;
    stale_ = true;
    if (view_.stock && view_.category >= 0) { // one that only the offers had: its button went with them
        const auto buttons = Buttons();
        if (std::ranges::find(buttons, view_.category) == buttons.end())
            view_.category = category_ = -1;
    }
    if (faced || left)
        Forget();
    else if (moved)
        ware_.reset();
    LayChoice();
    if (!view_.store || !view_.stock || view_.choice)
        return;
    const auto s = std::size_t(*view_.store);
    for (const auto& g : view_.stock->goods[s])
        if ((view_.category < 0 || g.category == view_.category) && goods_.size() < MostGoods) {
            goods_.push_back(g);
            if (view_.store == Store::Treasure && !view_.live)
                goods_.back().key.back() = 'n'; // only its shop says what it gives for it
        }
    if (view_.offers)
        for (const auto& g : view_.stock->offers[s])
            if (offers_.size() < MostOffers)
                offers_.push_back(g);
    const auto tiles = [&](const std::vector<Good>& list, std::vector<Tile>& out, const std::string& head) {
        for (const auto& g : list)
            out.push_back({head + g.key + tag, g.count > 0 ? Prefix + ("have:" + std::to_string(std::min(g.count, 999))) + tag : "", g.fresh});
    };
    tiles(goods_, tiles_, StoreKey("tile", *view_.store) + ":");
    if (*view_.store == Store::Interior)
        for (auto& t : tiles_)
            t.have.clear(); // 1 or more is not said for a style: Menu_ItemListTum_00, TypeCategory 2, has no number
    tiles(offers_, offer_tiles_, Prefix + std::string{"offer:"});
    if (offers_.empty() || *view_.store == Store::Clothes)
        return;
    sheet_ = Prefix + std::string{*view_.store == Store::Food ? "flyer:" : "week:"};
    for (std::size_t i = 0; i < offers_.size() && i < 4; ++i)
        sheet_ += (i ? "," : "") + offers_[i].key;
    sheet_ += tag;
}

// The page follows the shop, the category, the save and the hour: what is there goes out, then what comes
// is put in its place and comes in (Menu_Shop*_00 ListSwitchOut and ListSwitchIn, 4 and 6 frames, the
// curves of Menu_Item_00). The paper changes with them when the shop does.
void ShopPage::Step(PageTick& tick) {
    const auto tag = tick.Tag();
    auto wanted = Wanted(tick);
    if (!tick.shown) { // nothing to see: at once
        if (was_shown_ || !SameList(view_, wanted) || view_.stock != wanted.stock || (tick.coming && tag != tag_))
            Adopt(std::move(wanted), tag);
        phase_ = {Phase::Wait, tick.now, true};
        under_.reset();
        veil_ = box_ = {};
        card_.reset(), slide_.reset(), pressed_.reset();
        if (ware_ || who_) {
            Forget();
            LayChoice();
        }
        arrows_ = {};
        lit_ = category_;
        was_shown_ = false;
        came_ = tick.coming;
        paper_at_.reset();
        return;
    }
    was_shown_ = true;
    const auto paper_here = [&](const std::optional<Store>& store) {
        return !store || (tick.Here(StoreKey("paper", *store) + tag_) && tick.Here(StoreKey("head", *store) + tag_) &&
                          tick.Here(StoreKey(view_.choice ? "rise" : "foot", *store) + tag_));
    };
    // What is on screen before any scroll: the list comes in with its pictures, not before them.
    const auto list_here = [&] {
        if (view_.choice)
            Compose(tick);
        return std::ranges::all_of(FirstKeys(), [&](const std::string& key) { return key.empty() || tick.Here(key); });
    };
    const int f = FramesOf(tick.now - phase_.since);
    if (phase_.now == Phase::Out && f >= FadeOut) {
        // Another shop: its paper waits under nothing but the one before, which stays until it is covered.
        const bool over = phase_.whole && view_.store && wanted.store;
        if (over)
            under_ = Under{*view_.store, view_.choice, tag_};
        Adopt(wanted, tag);
        phase_ = {Phase::Wait, tick.now, phase_.whole, over, phase_.wares};
    }
    // The first time, the paper and the name of the shop do not wait for the list.
    if (phase_.now == Phase::Out)
        paper_at_.reset();
    else if (phase_.whole && !phase_.over && !paper_at_ && tick.art && view_.store && paper_here(view_.store))
        paper_at_ = tick.now;
    tick.Moving(paper_at_ && FramesOf(tick.now - *paper_at_) < Last(MenuIn));
    if (phase_.now == Phase::In && f >= (phase_.whole ? Last(MenuIn) : FadeIn)) {
        phase_ = {Phase::Still, tick.now, false};
        under_.reset();
    }
    if (phase_.now == Phase::Wait) {
        // What was asked for ahead (PageTick::coming) has just been sent: no new keys for it under our feet.
        const bool sent = came_ && paper_here(view_.store) && list_here();
        if (!SameList(view_, wanted) || view_.stock != wanted.stock || (tag != tag_ && !sent))
            Adopt(wanted, tag);
        const bool late = tick.now - phase_.since > (phase_.whole ? Patience : ListPatience);
        if (tick.art && view_.store ? late || ((!phase_.whole || paper_here(view_.store)) && list_here()) : !phase_.whole)
            phase_ = {Phase::In, tick.now, phase_.whole, phase_.over, phase_.wares};
    }
    if (phase_.now == Phase::Still) {
        if (!SameList(view_, wanted)) {
            const bool whole = !view_.SameFace(wanted);
            card_.reset();
            veil_.Leave(tick.now, Veil), box_.Leave(tick.now, CardAlpha);
            if (view_.stock || whole) {
                phase_ = {Phase::Out, tick.now, whole, false, !whole && view_.choice && view_.stock == wanted.stock};
            } else { // the list was empty: nothing to take away
                Adopt(wanted, tag);
                phase_ = {Phase::Wait, tick.now, false};
            }
        } else if (view_.stock != wanted.stock || tag != tag_) {
            Adopt(wanted, tag); // the same things: only their counts, or the keys' tag
        }
    }
    tick.Moving(phase_.now == Phase::In || phase_.now == Phase::Out);
}

void ShopPage::Publish(PageTick& tick) {
    FollowGame(tick);
    Step(tick);
    const bool live = IsShop(tick.context.screen);
    tick.I64("shop.ready", tick.art);
    tick.I64("shop.which", chosen_ ? std::int64_t(*chosen_) : -1);
    tick.I64("shop.live", live); // an offer may show only then

    // The stock of a new save is read when the page is there to show it.
    {
        std::scoped_lock lock{mutex_};
        if (stock_ && stock_->generation == generation_ && stock_lang_ == tick.lang && raw_ && (raw_->generation != generation_ || stock_version_ == raw_->version))
            asks_ = -1;
        else if (asks_ < 0)
            asks_ = ++asked_; // the same save in another language, or something bought since
    }
    opening_.clear();
    if (asks_ >= 0 && generation_ && (tick.shown || tick.coming) && tick.art) {
        if (tick.now - asked_at_ >= AskEvery)
            asked_ = ++asks_, asked_at_ = tick.now;
        opening_.push_back(Prefix + ("stock:" + std::to_string(generation_) + ":" + std::to_string(asks_)));
        tick.Text("shop.stock", opening_.back());
    }

    const int f = FramesOf(tick.now - phase_.since);
    const int list = phase_.now == Phase::Wait    ? 0
                     : phase_.now == Phase::Still ? 255
                     : phase_.now == Phase::Out   ? fx::At(fx::ItemsOut, f)
                     : phase_.whole               ? At(MenuIn, f)
                                                  : fx::At(fx::ItemsIn, f);
    const int paper = !phase_.whole || (phase_.now == Phase::Out && view_.store && chosen_) ? 255
                      : paper_at_ ? std::max(list, At(MenuIn, FramesOf(tick.now - *paper_at_)))
                                  : list;
    tick.I64("shop.has_store", tick.art && view_.store);
    tick.Alpha("shop.paper_fx", paper);
    tick.I64("shop.has_under", tick.art && under_);
    tick.Alpha("shop.under_fx", 255);
    if (under_ && tick.art) {
        tick.Text("shop.paper_u", StoreKey("paper", under_->store) + under_->tag);
        tick.Text("shop.head_u", StoreKey("head", under_->store) + under_->tag);
        tick.Text("shop.foot_u", StoreKey(under_->choice ? "rise" : "foot", under_->store) + under_->tag);
    }
    tick.I64("shop.low_u", tick.art && under_ && !under_->choice);
    tick.I64("shop.high_u", tick.art && under_ && under_->choice);
    tick.I64("shop.low", tick.art && view_.store && !view_.choice);
    tick.I64("shop.high", tick.art && view_.store && view_.choice);
    tick.I64("shop.list", !view_.choice);
    if (view_.store && tick.art) {
        const auto s = *view_.store;
        tick.Text("shop.paper", StoreKey("paper", s) + tag_);
        tick.Text("shop.head", StoreKey("head", s) + tag_);
        tick.Text("shop.foot", StoreKey(view_.choice ? "rise" : "foot", s) + tag_);
    }
    tick.I64("shop.has_build", tick.art && tick.can_build && view_.store == Store::Building);
    PublishList(tick, list);
    PublishChoice(tick, phase_.wares ? 255 : list, list);
    PublishBar(tick, phase_.whole ? list : 255);
    PublishCard(tick);
    if (tick.coming && tick.art && view_.store) {
        for (const char* part : {"paper", "head", view_.choice ? "rise" : "foot"})
            opening_.push_back(StoreKey(part, *view_.store) + tag_);
        std::ranges::move(FirstKeys(), std::back_inserter(opening_));
    }
}

bool ShopPage::Loaded(const PageTick& tick) const {
    return tick.shown || (asks_ < 0 && !opening_.empty() && std::ranges::all_of(opening_, [&](const auto& key) { return key.empty() || tick.Here(key); }));
}

std::vector<std::string> ShopPage::FirstKeys() const {
    std::vector<std::string> out;
    if (view_.choice) {
        out = ChoiceKeys();
    } else if (!offers_.empty()) {
        out.push_back(sheet_);
    } else {
        for (const auto& t : tiles_ | std::views::take(FirstTiles))
            out.push_back(t.key);
    }
    out.insert(out.end(), bar_keys_.begin(), bar_keys_.end());
    return out;
}

void ShopPage::PublishList(PageTick& tick, int list) {
    const bool counts = counted_;
    const int age = FramesOf(tick.now - counted_at_);
    const int have = counts ? fx::At(fx::ItemsIn, age) : fx::At(fx::ItemsOut, age);
    tick.Moving(age < FadeIn);
    tick.Alpha("shop.list_fx", list);
    tick.Alpha("shop.have_fx", fx::Mul(std::uint8_t(list), std::uint8_t(have)));
    char name[24];
    const auto text = [&](const char* format, std::size_t i, const std::string& value) {
        std::snprintf(name, sizeof name, format, i);
        tick.Text(name, value);
    };
    const bool drawn = tick.art && view_.store && view_.stock && !view_.choice;
    const auto store = view_.store.value_or(Store::Food);
    const auto grid = GridOf(store);
    const auto count = drawn ? tiles_.size() : 0;
    for (std::size_t g = 0; g < Grids.size(); ++g) {
        std::snprintf(name, sizeof name, "shop.n%zu", g);
        tick.I64(name, g == grid ? std::int64_t(count) : 0);
    }
    for (std::size_t i = 0; i < count; ++i) {
        text("shop.t%zu", i, tiles_[i].key);
        if (!tiles_[i].have.empty() && have > 0)
            text("shop.h%zu", i, tiles_[i].have);
    }

    // The offers, over the goods.
    const bool clothes = store == Store::Clothes;
    const auto offers = drawn ? offers_.size() : 0;
    int height = 0;
    if (offers)
        height = clothes ? OfferTitleHeight + 12 + Rows(offers, OfferGrid.columns) * OfferGrid.height
                         : store == Store::Food ? FlyerHeight : WeekHeight;
    tick.I64("shop.offers", clothes ? std::int64_t(offers) : 0);
    tick.I64("shop.flyer", offers && store == Store::Food ? std::int64_t(std::min<std::size_t>(offers, 4)) : 0);
    tick.I64("shop.week", offers && store == Store::Interior);
    const std::string fresh = drawn ? Prefix + ("new:" + view_.stock->language) + tag_ : "";
    if (offers) {
        if (clothes)
            tick.Text("shop.title", Prefix + ("title:" + view_.stock->language) + tag_);
        else
            tick.Text("shop.sheet", sheet_);
    }
    for (std::size_t i = 0; i < offers; ++i) {
        if (clothes)
            text("shop.o%zu", i, offer_tiles_[i].key);
        if (have > 0 && !offer_tiles_[i].have.empty())
            text("shop.oh%zu", i, offer_tiles_[i].have);
        if (have > 0 && offer_tiles_[i].fresh)
            text("shop.on%zu", i, fresh);
    }
    tick.I64("shop.rule", offers && count);
    if (offers && count)
        tick.Text("shop.line", StoreKey("rule", store) + tag_);
    tick.I64("shop.rule_dy", height);
    const int below = height && count ? height + RuleHeight + 12 : height;
    tick.I64("shop.grid_dy", below);
    const auto& g = Grids[grid];
    tick.I64("shop.height", FirstTop - ListTop + below + Rows(count, g.columns) * g.height + ListBottom - FootTop + 4);
    tick.I64("shop.page", page_);
    // The shop of the player's creations has nothing that can be read yet (docs/KNOWN_ISSUES.md): the
    // game's own words on it, when it says there is nothing on sale.
    const bool guide = drawn && store == Store::Goods && view_.stock->creations == false;
    tick.I64("shop.guide", guide);
    if (guide)
        tick.Text("shop.words", Prefix + ("goods:" + view_.stock->language) + tag_);
}

// Everything, then the categories that have something, in the middle of the bar; one alone has nothing to
// choose. Button_CategoryIcon_00 Select and Decide: pressed, it lights in the middle of it.
std::vector<int> ShopPage::Buttons() const {
    std::vector<int> out;
    if (view_.store && view_.stock) {
        std::array<bool, 256> there{};
        for (const auto& g : view_.stock->goods[std::size_t(*view_.store)])
            there[g.category] = true;
        if (view_.choice && view_.offers)
            for (const auto& g : view_.stock->offers[std::size_t(*view_.store)])
                there[g.category] = true;
        for (int i = 0; i < int(there.size()); ++i)
            if (there[std::size_t(i)])
                out.push_back(i);
    }
    if (out.size() < 2)
        return {};
    out.insert(out.begin(), -1);
    return out;
}
void ShopPage::PublishBar(PageTick& tick, int alpha) {
    const auto present = tick.art ? Buttons() : std::vector<int>{};
    const int f = FramesOf(tick.now - pressed_at_);
    if (!pressed_ || f >= ShelfLights)
        lit_ = category_;
    if (f >= Last(ShelfPress))
        pressed_.reset();
    tick.Moving(pressed_.has_value());
    const auto n = present.size();
    tick.I64("shop.bars", std::int64_t(n));
    tick.I64("shop.bar_dx", (std::int64_t(MostButtons) - std::int64_t(n)) * CategoryWidth / 2);
    tick.Alpha("shop.bar_fx", alpha);
    bar_keys_.clear();
    char name[24];
    for (std::size_t i = 0; i < n; ++i) {
        const bool on = lit_ == present[i];
        const auto head = StoreKey("cat", *view_.store) + ":" + std::to_string(present[i]);
        std::snprintf(name, sizeof name, "shop.b%zu", i);
        bar_keys_.push_back(head + (on ? ":on" : ":off") + tag_);
        tick.Text(name, bar_keys_.back());
        std::snprintf(name, sizeof name, "shop.bo%zu", i); // asked for ahead
        tick.Text(name, head + (on ? ":off" : ":on") + tag_);
        std::snprintf(name, sizeof name, "shop.bs%zu", i);
        tick.I64(name, pressed_ == present[i] ? At(ShelfPress, f) : 1000);
        std::snprintf(name, sizeof name, "shop.bc%zu", i);
        tick.I64(name, present[i]);
    }
}

// --- The card of a thing ---

std::string ShopPage::CardKey(const Good& good, bool counted) const {
    const bool number = counted && good.shelf != Shelf::RoomStyle;
    return Prefix + ("card:" + std::to_string(number ? std::min(good.count, 999) : 0)) + ":" + good.key + tag_;
}

bool ShopPage::OpenCard(PageTick& tick, bool offer, std::int64_t at) {
    const auto& list = view_.choice ? card_goods_ : offer ? offers_ : goods_;
    if (!tick.shown || phase_.now != Phase::Still || at < 0 || std::uint64_t(at) >= list.size())
        return false;
    card_ = std::size_t(at);
    card_choice_ = view_.choice;
    card_offer_ = offer;
    card_key_ = CardKey(list[*card_], counted_);
    way_ = 1;
    veil_.Enter(tick.now, Veil); // now; the card, once its picture is here
    return true;
}

// As Companion::PublishItemCard (module.cpp), with the same curves: the veil on the tap, the card once it
// is here, the next thing sliding in it, and Out with the thing still in it.
void ShopPage::PublishCard(PageTick& tick) {
    veil_.Step(tick.now, Veil);
    box_.Step(tick.now, CardAlpha);
    if (!box_.Drawn())
        slide_.reset();
    const bool here = card_ && tick.Here(card_key_);
    if (slide_ && !slide_->in && FramesOf(tick.now - slide_->out) >= Last(SlideOut) && here) {
        card_shown_ = card_key_; // nothing is drawn: the contents change
        slide_->way = way_;
        slide_->in = tick.now;
    }
    if (slide_ && slide_->in && FramesOf(tick.now - *slide_->in) >= Last(SlideIn))
        slide_.reset();
    if (card_ && !box_.Drawn()) {
        if (here) {
            card_shown_ = card_key_;
            box_.Enter(tick.now, CardAlpha);
        }
    } else if (card_ && !slide_) {
        if (card_shown_ == card_key_)
            box_.Enter(tick.now - FrameStart(1), CardAlpha); // it was leaving
        else if (box_.Live())
            slide_ = Slide{way_, tick.now, std::nullopt};
    }
    const bool drawn = veil_.Drawn() || box_.Drawn();
    const auto& list = CardList();
    for (std::size_t k = 0; k < arrows_.size(); ++k) {
        if (!drawn)
            arrows_[k] = {};
        if (!card_)
            continue;
        const bool more = k == 0 ? *card_ > 0 : *card_ + 1 < list.size();
        if (arrows_[k].on && !more)
            arrows_[k].off = tick.now;
        arrows_[k].on = more;
    }
    int x = 0, body = 255;
    if (slide_) {
        const int f = FramesOf(tick.now - slide_->in.value_or(slide_->out));
        x = slide_->way * Round(At(slide_->in ? Curve{SlideInX} : Curve{SlideOutX}, f) * SlideWidth / 100.);
        body = At(slide_->in ? Curve{SlideIn} : Curve{SlideOut}, f);
        tick.Moving(slide_->in || f <= Last(SlideOut));
    }
    const auto box = std::uint8_t(box_.Value(tick.now, CardAlpha));
    tick.I64("shop.has_card", drawn);
    tick.I64("shop.card_live", card_.has_value());
    tick.I64("shop.card_s", box_.Value(tick.now, CardScale));
    tick.I64("shop.card_dx", x);
    tick.Alpha("shop.veil", veil_.Value(tick.now, Veil));
    tick.Alpha("shop.card_fx", box);
    tick.Alpha("shop.body_fx", fx::Mul(box, std::uint8_t(body)));
    if (box_.Drawn())
        tick.Text("shop.card", card_shown_);
    for (std::size_t k = 0; k < arrows_.size(); ++k) {
        const int f = FramesOf(tick.now - arrows_[k].off);
        const int alpha = !drawn ? 0 : arrows_[k].on ? 255 : At(ArrowInvalid, f);
        tick.Moving(drawn && !arrows_[k].on && f < Last(ArrowInvalid));
        tick.Alpha(k ? "shop.right_fx" : "shop.left_fx", fx::Mul(box, std::uint8_t(alpha)));
    }
    if (card_) { // drawn ahead: the one asked for, then its neighbours
        tick.Text("shop.card_want", card_key_);
        if (*card_ + 1 < list.size())
            tick.Text("shop.card_next", CardKey(list[*card_ + 1], counted_));
        if (*card_ > 0)
            tick.Text("shop.card_prev", CardKey(list[*card_ - 1], counted_));
    }
    tick.Moving(veil_.Moving() || box_.Moving());
}

bool ShopPage::Act(PageTick& tick, std::string_view action, std::int64_t argument) {
    if (action == "shop_who" || action == "shop_ware" || action == "shop_tip")
        return ActChoice(tick, action, argument);
    if (action == "shop_good" || action == "shop_offer")
        return !view_.choice && OpenCard(tick, action == "shop_offer", argument);
    if (action == "shop_close") {
        card_.reset();
        veil_.Leave(tick.now, Veil);
        box_.Leave(tick.now, CardAlpha);
        return true;
    }
    if (action == "shop_step") {
        const auto& list = CardList();
        if (!card_ || (argument != 1 && argument != -1))
            return false;
        const auto to = std::int64_t(*card_) + argument;
        if (to < 0 || std::uint64_t(to) >= list.size())
            return false;
        card_ = std::size_t(to);
        card_key_ = CardKey(list[*card_], counted_);
        way_ = int(argument);
        return true;
    }
    if (action == "shop_bar") { // a button of the bar
        if (!view_.store || !view_.stock || argument < 0)
            return false;
        const auto present = Buttons();
        if (std::uint64_t(argument) >= present.size() || chosen_ != view_.store)
            return false;
        const int category = present[std::size_t(argument)];
        if (view_.choice && category != category_ && Touched()) { // the question goes with its article: the cards fade, not jump
            ware_.reset();
            Retarget(tick.now);
        }
        if (category == category_)
            tick.Same();
        category_ = category;
        pressed_ = category;
        pressed_at_ = tick.now;
        return true;
    }
    if (action == "shop_build") {
        if (view_.store != Store::Building || !tick.can_build)
            return false;
        tick.Open(nav::Build);
        return true;
    }
    return false;
}

} // namespace tlc
