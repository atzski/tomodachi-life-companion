// SPDX-License-Identifier: GPL-3.0-or-later
#include "build_sight.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>

#include "canvas.h" // LinearTable

namespace tlc {
namespace {

struct Rgb {
    int r, g, b;
};
struct Spot {
    int x, y;
};

// ---- THE TABLE ---------------------------------------------------------------------------------------------
// Captures: all of it, unless said.
constexpr Rgb White{255, 255, 255}, Cream{255, 242, 202}, Lit{255, 128, 1}, Navy{0, 34, 64};
constexpr int Flat = 6;

// The four plates at the bottom (Button_IETool_00, Button_IEToolIcon_00): white when they can be used, else a grey
// one sees through (241 at most on what is behind). Two spots of each, away from its words and its signs.
struct Plate {
    Spot a, b;
};
constexpr Plate Turn{{1030, 965}, {1020, 1020}}, Dropper{{1080, 965}, {1260, 1020}}, PutAway{{1320, 965}, {1550, 1020}},
    Place{{1612, 965}, {1840, 1020}};
constexpr int PlateWhite = 250;
// A film of the console: a thing taken from the island has three plates, without the dropper, its turn being where
// the dropper is else, and its name on green; a floor has three others. Told by what is dark on them: the sign of "L"
// beside the turn (at another place for a new thing), and the disc of "Y" of the options, on both sides of its letter.
constexpr Plate MovedTurn{{1230, 965}, {1265, 1020}};
constexpr std::array<Spot, 3> MovedTag{{{995, 950}, {1022, 962}, {1074, 938}}};
// A house: the turn stands where "put away" is else, all of it 294 px further (film of 2026-12-17).
constexpr int HouseOn = 294;
constexpr std::array<Spot, 3> NewTag{{{760, 950}, {785, 962}, {838, 938}}};
constexpr Rgb NameGreen{51, 182, 34};
constexpr Spot NameBar{40, 100};
constexpr int GreenTop = 40, GreenBottom = 112; // higher than the other one
constexpr std::array<Spot, 2> BrushDisc{{{964, 992}, {992, 992}}};
constexpr Plate Options{{935, 970}, {1330, 1020}}, Tip{{1385, 1020}, {1610, 1020}}, BrushDropper{{1665, 970}, {1850, 1020}};
bool Dark(const Rgb& c) { return c.r < 40 && c.g < 60 && c.b < 90; }

// Along the top: on the arrows of undo and redo, then on the binoculars. 252 when they can be used, 123 else;
// never seen at 252 for the two first (files: the same part, Button_IEKeyIcon_00).
constexpr std::array<Spot, 2> UndoSign{{{1271, 60}, {1281, 60}}}, RedoSign{{{1389, 60}, {1399, 60}}};
constexpr Spot AboveSign{1574, 60};
constexpr int SignLit = 235, SignDark = 110, SignOff = 160;

// The drawer: its categories 108 apart, seen above their sign's left, where the wave of the paper never comes.
constexpr int ShelfX = 553, ShelfStep = 108, ShelfY = 686;
// Its elements 252 apart; over the one chosen, the point of its balloon.
constexpr int SlotX = 330, SlotStep = 252, PointY = 806;
// Its number is on a disc, white when there is one, all but clear at 0; "A", on a navy disc, when it must be bought.
constexpr int CountX = -85, CountY = 1010, CountSide = 14;
constexpr int BuyX = -66, BuyY = 940;
constexpr std::array<Spot, 5> BuyDisc{{{-12, 0}, {-9, 0}, {9, 0}, {12, 0}, {0, -13}}};
constexpr int LabelGap = 60; // px without a letter: the name has ended
// The balloon's line, then the bar's.
constexpr int BalloonTop = 738, BalloonBottom = 796, BalloonLeft = 24, BalloonRight = 1896;
constexpr int BarTop = 66, BarBottom = 134, BarLeft = 30, BarRight = 1100;
// ------------------------------------------------------------------------------------------------------------

class Eye {
public:
    explicit Eye(const std::uint8_t* rgba) : rgba_{rgba} {}
    const std::uint8_t* Raw(int x, int y) const { return rgba_ + (std::size_t(y) * ScreenWidth + std::size_t(x)) * 4; }
    Rgb At(Spot s) const {
        const auto* p = Raw(s.x, s.y);
        return {p[0], p[1], p[2]};
    }
    bool Is(Spot s, const Rgb& c, int tolerance = Flat) const {
        const auto p = At(s);
        return std::abs(p.r - c.r) <= tolerance && std::abs(p.g - c.g) <= tolerance && std::abs(p.b - c.b) <= tolerance;
    }
    int Least(Spot s) const {
        const auto p = At(s);
        return std::min({p.r, p.g, p.b});
    }

private:
    const std::uint8_t* rgba_;
};

// How much of a pixel is ink, from its red: the ink has none, what is under it has all.
std::uint8_t InkOver(std::uint8_t red) {
    return std::uint8_t(std::lround(255 * std::clamp(1 - draw::LinearTable()[red], 0.f, 1.f)));
}
bool On(const Eye& eye, const Plate& p) {
    return eye.Least(p.a) >= PlateWhite && eye.Least(p.b) >= PlateWhite;
}
// Grey over anything: neither a colour of the island nor white.
bool There(const Eye& eye, const Plate& p) {
    return eye.Least(p.a) >= 165 && eye.Least(p.b) >= 165;
}
bool LitSign(const Eye& eye, const std::array<Spot, 2>& sign) {
    return eye.Least(sign[0]) >= SignLit && eye.Least(sign[1]) >= SignLit;
}
bool PaleSign(const Eye& eye, const std::array<Spot, 2>& sign) {
    return std::ranges::all_of(sign, [&](const Spot& s) {
        const auto c = eye.At(s);
        return eye.Least(s) >= SignDark && std::max({c.r, c.g, c.b}) <= SignOff;
    });
}
// The "end" button (screen_context.cpp): only the root of the editor has it.
bool EndButton(const Eye& eye) {
    int n = 0;
    for (const int y : {38, 86})
        for (int x = 110; x <= 390; x += 40)
            n += eye.Is({x, y}, {255, 128, 0}, 12);
    return n >= 13;
}

} // namespace

EditSight SightOf(const std::uint8_t* frame) {
    EditSight out;
    if (!frame || ScreenOf({frame, 1}).screen != Screen::Building)
        return out;
    const Eye eye{frame};
    if (EndButton(eye)) {
        // Its arrows are there, lit or not: else it is still sliding in.
        const bool undo = LitSign(eye, UndoSign), redo = LitSign(eye, RedoSign);
        if ((undo || PaleSign(eye, UndoSign)) && (redo || PaleSign(eye, RedoSign))) {
            out.mode = EditMode::Root;
            out.undo = undo, out.redo = redo;
            out.above = eye.Least(AboveSign) >= SignLit;
        }
        return out;
    }
    if (On(eye, Options) && On(eye, Tip) && On(eye, BrushDropper) && std::ranges::all_of(BrushDisc, [&](Spot s) { return Dark(eye.At(s)); })) {
        out.mode = EditMode::Brush;
        return out;
    }
    if (eye.Is(NameBar, NameGreen, 12)) {
        if (There(eye, MovedTurn) && There(eye, PutAway) && There(eye, Place) && On(eye, MovedTurn) &&
            std::ranges::all_of(MovedTag, [&](Spot s) { return Dark(eye.At(s)); })) {
            out.mode = EditMode::Hand;
            out.moved = out.turn = true;
            out.put_away = On(eye, PutAway), out.place = On(eye, Place);
        }
        const auto on = [](Spot s) { return Spot{s.x + HouseOn, s.y}; };
        if (out.mode == EditMode::None && On(eye, {on(MovedTurn.a), on(MovedTurn.b)}) &&
            std::ranges::all_of(MovedTag, [&](Spot s) { return Dark(eye.At(on(s))); })) {
            out.mode = EditMode::Hand;
            out.moved = out.turn = out.house = true;
            out.place = On(eye, Place);
        }
        return out;
    }
    if (There(eye, Turn) && There(eye, Dropper) && There(eye, PutAway) && There(eye, Place) && On(eye, Dropper)) {
        // The plates of the drawer's cream are not these: they are cream, and all the same.
        out.turn = On(eye, Turn), out.put_away = On(eye, PutAway), out.place = On(eye, Place);
        out.dropper = true;
        // Nothing but the dropper can be used: it is in hand.
        out.mode = out.turn || out.put_away || out.place ? EditMode::Hand : EditMode::Dropper;
        if (out.mode == EditMode::Hand && !std::ranges::all_of(NewTag, [&](Spot s) { return Dark(eye.At(s)); }))
            return {}; // other plates, over the same spots
        return out;
    }
    // The drawer. Its page, when it shows all, has its categories at the top.
    if (!eye.Is({30, 1072}, Cream, 20) || !eye.Is({1890, 1072}, Cream, 20))
        return out;
    int lit = 0;
    for (int i = 0; i < int(EditShelfCount); ++i) {
        const Spot s{ShelfX + ShelfStep * i, ShelfY};
        const bool chosen = eye.Is(s, Lit, 10);
        if (chosen)
            out.shelf = i, ++lit;
        out.open[std::size_t(i)] = chosen || eye.Is(s, Cream, 12); // shut: grey
    }
    if (lit != 1) {
        out = {};
        out.mode = eye.Is({960, 300}, Cream, 20) ? EditMode::Full : EditMode::None;
        return out;
    }
    out.mode = EditMode::Drawer;
    int points = 0;
    for (int i = 0; i < DrawerSlots; ++i)
        if (eye.Least({SlotX + SlotStep * i, PointY}) >= PlateWhite)
            out.slot = i, ++points;
    if (points != 1) {
        out.slot = -1;
        return out;
    }
    const int x = SlotX + SlotStep * out.slot;
    out.owned = eye.Least({x + CountX - CountSide, CountY}) >= PlateWhite && eye.Least({x + CountX + CountSide, CountY}) >= PlateWhite;
    out.buy = std::ranges::count_if(BuyDisc, [&](const Spot& d) { return eye.Is({x + BuyX + d.x, BuyY + d.y}, Navy, 8); }) >= 4;
    return out;
}

namespace {
// The ink between two columns, and what tells it from another.
EditLabel CutInk(const Eye& eye, int x0, int x1, int top, int bottom, bool on_green = false) {
    constexpr int Margin = 4;
    EditLabel out;
    out.ink.width = x1 - x0 + 1 + 2 * Margin, out.ink.height = bottom - top;
    out.ink.r.resize(std::size_t(out.ink.width) * std::size_t(out.ink.height));
    out.hash = 0xCBF29CE484222325ull;
    for (int y = 0; y < out.ink.height; ++y)
        for (int x = Margin; x < out.ink.width - Margin; ++x) {
            const int red = eye.Raw(x0 + x - Margin, top + y)[0];
            const auto v = on_green ? std::uint8_t(255 - InkOver(std::uint8_t(std::max(0, red - NameGreen.r) * 255 / (255 - NameGreen.r)))) : InkOver(std::uint8_t(red));
            out.ink.r[std::size_t(y) * std::size_t(out.ink.width) + std::size_t(x)] = v;
            out.hash = (out.hash ^ std::uint64_t(v >> 4)) * 0x100000001B3ull;
        }
    out.hash = (out.hash ^ std::uint64_t(out.ink.width)) * 0x100000001B3ull;
    return out;
}
} // namespace

std::optional<EditLabel> LabelOf(const std::uint8_t* frame, const EditSight& sight) {
    const bool drawer = sight.mode == EditMode::Drawer && sight.slot >= 0;
    if (!frame || (!drawer && sight.mode != EditMode::Hand && sight.mode != EditMode::Dropper))
        return std::nullopt;
    const Eye eye{frame};
    const Rgb ground = drawer ? White : Rgb{255, 243, 205};
    if (sight.moved) { // white on green
        int x0 = 1 << 20, x1 = -1;
        for (int x = BarLeft; x < BarRight && (x1 < 0 || x - x1 < LabelGap); ++x)
            for (int y = GreenTop; y < GreenBottom; ++y) {
                const auto c = eye.At({x, y});
                if (c.g < 140) // neither: the bar has ended
                    return x1 - x0 < 6 ? std::nullopt : std::optional{CutInk(eye, x0, x1, GreenTop, GreenBottom, true)};
                if (c.r > 150)
                    x0 = std::min(x0, x), x1 = std::max(x1, x);
            }
        return x1 - x0 < 6 ? std::nullopt : std::optional{CutInk(eye, x0, x1, GreenTop, GreenBottom, true)};
    }
    const int top = drawer ? BalloonTop : BarTop, bottom = drawer ? BalloonBottom : BarBottom;
    // A column of the line: the ground's colour, ink, or between the two; anything else ends it.
    const auto column = [&](int x) {
        int inked = 0;
        for (int y = top; y < bottom; ++y) {
            const auto* p = eye.Raw(x, y);
            const float a = float(p[0]) / 255; // the ink has no red, both grounds have all of it
            // Mixed in linear light, so a little lighter than that: only what is far from it counts.
            const int g = int(34 + float(ground.g - 34) * a), b = int(64 + float(ground.b - 64) * a);
            if (std::abs(p[1] - g) > 40 || std::abs(p[2] - b) > 40)
                return -1;
            inked += p[0] < 128;
        }
        return inked;
    };
    int x0 = 1 << 20, x1 = -1;
    if (drawer) { // from its point, both ways
        const int from = SlotX + SlotStep * sight.slot;
        int gap = 0;
        for (int x = from; x < BalloonRight && gap < LabelGap; ++x) {
            const int n = column(x);
            if (n < 0)
                break;
            gap = n ? 0 : gap + 1;
            if (n)
                x0 = std::min(x0, x), x1 = std::max(x1, x);
        }
        gap = 0;
        for (int x = from - 1; x >= BalloonLeft && gap < LabelGap; --x) {
            const int n = column(x);
            if (n < 0)
                break;
            gap = n ? 0 : gap + 1;
            if (n)
                x0 = std::min(x0, x), x1 = std::max(x1, x);
        }
    } else {
        int gap = 0;
        for (int x = BarLeft; x < BarRight; ++x) {
            const int n = column(x);
            if (n < 0 || (x1 >= 0 && gap >= LabelGap) || eye.Raw(x, (top + bottom) / 2)[2] > 240) // the disc of its number
                break;
            gap = n ? 0 : gap + 1;
            if (n)
                x0 = std::min(x0, x), x1 = std::max(x1, x);
        }
    }
    if (x1 < x0 || x1 - x0 < 6)
        return std::nullopt;
    return CutInk(eye, x0, x1, top, bottom);
}

std::optional<EditLabel> CountOf(const std::uint8_t* frame, const EditSight& sight) {
    if (!frame || sight.moved || (sight.mode != EditMode::Hand && sight.mode != EditMode::Dropper))
        return std::nullopt;
    const Eye eye{frame};
    constexpr int Line = (BarTop + BarBottom) / 2;
    const auto white = [&](int x, int y) { return eye.Least({x, y}) > 246; };
    // The disc, above its digits: 24 px over the middle it is still 40 wide.
    int x0 = BarLeft;
    while (x0 < BarRight && !(white(x0, Line - 24) && white(x0 + 6, Line - 24)))
        ++x0;
    int x1 = x0;
    while (x1 < BarRight && white(x1, Line - 24))
        ++x1;
    if (x1 - x0 < 24 || x1 - x0 > 120)
        return std::nullopt;
    int a = 1 << 20, b = -1;
    const int top = Line - 22, bottom = Line + 22;
    for (int x = x0; x < x1; ++x)
        for (int y = top; y < bottom; ++y)
            if (eye.Raw(x, y)[0] < 128)
                a = std::min(a, x), b = std::max(b, x);
    return b < a ? std::nullopt : std::optional{CutInk(eye, a, b, top, bottom)};
}

} // namespace tlc
