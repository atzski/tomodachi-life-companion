// SPDX-License-Identifier: GPL-3.0-or-later
// The page "dessin": the player draws on the screen above with a finger or a stylus, the tools are below, as the
// palette beside a tablet. It opens by itself on the game's drawing screen, shows the tool and the colour in use as
// read on the picture (draw_sight.h), and reaches the others by the game's own keys. docs: DECISIONS.md, D38.
//
// What it presses, and no more: L and R (undo, redo), at once; X or Y, then the cross, then A to take a tool or a
// colour. A goes down only when the highlight has just followed our cross to what was wanted. Never Plus, Minus, B, nor
// the settings of a tool (where "erase all" is).
#pragma once

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "draw_sight.h"
#include "page_kit.h"

namespace tlc {

class DrawPage final : public ContextPage {
public:
    // Tools and colours of the artist's mode: their keys are those of the files and of programs that press them; what is
    // read on the picture was never compared with a real one. A wrong reading presses no A. False: undo and redo alone.
    static constexpr bool ArtistTools = true;
    // The simple mode has the same key beside its bar, but nobody was seen walking in it: off until it is filmed.
    static constexpr bool SimpleTools = false;

    bool Loaded(const PageTick&) const override { return loaded_; }
    std::vector<std::string> Opening() const override { return opening_; }
    void Publish(PageTick& tick) override;
    void Look(const std::uint8_t* frame, std::uint64_t sample, std::int64_t asked_at) override;
    bool Act(PageTick& tick, std::string_view action, std::int64_t argument) override;
    std::optional<Picture> Draw(const PageDraw& page, const std::string& rest) override;
    // After Look: the drawing screen becomes DrawAimed while a plan of ours has its highlight where it was wanted, the
    // only place where A is allowed.
    void Aim(pad::Picture& picture) const;
    bool Watching() const { return looking_; } // as BuildPage::Watching

    const brush::Sight& Seen() const { return sight_; } // for the tests

private:
    static constexpr std::size_t Pictures = brush::Tools + brush::Slots + 2; // tools, colours, undo and redo
    struct Fetch { // a tool or a colour being reached
        bool slot = false;
        std::size_t target = 0;
        std::int64_t began = 0;
        std::optional<std::size_t> from{}; // where the highlight was before our last cross
        std::optional<std::size_t> aside{}; // where that cross was to bring it, when it stood on the target already
        bool pushed = false, aimed = false;
        bool opened = false; // X or Y went down
        int rounds = 0;
    };
    bool Past(PageTick& tick, bool redo);
    bool Take(PageTick& tick, bool slot, std::int64_t which);
    bool Live() const;
    bool Covered() const; // [MII]
    bool Can(bool slot, std::size_t which) const;
    std::vector<pad::Step> Begin();
    std::vector<pad::Step> Walk(std::optional<std::size_t> from, bool open);
    pad::Verdict Calm(const pad::Picture& picture, pad::Driver& pad);
    pad::Verdict Arrive(pad::Driver& pad);
    void Judge(PageTick& tick);

    // Tick thread only.
    brush::Sight sight_, last_; // of the last picture; of the last one that showed the drawing screen
    std::uint64_t sample_ = 0;
    std::int64_t asked_at_ = 0, live_at_ = 0, now_ = 0;
    int changed_ = 0; // on the canvas, between the last two
    std::optional<Fetch> fetch_;
    std::array<bool, 2> inside_{}; // the highlight may still be in the bar, in the colours
    std::uint32_t end_ = 0;
    std::array<std::string, Pictures> shown_;
    std::vector<std::string> opening_;
    bool loaded_ = false, looking_ = false;

    // Asset worker only.
    std::vector<Mask> icons_, tiles_, rings_;
};

} // namespace tlc
