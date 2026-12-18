// SPDX-License-Identifier: GPL-3.0-or-later
// The page "batir": the hand of the player in the game's island editor. Below, what is in stock, by category; a touch
// and the game above takes it in hand (build_hand.h); then a pad that moves it, and the keys of what the game allows
// at that moment, as its own picture says (build_sight.h). Nothing is kept, nothing is written: only keys are pressed,
// after a touch. [BUILD] owns build_page, build_draw, build_data, build_sight, build_names and build_hand.
#pragma once

#include <array>
#include <atomic>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "build_data.h"
#include "build_draw.h"
#include "build_hand.h"
#include "build_names.h"
#include "page_kit.h"

namespace tlc {

class BuildPage final : public ContextPage {
public:
    static constexpr std::size_t Cards = 12, Shelves = 5; // of a page; all of them, then the game's four of things
    static constexpr int PadX = 20, PadY = 12, PadSide = 836; // "build.grip" of the manifest
    // Of the finger from the middle of the pad, in pixels: nothing, then the cross ("to slow down", the game's tip 28),
    // then the stick, as far as it goes. Ours.
    static constexpr double Dead = 46, Slow = 190;

    bool Possible() const { return possible_; } // a save says what there is in stock
    bool Loaded(const PageTick& tick) const override;
    std::vector<std::string> Opening() const override { return opening_; }
    std::int64_t OpenWait() const override { return 12'000'000; } // the tables of the game
    void Publish(PageTick& tick) override;
    void Look(const std::uint8_t* frame, std::uint64_t sample, std::int64_t asked_at) override;
    bool Act(PageTick& tick, std::string_view action, std::int64_t argument) override;
    std::optional<Picture> Draw(const PageDraw& draw, const std::string& rest) override;
    void Save(const PageSave& save) override;
    void Owned(const SaveContainer* player, bool now) override;
    // On screen, its keys follow what the game shows: its picture is asked for as often as the host allows, locked or not.
    bool Watching() const { return looking_; }

    // A thing of the stock: all its colours, which the game's drawer calls by the same name.
    struct Thing {
        DrawerThing drawer;
        int count = 0; // in the last save, or in the game since
        bool kept = false; // none left since that save: it keeps its place
    };
    struct Ready {
        std::uint32_t generation = 0, version = 0; // of its Raw
        std::vector<Thing> things; // every one of the game's table, in the order of its drawer
        const Thing* Find(std::uint32_t key) const;
    };
    enum class View : std::uint8_t { Tray, Pad };

    // For the tests.
    const Ready* Known() const { return ready_.get(); }
    EditReading Reading() const;
    View Shown() const { return view_; }
    int Left(const Thing& thing) const; // the number the game was last seen to write, else that of the save

private:
    struct Raw {
        std::uint32_t generation = 0, version = 0; // the version: what the game says since that save
        std::vector<StockEntry> objects;
    };
    struct Asked { // a name, and the number beside it, for the asset worker
        std::uint32_t number = 0;
        std::uint64_t written = 0;
        EditLabel label;
        std::optional<EditLabel> count;
        bool hand = false;
    };
    struct Read {
        std::optional<std::uint32_t> key;
        std::optional<int> count;
    };
    std::shared_ptr<const Ready> Prepare(const PageDraw& draw, const Raw& raw);

    void Adopt(const PageTick& tick);
    void Judge(PageTick& tick);  // what the last picture says, and what the plan under way did
    void Follow(PageTick& tick); // the finger on the pad
    void PublishTray(PageTick& tick);
    void PublishPad(PageTick& tick);
    void PublishKeys(PageTick& tick);
    bool Take(PageTick& tick, std::size_t card);
    bool Tool(PageTick& tick, BuildTool tool);
    bool Guarded(PageTick& tick, BuildTool tool);
    bool Can(BuildTool tool) const;
    std::uint64_t Written() const; // one number for the name and the number on the last picture
    std::vector<const Thing*> Listed() const; // of the shelf chosen
    int Pages() const;

    // Tick thread only.
    std::shared_ptr<const Ready> ready_;
    struct Seen {
        int count;
        std::int64_t at;
    };
    std::unordered_map<std::uint32_t, Seen> seen_count_; // by key, since that save
    std::uint32_t asked_version_ = 0;
    std::uint32_t tries_ = 0;
    std::int64_t tried_at_ = 0;
    std::size_t shelf_ = 0;
    int page_ = 0;
    View view_ = View::Tray;

    EditSight sight_; // of the last picture
    std::uint64_t sample_ = 0;
    std::int64_t asked_at_ = 0;
    std::uint64_t label_ = 0, count_ = 0; // what is written there (hash), 0: nothing
    EditMode mode_ = EditMode::None;      // the last one recognised, kept through what lasts a moment
    EditSight allowed_;                   // its own sight
    std::int64_t mode_at_ = 0;
    std::uint64_t judged_ = 0;
    std::optional<std::uint32_t> in_hand_;
    std::unordered_map<std::uint64_t, Read> read_; // by Written()

    std::shared_ptr<hand::Errand> errand_;
    std::uint32_t wanted_ = 0, end_ = 0; // the thing fetched; the last end of a plan seen
    bool held_ = false;                  // a key that changes the game's screen went down: the others wait
    // Put down from here: the game shows no number until the next one is taken, and has one less (seen on the console).
    std::optional<std::uint32_t> placing_;
    std::uint64_t placing_sample_ = 0; // the picture on which the key was pressed
    std::optional<std::int64_t> placing_at_;
    bool by_us_ = false;                 // the view from above was asked from here: the same key comes back
    std::int64_t refused_at_ = -1;
    std::uint32_t refused_ = 0;

    bool finger_ = false;
    double finger_x_ = 0, finger_y_ = 0; // from the middle of the pad
    std::optional<pad::Key> pushed_;
    double lean_ = 0; // what is owed to the other axis
    bool pad_plan_ = false;

    std::vector<std::string> opening_;

    // Shared, under mutex_.
    std::mutex mutex_;
    std::shared_ptr<const Raw> raw_;
    std::shared_ptr<const Ready> prepared_;
    std::optional<Asked> asked_;
    std::vector<std::pair<std::uint64_t, Read>> answers_;
    std::uint32_t asked_number_ = 0;
    std::atomic<bool> possible_{true}, looking_{false};

    // Asset worker only.
    std::shared_ptr<const BuildData> data_;
    std::unique_ptr<EditNames> names_, numbers_;
    std::vector<std::uint32_t> name_keys_;
    Lang names_in_ = DefaultLang;
    BuildCache cache_;
};

} // namespace tlc
