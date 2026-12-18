// SPDX-License-Identifier: GPL-3.0-or-later
// The floors and the paths of the game's editor, drawn with a finger: the pad below is a trackpad, cell by cell, and the
// game's brush follows with the cross; with "paint" on, "A" is tapped on each cell reached. Pure (pad_driver.h).
//
// Seen on a film (2026-12-17): the brush goes from cell to cell, the camera follows it with an ease; its pencil is clear
// at rest and white while "A" is down; a cell is 93 px. NOT seen: which of the stick or the cross the player used, how far
// one short press of the cross goes, and what the other tools (X: erase, fill) look like. A fill in place of a pencil
// would cover a whole area: hence Enabled.
#pragma once

#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "build_sight.h"
#include "pad_driver.h"

namespace tlc::brush {

// Off until the console says: one press of the cross is one cell, and what the other tools look like.
inline constexpr bool Enabled = false;

struct Tip {
    int x = 0, y = 0;   // the inside of its cell, its upper left corner
    bool down = false;  // "A" is held: its pencil is white
};
// The brush, when the game shows its floor editor (EditMode::Brush) and a pencil on one cell. 1920 x 1080, RGBA.
std::optional<Tip> TipOf(const std::uint8_t* frame);
std::optional<Tip> FindTip(const std::uint8_t* frame); // the same, without looking at the rest of the screen

inline constexpr int CellSide = 56;   // px of the pad for one cell of the game (ours)
inline constexpr int MostAhead = 24;  // cells drawn and not reached yet: the finger waits for the brush
inline constexpr pad::Us BrushSettle = 120 * pad::Ms; // to be measured: the brush and its camera after a press

// One finger. The module keeps it, tells it the finger and what each picture says; a lifted finger stops everything.
class Stroke {
public:
    explicit Stroke(bool enabled = Enabled) : enabled_{enabled} {}

    void Paint(bool on) { paint_ = on; } // the toggle
    bool Paints() const { return paint_; }
    void Down(pad::Driver& pad, pad::Owner owner, pad::Us now, int x, int y);
    void Move(pad::Driver& pad, pad::Us now, int x, int y);
    void Up(pad::Driver& pad); // and whatever takes the finger away
    // Before Driver::Step: whether the picture of that number shows the brush (TipOf).
    void See(std::uint64_t sample, bool brush) { sample_ = sample, brush_ = brush; }
    std::size_t Ahead() const { return way_.size(); }

private:
    void Go(pad::Driver& pad, pad::Us now);
    pad::Verdict Look(const pad::Picture& picture, pad::Driver& pad);
    pad::Step LookStep();

    bool enabled_, paint_ = false, held_ = false;
    bool arrived_ = false; // a cell was just reached, and is to be painted
    pad::Owner owner_ = pad::Owner::None;
    int x_ = 0, y_ = 0; // the finger, where its last cell was counted
    std::deque<pad::Key> way_;
    std::uint64_t sample_ = 0;
    bool brush_ = false;
    std::shared_ptr<bool> alive_ = std::make_shared<bool>(true); // of this stroke: an old plan does nothing
};

} // namespace tlc::brush
