// SPDX-License-Identifier: GPL-3.0-or-later
// The first page, "logo": the companion's name, then the island. [LOGO] owns this pair of files.
// Nothing of it is packaged: the balloon, the letters and the green sign are those of the player's own
// game (Layout/Common_Title_00), "Companion" is written with its font. The motion is the game's title
// (Common_Title_00_RegularIn, 360 frames) made shorter: every curve keeps its own frames, only their
// starts are closer together ("ours" below). docs: MOTION_DESIGN.md, "Le logo du départ".
#pragma once

#include <array>
#include <atomic>
#include <mutex>
#include <vector>

#include "page_kit.h"

namespace tlc {
namespace logo {

// The game's title is 1920 x 1080 with a balloon of 912 x 728: ours is a quarter larger, on 1240 x 1080.
inline constexpr double Scale = 1.25;
inline constexpr std::size_t Letters = 13; // "Tomodachi", then "Life"
inline constexpr std::size_t TopLetters = 9;
// The pictures "module:tlc:logo:<n>", in drawing order: the balloon, the white sides of the letters, the
// letters, "Companion", the sign.
inline constexpr std::size_t Balloon = 0, Sides = 1, Faces = Sides + Letters, Wordmark = Faces + Letters, Sign = Wordmark + 1,
                             Pieces = Sign + 1;
struct Rect {
    int x, y, w, h;
};
// Where each of them rests on the canvas: the widgets of manifest.json (checked by tests/test_logo.inc).
Rect RestOf(std::size_t piece);

// The entrance and the way out, in frames of 60 per second. Where things are at a frame: moves in pixels
// of the canvas from where they rest, scales in thousandths, opacities 0 to 255.
inline constexpr int Lands = 62;     // [SOUND] "Companion" is whole (the last key of its opacity)
inline constexpr int Settled = 106;  // the last curve ends
inline constexpr int Shortest = 126; // ours: the whole name is there for a third of a second
struct Pose {
    int x = 0, y = 0, scale = 1000, alpha = 255, turn = 0; // turn: degrees, clockwise
};
Pose PoseOf(std::size_t piece, int frame);
// [DEBUT] While it waits for the player: the letters go up one after the other again, as they came in, then the sign beats.
// Every 223 frames, the loop of the game's own "press A" (BtnLoop); still in between, which costs the console nothing.
inline constexpr int Every = 223, Stir = 72;
constexpr int StirAt(int frame) { // how far into it, negative: still
    return frame < Settled ? -1 : (frame - Settled) % Every - (Every - Stir);
}

// [DEBUT] The logo stays until the game is played: its picture shows the island, or another screen of play (IsPlay). Once
// it is played, the logo hides the loading until Longest after it began, or gives up without its pictures (GiveUp). All ours.
inline constexpr std::int64_t GiveUp = 3'000'000, Longest = 6'000'000, OthersWait = 1'500'000;
// [DEBUT] Ours: no copy of the game's picture for so long, and the logo goes all the same. On the console the island came
// 15 s after the first picture (one start measured), with a player who pressed A at once.
inline constexpr std::int64_t Blind = 30'000'000;
inline constexpr std::int64_t Gap = 500'000; // no tick for so long (second screen hidden): Blind counts again
// Ours: no sign of a picture of the game for so long, and the logo plays all the same.
inline constexpr std::int64_t DarkMost = 30'000'000;

} // namespace logo

class LogoPage final : public ContextPage {
public:
    void Publish(PageTick& tick) override;
    bool Act(PageTick& tick, std::string_view action, std::int64_t argument) override; // "logo_skip"
    std::optional<Picture> Draw(const PageDraw& draw, const std::string& rest) override;
    // Before Publish: what the next page shows first is here, or will not come.
    using ContextPage::Loaded;
    void Loaded(bool loaded) { loaded_ = loaded; }
    // Before Publish: the second screen can be seen. The host draws it with the game's own pictures only, so that
    // nothing shows before the game's first one, seconds after our first tick: the logo waits for it.
    void Lit(bool lit) { lit_ |= lit; }
    bool Dark() const { return !lit_; }
    // [DEBUT] Before Publish: the last copy of the game's picture came.
    void Sees(bool sees) { sees_ = sees; }
    // Asked at every tick of the first page, after Publish: true, and the companion goes on to the page it
    // starts on. It never comes back here.
    bool Done(const PageTick&) const { return done_; }
    // [SOUND] The frame of its entrance at the last Publish, -1: not there.
    int Frame() const { return frame_; }

private:
    // Tick thread, as the actions.
    std::optional<std::int64_t> opened_, began_, played_, left_, wave_; // first tick; first seen; plays; way out; the wave
    std::optional<std::int64_t> read_, last_; // [DEBUT] the last picture of the game, or the beginning; the last tick
    bool skip_ = false, loaded_ = false, done_ = false, lit_ = false, drawn_all_ = false;
    bool sees_ = false, play_ = false; // [DEBUT]
    int frame_ = -1;
    // Asset worker.
    std::mutex drawing_;
    std::vector<std::optional<Picture>> drawn_;
};

} // namespace tlc
