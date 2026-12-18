// SPDX-License-Identifier: GPL-3.0-or-later
// The page "boutique": one page for the six shops of the island, each in its own colours. [SHOP].
//
// What it may say (docs/DECISIONS.md, "Boutiques"):
//   - the goods already discovered, always: the game's shops sell them again at any time;
//   - the offers of the day or of the week only inside the shop that has them, and while their game day
//     or week lasts (shop_stock.h, OffersHold);
//   - the counts in stock only while nothing can have happened since the save they come from: screens that
//     prove it were seen all along (screen_context.h, NothingDone; the shelves of a shop), without a gap;
//   - what a treasure is worth only inside the buy-back shop;
//   - of the residents, what shop_choice.h says. How full they are falls as the counts do, but buying changes
//     nothing to it (Fresh); what they wear and where they live stay, with the sign "as of the save".
// Two faces: the list (by hand), and in the shops of foods, clothes and rooms, while the game shows them, what
// helps to choose: the screen above has the catalogue (shop_page_choice.cpp).
// Read only: nothing here buys, sells or gives.
#pragma once

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>

#include "page_kit.h"
#include "shop_art.h"
#include "shop_choice.h"
#include "shop_gestures.h"
#include "shop_stock.h"

namespace tlc {

class ShopPage final : public ContextPage {
public:
    // From the card of a shop on the island's map (module.cpp): the player wants this one, while the game
    // may show no shop at all. Tick thread.
    void Choose(Screen shop);

    // The page has something to say of the residents in that shop: else it does not open by itself. Any thread.
    bool Helps(Screen shop) const;

    void Publish(PageTick& tick) override;
    bool Loaded(const PageTick& tick) const override; // on screen, always: the list waits by itself (Step)
    std::vector<std::string> Opening() const override { return opening_; }
    std::optional<shop::Store> Showing() const { return view_.store; }
    bool Act(PageTick& tick, std::string_view action, std::int64_t argument) override;
    std::optional<Picture> Draw(const PageDraw& draw, const std::string& rest) override;
    void Save(const PageSave& save) override;
    void Owned(const SaveContainer* player, bool now) override;

    // [PAD] The article just touched while the game shows that shop: its cursor may go there (module.cpp). Once.
    struct Sought {
        shop::Store store;
        std::uint32_t hash;
        std::shared_ptr<const std::vector<shop::Article>> articles; // all that shop may show
    };
    std::optional<Sought> TakeWanted() { return std::exchange(wanted_, std::nullopt); }

    // Unix seconds of this device; a test has its own.
    std::int64_t (*clock)() = nullptr;

    std::int64_t Now() const; // any thread: the console's clock, Unix seconds

private:
    using Stock = std::shared_ptr<const shop::Stock>;
    // What the list shows: changed only while it is invisible.
    struct View {
        std::optional<shop::Store> store;
        int category = -1; // -1: all of them
        bool offers = false, live = false;
        bool choice = false; // what helps to choose, not the list
        Stock stock;
        bool SamePlace(const View& v) const {
            return store == v.store && category == v.category && offers == v.offers && choice == v.choice;
        }
        bool SameFace(const View& v) const { return store == v.store && choice == v.choice; }
    };
    struct Tile { // one cell, as published
        std::string key, have;
        bool fresh = false;
    };
    struct Phase {
        enum : std::uint8_t { Wait, In, Still, Out } now = Wait;
        std::int64_t since = 0;
        bool whole = true; // the paper too, not the list alone
        bool over = false; // the paper comes in over the one of the shop before (Under)
        bool wares = false; // only the counter: the residents stay
    };

    void FollowGame(const PageTick& tick);        // the shop, the freshness of the counts
    View Wanted(const PageTick& tick) const;
    bool SameList(const View& a, const View& b) const;
    std::vector<std::string> FirstKeys() const;   // what is on screen before any scroll, "": nothing there
    void Adopt(View view, const std::string& tag); // the list is invisible, or the same things
    void Step(PageTick& tick);
    void PublishList(PageTick& tick, int list);
    void PublishBar(PageTick& tick, int alpha);
    std::vector<int> Buttons() const; // of the bar: -1, then the categories; none when there is no choice
    void PublishCard(PageTick& tick);
    bool OpenCard(PageTick& tick, bool offer, std::int64_t at);
    std::string CardKey(const shop::Good& good, bool counted) const;
    const std::vector<shop::Good>& CardList() const { return card_choice_ ? card_goods_ : card_offer_ ? offers_ : goods_; }

    // What helps to choose (shop_page_choice.cpp).
    const std::vector<shop::Person>& People() const;
    const shop::Person* Chosen() const;          // the resident touched
    const shop::Ware* Touched() const;           // the article touched, when it asks something of the residents
    bool Wardrobe() const;                       // the counter is what the resident owns
    bool Fits(std::size_t wares) const;          // all of them, without a scroll
    std::pair<std::vector<shop::Ware>, bool> NextCounter() const; // what it should show; in the second region
    std::pair<std::vector<std::size_t>, bool> NextCards() const;
    void LayChoice();                            // both, at once
    void Retarget(std::int64_t now);             // after a touch: what must change goes out, then comes in
    void Forget();                               // nothing is chosen any more
    void Compose(PageTick& tick);                // the keys of what is shown
    std::vector<std::string> ChoiceKeys() const; // what is on screen before any scroll
    void PublishChoice(PageTick& tick, int cards, int counter);
    void PublishTip(PageTick& tick, int counter);
    bool ActChoice(PageTick& tick, std::string_view action, std::int64_t argument);

    // Tick thread.
    std::optional<shop::Store> chosen_; // by hand or by the game; stays until another one
    int category_ = -1;
    View view_;
    Phase phase_;
    std::vector<shop::Good> goods_, offers_; // of view_
    std::vector<Tile> tiles_, offer_tiles_;
    std::string sheet_, tag_; // the flyer's key, when the offers are one; the tag of all keys above
    std::vector<std::string> bar_keys_; // the buttons of the categories on screen
    std::vector<std::string> opening_;  // what the page opens with, at the last tick while it is coming (Opening)
    std::optional<std::int64_t> paper_at_; // the paper came in, before the list
    bool came_ = false;                    // the page has been turned to while it was coming
    std::int64_t page_ = 0;   // another list: the scroll goes back to its top
    std::optional<std::size_t> pressed_;
    std::int64_t pressed_at_ = 0;
    int lit_ = -1;
    bool was_shown_ = false;
    // The paper, the wave and the foot of the shop before, until those of the next one cover them.
    struct Under {
        shop::Store store;
        bool choice;
        std::string tag;
    };
    std::optional<Under> under_;
    std::optional<std::pair<Screen, std::int64_t>> followed_; // the context the choice comes from
    // What the pictures of the game say of the time since the save.
    const std::chrono::steady_clock::time_point born_ = std::chrono::steady_clock::now();
    std::optional<std::int64_t> ticked_;
    std::int64_t read_at_ = 0; // GameContext::seen_at of the last one counted
    int unsure_ = 0;           // readings in a row that prove nothing
    bool started_ = false, doubt_ = false; // a screen that proves something was seen; the last one does not
    bool met_ = false;         // the same of what is done with a resident: buying is not
    int paper_seen_ = 0;       // readings in a row of a shop's paper without its wallet: a gift
    // The save and what happened since.
    std::uint32_t generation_ = 0;
    std::int64_t arrived_ = 0, busy_ = 0; // of the save shown; of the last thing that may have changed it
    std::int64_t touched_ = 0; // of the last thing that may have changed a resident
    bool fresh_ = false;       // what the save says of the residents still holds
    std::int64_t live_at_ = INT64_MIN / 2; // the last tick inside the shop shown
    bool saved_once_ = false, counted_ = false;
    std::int64_t counted_at_ = INT64_MIN / 2;
    int asks_ = 0, asked_ = 0; // of the hidden picture that has the stock read; the last one sent for this save
    std::int64_t asked_at_ = 0;
    // The card: Menu_ItemBookInfo_00, as on the page of things.
    motion::Card veil_, box_;
    std::optional<std::size_t> card_;
    bool card_offer_ = false, card_choice_ = false;
    std::vector<shop::Good> card_goods_; // of the counter, when the card was opened
    std::string card_key_, card_shown_;
    struct Slide {
        int way;
        std::int64_t out;
        std::optional<std::int64_t> in;
    };
    std::optional<Slide> slide_;
    int way_ = 1;
    struct Arrow {
        bool on = false;
        std::int64_t off = INT64_MIN / 2;
    };
    std::array<Arrow, 2> arrows_;

    std::optional<Sought> wanted_;
    // What helps to choose. The article by its Ware id, the resident by its slot: their places move.
    std::optional<std::string> ware_;
    std::optional<std::uint32_t> who_;
    std::int64_t ware_at_ = 0, who_at_ = 0;
    std::vector<shop::Ware> wares_, counter_;    // at rest; on screen
    std::vector<std::size_t> rest_, cards_;      // of People(), the same
    bool counter_back_ = false, cards_back_ = false; // in the second region: the first one keeps its place
    struct Turn {
        enum : std::uint8_t { Still, Out, In } now = Still;
        std::int64_t since = 0;
        int Alpha(std::int64_t at) const;
    };
    Turn counter_turn_, cards_turn_;
    std::int64_t people_page_ = 0, people_back_page_ = 0, counter_back_page_ = 0;
    int back_width_ = 0; // of the second counter, kept while it is hidden
    bool stale_ = true;  // the keys below are to be made again
    std::int64_t composed_at_ = 0;
    std::uint64_t faces_ = 0;
    std::vector<std::string> who_keys_, who_marks_, ware_keys_, ware_marks_;
    motion::Card tip_;
    std::string tip_key_;
    int tip_x_ = 0, tip_width_ = 0;
    bool tip_back_ = false;

    // Asset worker.
    shop::Artist artist_;

    mutable std::mutex mutex_; // held to copy or replace what follows
    Stock stock_;
    std::array<std::shared_ptr<const std::vector<shop::Article>>, 3> articles_; // of stock_: foods, clothes, rooms
    Lang stock_lang_ = DefaultLang; // what it was read in, as the page was told
    std::uint32_t stock_version_ = 0;
    bool owned_now_ = false; // [LIVE] the counts are the game's own
    struct Raw {
        std::uint32_t generation;
        SaveContainer player;
        std::vector<shop::PersonRaw> people;
        std::uint32_t version = 0; // [LIVE] what the game says since that save
    };
    std::shared_ptr<const Raw> raw_;
    std::int64_t drift_ = 0; // of the console's clock from this device's, seconds
    std::optional<std::int64_t> last_saved_;
    std::map<std::string, shop::Card> recipes_; // of the cards asked for, by what follows "who:" in their key
    std::map<std::string, int> tip_widths_;     // of the bubbles drawn
    std::atomic<bool> helps_food_ = false, helps_stomach_ = false; // one was given; one is read
    std::atomic<bool> helps_clothes_ = false, helps_rooms_ = false;  // what someone wears, where someone lives
    std::atomic<bool> holds_ = false; // what the save says of the stomachs, whatever the page shows (tick thread)
};

} // namespace tlc
