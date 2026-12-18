// SPDX-License-Identifier: GPL-3.0-or-later
// Everything that moves beside the content's switches (transitions.h): the game's curves, frame by
// frame, and the state of a card that opens and closes. Pure: no dependency on Eden, no clock.
// Each table is computed by the compiler from the keys of the RomFS animation named above it
// (<layout>_<animation>.bflan; cubic Hermite, slopes per frame, 60 frames per second), rounded to
// the nearest. Opacities go from 0 to 255, scales are in thousandths (the host's scale_bind).
// "Ours" marks what does not come from the game.
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <span>

#include "transitions.h"

namespace tlc::motion {

// Frame number of a time, to the nearest: a tick that comes a little early or late still shows its
// own frame. Flooring (until 0.6.0) showed some frames twice and never showed others.
constexpr std::int64_t FrameAt(std::int64_t us) {
    return us <= 0 ? 0 : (us * 60 + 500000) / 1000000;
}
constexpr int FramesOf(std::int64_t us) {
    return int(std::min<std::int64_t>(FrameAt(us), 1 << 20));
}
template <class Rep, class Period>
constexpr int FramesOf(std::chrono::duration<Rep, Period> d) {
    return FramesOf(std::int64_t(std::chrono::duration_cast<std::chrono::microseconds>(d).count()));
}
// Start of a frame, in microseconds.
constexpr std::int64_t FrameStart(int frame) {
    return std::int64_t(frame) * 1000000 / 60;
}

using fx::Key;
using Curve = std::span<const std::int16_t>;

constexpr int Round(double v) {
    return v < 0 ? -int(-v + 0.5) : int(v + 0.5);
}
// A curve at frames 0..End, in `unit`s.
template <std::size_t End, std::size_t Keys>
consteval std::array<std::int16_t, End + 1> Table(const Key (&keys)[Keys], double unit = 1) {
    std::array<std::int16_t, End + 1> out{};
    for (std::size_t f = 0; f <= End; ++f)
        out[f] = std::int16_t(Round(fx::Hermite(keys, double(f)) * unit));
    return out;
}
constexpr int Last(Curve c) {
    return int(c.size()) - 1;
}
// Value of a curve at a frame; before its start the first value, after its end the last one.
constexpr int At(Curve c, int frame) {
    return c[std::size_t(std::clamp(frame, 0, Last(c)))];
}

// Menu_ItemBookInfo_00 In / Out (N_All_00): a card, around its centre.
inline constexpr auto CardIn = Table<10>({{0, 0, 0}, {10, 255, 0}});
inline constexpr auto CardInScale = Table<10>({{0, .8, 0}, {10, 1, 0}}, 1000);
inline constexpr auto CardOut = Table<10>({{2, 255, 0}, {10, 0, 0}});
inline constexpr auto CardOutScale = Table<10>({{0, 1, 0}, {10, .8, 0}}, 1000);
// Menu_ItemBookInfo_00 In / Out (P_Window_01): the black veil behind it.
inline constexpr int VeilAlpha = 200;
inline constexpr auto VeilIn = Table<10>({{0, 0, 0}, {10, VeilAlpha, 0}});
inline constexpr auto VeilOut = Table<10>({{0, VeilAlpha, 0}, {10, 0, 0}});
// Menu_ItemBookInfo_00 SlideOut / SlideIn (N_Item_00): its contents, towards the next one; x in the
// game's pixels. SlideIn lasts 6 frames in the file, but is still from the 4th.
inline constexpr auto SlideOut = Table<4>({{0, 255, -63.75}, {4, 0, -63.75}});
inline constexpr auto SlideOutX = Table<4>({{0, 0, -34.9466}, {4, -100, 0}});
inline constexpr auto SlideIn = Table<4>({{0, 0, 63.75}, {4, 255, 63.75}});
inline constexpr auto SlideInX = Table<4>({{0, 100, -39.6154}, {4, 0, 0}});
// Common_ArrowPage_00 Invalid (P_Arrow_00): the arrow of an end of the list goes away.
inline constexpr auto ArrowInvalid = Table<6>({{0, 255, -4.5536}, {6, 0, -42.5}});

// Island_RelationGraph_01 InRG / OutRG (N_RG_00): the card of a pair. It leaves at full size.
inline constexpr auto PairIn = Table<8>({{0, 0, 15.9375}, {8, 255, 0}});
inline constexpr auto PairInScale = Table<8>({{0, .98, .0025}, {8, 1, .0025}}, 1000);
inline constexpr auto PairOut = Table<4>({{0, 255, -63.75}, {4, 0, -21.25}});
inline constexpr auto PairOutScale = Table<4>({{0, 1, 0}}, 1000);
// Island_RelationGraphMulti_00 InRG / OutRG (N_All_00): the web.
inline constexpr auto GraphIn = Table<8>({{0, 0, 0}, {8, 255, 6.0629}});
inline constexpr auto GraphOut = Table<4>({{0, 255, -16.3225}, {4, 0, 0}});
// Island_RelationGraph_01 SizeChange (tx, ty, sx, sy of N_Size_00 and N_Mii_00, all the same shape):
// the way done, in thousandths.
inline constexpr auto Glide = Table<20>({{0, 0, 0}, {20, 1, 0}}, 1000);
// The web under a glide (ours: the two halves come from two animations). It leaves as
// Island_RelationGraph_01 PositionChange (N_Position_00) and comes back as SizeChange (N_MiiName_00).
inline constexpr auto PosOut = Table<5>({{0, 255, -51}, {5, 0, 0}});
inline constexpr auto NameIn = Table<20>({{15, 0, 0}, {20, 255, 0}});

// Button_CategoryText_00 Decide (N_All_00), the x scale. Ours: for both axes, the host has one factor.
inline constexpr auto TabPress = Table<12>({{0, 1, 0}, {3, .94, 0}, {6, 1.01, 0}, {12, 1, 0}}, 1000);
// Button_CategoryIcon_00 Select, then Decide (N_All, the x scale): the icon of a category. Ours: it takes
// the chosen colour in the middle; the game shows P_BaseSelect_00 at the last frame.
inline constexpr auto ShelfPress = Table<4>({{0, 1, 0}, {2, .8725, 0}, {4, 1, 0}}, 1000);
inline constexpr int ShelfLights = 2;
// Button_PageTurn_00 Decide (N_Btn_00, the x scale): an arrow that turns a page. Ours: for those of a card,
// Common_ArrowPage_00 has no press of its own.
inline constexpr auto ArrowPress = Table<8>({{0, 1, 0}, {2, .9, 0}, {8, 1, 0}}, 1000);
// Button_NewsList_00 KeyIn (P_Key_00, ty; down is positive here): the padlock drops a little once it is
// the other one (FLTP, frame 6). Ours: the same way to open it, the game only shuts.
// Common_LoadingIcon_00 In / Out (N_All_00), straight lines.
inline constexpr auto LoadingIn = Table<5>({{0, 0, 51}, {5, 255, 51}});
inline constexpr auto LoadingInScale = Table<5>({{0, .8, .04}, {5, 1, .04}}, 1000);
inline constexpr auto LoadingOut = Table<5>({{0, 255, -51}, {5, 0, -51}});
inline constexpr auto LoadingOutScale = Table<5>({{0, 1, -.04}, {5, .8, -.04}}, 1000);
// Common_MenuBG_00 In (L_BG_00): the content, the first time it can be drawn.
inline constexpr auto MenuIn = Table<10>({{0, 0, 0}, {10, 255, 0}});

// MiiTouch_MiiProfile_00 FoodListIn: the relations leave (N_Ranking_00), the foods come (N_Null_01);
// the paper of the relations goes slowly (W_RankingBg_00). FoodListOut: the way back.
inline constexpr auto FoodInRanking = Table<10>({{0, 255, 0}, {5, 0, 0}});
inline constexpr auto FoodInFoods = Table<10>({{5, 0, 0}, {10, 255, 0}});
inline constexpr auto FoodInPaper = Table<10>({{0, 255, 0}, {10, 0, 0}});
inline constexpr auto FoodOutRanking = Table<10>({{6, 0, 0}, {10, 255, 0}});
inline constexpr auto FoodOutFoods = Table<10>({{0, 255, 0}, {5, 0, 0}});
inline constexpr auto FoodOutPaper = Table<10>({{0, 0, 0}, {10, 255, 0}});
// Turned back midway at frame `f`: the frame of the other way, `to_foods` or not, that looks most like it.
constexpr int FoodTurn(bool to_foods, int f) {
    const auto gap = [&](int g) {
        const int foods = to_foods ? At(FoodInFoods, g) - At(FoodOutFoods, f) : At(FoodOutFoods, g) - At(FoodInFoods, f);
        const int ranking =
            to_foods ? At(FoodInRanking, g) - At(FoodOutRanking, f) : At(FoodOutRanking, g) - At(FoodInRanking, f);
        return (foods < 0 ? -foods : foods) + (ranking < 0 ? -ranking : ranking);
    };
    int best = 0;
    for (int g = 1; g <= Last(FoodInFoods); ++g)
        if (gap(g) < gap(best))
            best = g;
    return best;
}

// Balloon_Message_00 In / Out (N_All_00). Ours: the y scale of In for both axes (x is there at frame 6).
inline constexpr auto BalloonIn = Table<10>({{0, 0, 255}, {1, 255, 0}});
inline constexpr auto BalloonInScale = Table<10>({{0, .8, 0}, {10, 1, 0}}, 1000);
inline constexpr auto BalloonOut = Table<8>({{7, 255, 0}, {8, 0, 0}});
inline constexpr auto BalloonOutScale = Table<8>({{0, 1, 0}, {8, .8, 0}}, 1000);

// What a card does when it opens and when it closes, for one of its values.
struct Pace {
    Curve in, out;
};
inline constexpr Pace CardAlpha{CardIn, CardOut}, CardScale{CardInScale, CardOutScale}, Veil{VeilIn, VeilOut};
inline constexpr Pace PairAlpha{PairIn, PairOut}, PairScale{PairInScale, PairOutScale};
inline constexpr Pace GraphAlpha{GraphIn, GraphOut};
inline constexpr Pace BalloonAlpha{BalloonIn, BalloonOut}, BalloonScale{BalloonInScale, BalloonOutScale};

// A card: shut, coming in, open, going out. Times are the caller's, in microseconds; `alpha` is the
// pace of its opacity, which says how long each way lasts.
// Turned back midway, it goes on from a frame near the one shown: never brighter when it leaves,
// never darker when it comes back.
struct Card {
    enum State : std::uint8_t { Shut, In, Open, Out } state = Shut;
    std::int64_t since = 0; // start of the current curve

    constexpr void Enter(std::int64_t now, const Pace& alpha) {
        if (Live())
            return;
        int f = 0;
        if (state == Out)
            for (const int seen = At(alpha.out, FramesOf(now - since)); f < Last(alpha.in) && At(alpha.in, f) < seen;)
                ++f;
        state = In, since = now - FrameStart(f);
    }
    constexpr void Leave(std::int64_t now, const Pace& alpha) {
        if (!Live())
            return;
        int f = 0;
        if (state == In)
            for (const int seen = At(alpha.in, FramesOf(now - since)); f < Last(alpha.out) && At(alpha.out, f) > seen;)
                ++f;
        state = Out, since = now - FrameStart(f);
    }
    // Once per tick, before the values are read.
    constexpr void Step(std::int64_t now, const Pace& alpha) {
        if (state == In && FramesOf(now - since) >= Last(alpha.in))
            state = Open;
        else if (state == Out && FramesOf(now - since) >= Last(alpha.out))
            state = Shut;
    }
    constexpr bool Moving() const { return state == In || state == Out; }
    constexpr bool Drawn() const { return state != Shut; }
    constexpr bool Live() const { return state == In || state == Open; } // takes the taps
    // Open, the end of the way in; shut, the end of the way out.
    constexpr int Value(std::int64_t now, const Pace& pace) const {
        const int f = FramesOf(now - since);
        return state == In     ? At(pace.in, f)
               : state == Out  ? At(pace.out, f)
               : state == Open ? pace.in.back()
                               : pace.out.back();
    }
};

static_assert(FramesOf(16667) == 1 && FramesOf(16667 * 2) == 2 && FramesOf(FrameStart(7)) == 7 && FramesOf(-5) == 0);
static_assert(CardIn[5] == 128 && CardOut[2] == 255 && CardOut.back() == 0 && Veil.in.back() == VeilAlpha);

} // namespace tlc::motion
