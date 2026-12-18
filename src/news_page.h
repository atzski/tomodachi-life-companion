// SPDX-License-Identifier: GPL-3.0-or-later
// The page "news": while the game shows its news, their globe turns behind their logo, in their studio.
// [NEWS] owns this pair of files. Nothing of it is packaged: the globe is the texture of the model
// MiiNewsGlobe, the letters, the wall, its rings, its lines of light and the desk are those of
// Layout/Event_News_00 and Event_NewsFade_00. What is ours is said below. docs: UI_SCREENS.md, "Les news".
#pragma once

#include <array>
#include <atomic>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "page_kit.h"

namespace tlc {
namespace news {

// The globe: centre and radius on the canvas (ours), drawn in cells of 3 pixels like the wall of lights it
// hangs in, so that a whole turn fits in the host's picture cache: 180 pictures of 172 x 172. The page draws it
// twice, the second time one pixel further and by half (news.soft): the steps of its coasts are softer.
inline constexpr int GlobeX = 620, GlobeY = 440, Cell = 3, Cells = 172, Radius = Cells * Cell / 2;
// Event_NewsTelop_00_Wait turns the wire globe of the badge by one meridian of ten (36 degrees) in 36 frames:
// one degree a frame, a turn in six seconds. One picture every two frames.
inline constexpr int Turn = 360, Step = 2, Frames = Turn / Step;
// Event_News_00_Loop: the lines of light.
inline constexpr int Loop = 1100;
inline constexpr std::size_t Lines = 3;
int LineX(std::size_t line, int frame); // from its rest, in pixels of the canvas

// The stills "module:tlc:news:<n>", in the order they are asked for; then "globe:<frame>".
inline constexpr std::size_t Cover = 0, Streak = 1, Blue = 2, BlueStreak = 3, Backdrop = 4, Letters = 5, Shade = 6, Line0 = 7, Ring0 = Line0 + Lines,
                             Stills = Ring0 + Lines, Pieces = Stills + std::size_t(Frames);
inline constexpr std::size_t Slots = 16; // pictures asked for at a time, before they are shown
struct Size {
    int w, h;
};
Size SizeOf(std::size_t piece); // of its picture; its widget may be larger
std::string KeyOf(std::size_t piece);

// The slanted wipe of Event_NewsFade_00: MotionFadeIn, then MotionFadeOut. Four panes, as tall as the
// canvas: white, cyan, blue, then the light one that ends it. nullopt: not on screen.
inline constexpr int In = 40, Covered = 32, Out = 12;
inline constexpr std::size_t Panes = 4;
std::optional<int> PaneX(std::size_t pane, int in, int out); // out < 0: still coming in; from the pane's rest

// Ours: how long the blue may hide the loading, then the globe starts later; and without its pictures at all.
// Then how long after the page, or the last picture made, what is left of the drawing is kept: the host may still ask.
inline constexpr std::int64_t Patience = 2'500'000, GiveUp = 6'000'000, Forget = 3'000'000;

} // namespace news

class NewsPage final : public ContextPage {
public:
    void Publish(PageTick& tick) override;
    // Coming: the panes of the wipe are there, which then hides the loading of the rest.
    bool Loaded(const PageTick& tick) const override { return tick.coming ? panes_ : wipe_.has_value(); }
    std::vector<std::string> Opening() const override; // the stills, the panes first
    std::optional<Picture> Draw(const PageDraw& draw, const std::string& rest) override;

private:
    void Keys(std::string tag);
    bool Ask(PageTick& tick); // true: all of them are here
    // Tick thread.
    std::string tag_;
    std::vector<std::string> keys_;
    std::array<bool, news::Pieces> here_{};
    std::optional<std::int64_t> entered_, wipe_, open_, turning_; // turned to; the wipe in, out; the globe
    std::optional<std::int64_t> left_;
    bool came_ = false, panes_ = false; // asked for from the page before (PageTick::coming); the wipe's are here
    // Asset worker.
    struct Globe {
        std::uint32_t side_x = 0, side_y = 0;
        std::vector<std::uint8_t> rgba;
        struct Look {
            float u = 0, v = -1; // of the texture, in texels; v < 0: outside the disc
        };
        std::vector<Look> looks;
    };
    std::mutex drawing_;
    std::atomic<bool> drawn_ = false; // something of it is kept below
    bool fresh_ = false;              // under drawing_: a picture was made since the last look at what to forget
    std::optional<Globe> globe_;
    std::vector<std::optional<Picture>> stills_;
};

} // namespace tlc
