// SPDX-License-Identifier: GPL-3.0-or-later
// The wave that changes the page: the game's own way into a place and out of it, Layout/Menu_ShopFade_00.
// Two curtains, one from below and one from above, each a dark layer behind a light printed one, whose wavy
// edges fit into each other: four short waves that become a long flat one. They close (In), the page turns
// behind them, they open (Out). Keys, colours and masks are the game's; "ours" marks what is not.
// PageWave is pure (no Eden, no clock); Art reads the game's masks and belongs to the asset worker.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

#include "game_art.h"
#include "motion.h"

namespace tlc::wave {

// --- How long and how far ------------------------------------------------------------------------
// The layout's frames, 60 a second. The curtains meet at frame 13 of In; those of Out part after frame 13.
inline constexpr int Shut = 13, LastShut = 13, End = 20;
inline constexpr int OpenFrom = 5;   // ours: until LastShut nothing but a seam moves; that much is cut, the rest goes twice as fast
inline constexpr int Steps = 2 * End + 1; // 0: nothing; 1 to 20: In; 21 to 40: Out 1 to 20
inline constexpr std::int64_t Asleep = 250'000; // ours: no tick for so long (second screen hidden): what moved has ended

// Opacity of the curtains (N_BG_00) and of the black over the page (P_Black_00 x its material, 100/255).
constexpr int AlphaOf(int step) {
    constexpr auto in = motion::Table<7>({{0, 0, 36.4286}, {7, 255, 0}});
    constexpr auto out = motion::Table<20>({{18, 255, 0}, {20, 0, 0}});
    return step <= End ? motion::At(in, step) : motion::At(out, step - End);
}
inline constexpr int BlackMost = 100;
constexpr int BlackOf(int step) {
    constexpr auto in = motion::Table<20>({{0, 0, 3.3553}, {10, 255, 7.9688}, {32, 255, 0}}, BlackMost / 255.);
    constexpr auto out = motion::Table<20>({{-10, 255, 7.9688}, {12, 255, 0}, {20, 0, -5.3125}}, BlackMost / 255.);
    const int a = step <= 0 ? 0 : step <= End ? motion::At(in, step) : motion::At(out, step - End);
    return a < 0 ? 0 : a > BlackMost ? BlackMost : a;
}

class PageWave {
public:
    // Close, or go on closing. `pace`: frames of the layout for one of the screen. From an opening wave it comes
    // back the way it went.
    constexpr void Close(std::int64_t now, int pace) {
        if (phase_ == Phase::Closing && !back_)
            return;
        if (phase_ == Phase::Idle)
            at_ = now, frame_ = 1, pace_ = pace;
        else if (phase_ == Phase::Opening && frame_ <= LastShut)
            frame_ = Shut + LastShut - frame_; // shut still: the seam as wide as it was
        else if (phase_ == Phase::Opening) {
            back_ = true;
            return;
        }
        phase_ = Phase::Closing, back_ = false;
    }
    // Not needed any more: before it is shut it goes back, else it opens.
    constexpr void Open() {
        if (phase_ == Phase::Closing && frame_ < Shut)
            back_ = true;
        else if (phase_ == Phase::Closing)
            phase_ = Phase::Opening, frame_ = OpenFrom, back_ = false;
        else
            back_ = false;
    }
    constexpr void Cut() { *this = {}; } // gone at once: what is behind is the same picture
    // Once per tick, before Close and Open.
    constexpr void Step(std::int64_t now) {
        const bool slept = now - at_ > Asleep;
        int n = int(motion::FrameAt(now) - motion::FrameAt(at_)) * pace_;
        at_ = now;
        if (phase_ == Phase::Idle)
            return;
        if (slept)
            n = End;
        if (phase_ == Phase::Closing) {
            frame_ += back_ ? -n : n;
            if (frame_ <= 0)
                return Cut();
            frame_ = frame_ > End ? End : frame_;
            return;
        }
        if (back_ && !slept) { // an opening taken back
            frame_ -= n;
            if (frame_ <= LastShut)
                phase_ = Phase::Closing, frame_ = Shut, back_ = false;
            return;
        }
        const int covered = frame_ < LastShut ? (LastShut - frame_ + 1) / 2 : 0; // ticks at twice the speed
        frame_ += n + (n < covered ? n : covered);
        if (frame_ >= End)
            Cut();
    }
    constexpr bool Active() const { return phase_ != Phase::Idle; }
    constexpr bool Covers() const { return phase_ == Phase::Closing && frame_ >= Shut; } // nothing behind shows, nor will at the next tick
    constexpr bool Flat() const { return phase_ == Phase::Closing && frame_ == End; } // not even a seam
    constexpr bool Opening() const { return phase_ == Phase::Opening; }
    constexpr int At() const { return phase_ == Phase::Idle ? 0 : phase_ == Phase::Closing ? frame_ : End + frame_; }

private:
    enum class Phase : std::uint8_t { Idle, Closing, Opening };
    Phase phase_ = Phase::Idle;
    bool back_ = false; // goes back the way it came
    int frame_ = 0, pace_ = 1;
    std::int64_t at_ = 0;
};

// --- Its colours ---------------------------------------------------------------------------------
// TypeShop of the layout, in its order: the light layer, its print, the dark layer behind. Menu: the plain ground
// and print of the game's other loading screen (P_Fade_00 of Common_FadeWipe_00); it has no second layer, the dark one is
// the light one of Food (ours). tools/build.py reads this table: the tints of the manifest.
enum class Style : std::uint8_t { Food, Clothes, Building, Interior, Treasure, Goods, Photo, Workshop, Menu, News };
struct Look {
    std::uint32_t front, print, back;
    int picture; // of its print: Art::Print
};
inline constexpr std::array<Look, 10> Looks{{
    {0xFFA800, 0xFFB122, 0xFF8C00, 0}, // Food
    {0xABC4F7, 0xB9CDFA, 0x98B8F3, 1}, // Clothes
    {0xA7CA00, 0xACD026, 0x85BD00, 2}, // Building
    {0xE2DAD1, 0xEAE0D6, 0xCEC4B6, 3}, // Interior
    {0x698245, 0x768E55, 0x5D7038, 4}, // Treasure
    {0xFF9494, 0xFF9F9F, 0xFF6E6E, 4}, // Goods
    {0x00E8D6, 0x00F4DD, 0x00CCC1, 5}, // Photo
    {0xFF794B, 0xFF835C, 0xFF5F40, 6}, // Workshop
    {0xFFC100, 0xFFB200, 0xFFA800, 7}, // Menu
    {0xFFC100, 0xFFC100, 0xFFA800, 7}, // News: the plain ground its page begins with
}};
// The index of the manifest's tints ("wave.tint"): a colour at one of these opacities.
inline constexpr int Fades = 8;
constexpr int TintOf(Style s, int alpha) {
    return int(s) * Fades + (alpha * (Fades - 1) + 127) / 255;
}

// --- Its pictures ---------------------------------------------------------------------------------
// One picture of an edge for a frame and a side, white with the wave in its opacity, at half the size of the
// screen; both layers show it, each in its colour (ours: in the game the two differ by a few pixels). Under it
// the curtain is plain.
inline constexpr int Width = 1240, Height = 1080;
inline constexpr std::array<int, 4> Tall{296, 216, 156, 112}; // on the screen: the widgets of the manifest (tools/build.py)
inline constexpr std::size_t MostEdges = 64;             // both sides, one key each ("wave.ahead")
inline constexpr std::size_t Prints = 8;
inline constexpr int PrintEdge = 96; // ours: the print fades out so near the edge, and no drawing is cut where two curtains meet
enum Side : std::size_t { Bottom, Top };

// What one step shows. The edge of each side, from the top of its picture.
struct Place {
    int size = -1;                        // of Tall, or no edge on the screen
    std::array<int, 2> picture{-1, -1};   // by Side
    std::array<int, 2> back{}, front{};   // y of the picture, by Side
    bool shut = false;                    // the dark curtains touch everywhere
};
struct Places {
    std::array<Place, Steps> at;
    std::size_t edges = 0;
    int band = 0; // the most the light layer is behind the dark one
};

// Asset worker.
class Art {
public:
    bool Load(const RomReader& read); // the masks, once; false: not this time
    std::shared_ptr<const Places> Where() const { return places_; }
    std::optional<Picture> Edge(std::size_t picture) const;
    static std::optional<Picture> Print(const RomReader& read, std::size_t which);
    static Picture Plain(); // what both are made of, stretched

private:
    std::vector<Mask> masks_; // LoopWave_00^s, LoopWave_01^s, Indirect_Wave+t
    std::shared_ptr<const Places> places_;
};

} // namespace tlc::wave
