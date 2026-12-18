// SPDX-License-Identifier: GPL-3.0-or-later
#include "mii_sight.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <span>

namespace tlc::mii {
namespace {

struct Rgb {
    int r, g, b;
};
class Eye {
public:
    explicit Eye(const ScreenView& v) : rgba_{v.rgba}, step_{v.step}, row_{ScreenWidth / v.step} {}
    Rgb At(int x, int y) const { // the even pixel at or before it
        const auto* p = rgba_ + (std::size_t((y & ~1) / step_) * std::size_t(row_) + std::size_t((x & ~1) / step_)) * 4;
        return {p[0], p[1], p[2]};
    }

private:
    const std::uint8_t* rgba_;
    int step_, row_;
};
constexpr bool In(int v, int low, int high) { return v >= low && v <= high; }
constexpr bool Near(const Rgb& a, const Rgb& b, int by) {
    return In(a.r - b.r, -by, by) && In(a.g - b.g, -by, by) && In(a.b - b.b, -by, by);
}

// Files: P_Sheet_00, 108 wide; film: #FFC100 and its shapes none. The parts, 94 px apart.
constexpr Rgb Strip{255, 193, 0};
constexpr int StripNear = 14, PartX = 58, PartY = 132, PartStep = 94;
// On a tile of the column: beside its icon, away from the "Y" of its corner and from the hand (film).
constexpr std::array<Point, 8> PartSpots{{{-36, 0}, {-36, 18}, {-34, 28}, {-20, 38}, {0, 38}, {0, -38}, {38, -20}, {44, 0}}};
constexpr bool Cream(const Rgb& c) { return c.r >= 238 && c.g >= 224 && In(c.b, 160, 225); } // #FFF3CD to #FFEEBB
constexpr bool IsStrip(const Rgb& c) { return Near(c, Strip, StripNear); }
constexpr bool IsOrange(const Rgb& c) { return c.r >= 235 && In(c.g, 106, 150) && c.b < 60; } // #FF8000

// Files and film: the buttons of the adjustments, and where their plates show whatever the arrows on them.
constexpr std::array<int, 2> PadX{1701, 1833};
constexpr std::array<int, PadRows> PadY{430, 531, 631, 731, 831};
constexpr std::array<Point, 9> PadSpots{{{-40, -36}, {-20, -38}, {0, -38}, {20, -38}, {40, -36}, {-36, 32}, {-18, 34}, {0, 34}, {-50, -20}}};
Tile PadTile(const Rgb& c) {
    if (c.r >= 244 && c.g >= 246 && c.b >= 236)
        return Tile::Plain;
    if (c.r >= 240 && In(c.g, 160, 214) && In(c.b, 62, 132)) // #FFB44D and #FFCD73: the highlight of the whole editor
        return Tile::Aimed;
    return c.r >= 244 && In(c.g, 224, 249) && In(c.b, 160, 235) ? Tile::Pale : Tile::Unread;
}
// Files and film: the skin colours, in two columns; at rest, and the one in use under its ring.
constexpr std::array<int, 2> QuickX{1713, 1821};
constexpr int QuickY = 399, QuickStep = 102;
// Files: the large palette.
constexpr int CellX = 1058, CellY = 187, CellWide = 86, CellHigh = 88;
constexpr Rgb PaletteGround{255, 248, 237}; // #FFEFD7 linear
// Files: "X undo" among the keys of the top; film: pale at (231, 218, 182).
constexpr int UndoX = 610, UndoY = 53;
// Film: the orange mark of the sub-tabs, between L and R.
constexpr int TabY = 122, TabLeft = 760, TabRight = 1640;
// Files: the settings of the personality; linear, as in the layout, then encoded.
constexpr int StepX = 1086, StepWide = 74, TraitY = 220, TraitHigh = 120;
constexpr std::array<Rgb, TraitSteps> StepColours{{{0x73, 0xD2, 0x91}, {0x8B, 0xE4, 0xA6}, {0xA9, 0xEE, 0xBE}, {0xC3, 0xEE, 0xD0},
                                                  {0xFF, 0xCE, 0x99}, {0xFF, 0xBF, 0x76}, {0xFE, 0xAF, 0x56}, {0xFF, 0xA2, 0x38}}};
constexpr Rgb StepChosen{0xFE, 0x58, 0x00};
constexpr std::array<Point, 4> StepSpots{{{-16, -22}, {2, -22}, {20, 20}, {-20, 20}}};

template <std::size_t N>
std::optional<std::uint32_t> Flat(const Eye& eye, int x, int y, const std::array<Point, N>& spots, int by) {
    const auto first = eye.At(x + spots[0].x, y + spots[0].y);
    int off = 0;
    for (const auto& s : spots)
        off += !Near(eye.At(x + s.x, y + s.y), first, by);
    if (off > 1) // ours: an edge of the hand
        return std::nullopt;
    return std::uint32_t(first.r) << 16 | std::uint32_t(first.g) << 8 | std::uint32_t(first.b);
}
constexpr std::array<Point, 6> FillSpots{{{0, -10}, {-18, -14}, {14, -18}, {-20, 8}, {-8, 2}, {-6, 16}}};

// The column: nothing else of the game has nine pale icons and an orange one there. False: not the editor.
bool Column(const Eye& eye, Sight& out) {
    int strip = 0, turning = 0; // one tile at a time is on its way from one look to the other (film: one picture)
    for (int i = -1; i <= int(Parts); ++i)
        for (const int x : {4, 8})
            strip += IsStrip(eye.At(x, std::clamp(PartY + PartStep * i, 20, 1060)));
    if (strip < 22)
        return false;
    for (std::size_t i = 0; i < Parts; ++i) {
        const int y = PartY + PartStep * int(i);
        int cream = 0, plain = 0, ink = 0, light = 0;
        for (const auto& s : PartSpots) {
            const auto c = eye.At(PartX + s.x, y + s.y);
            cream += Cream(c), plain += IsStrip(c);
        }
        for (int b = -26; b <= 26; b += 4)
            for (int a = -30; a <= 30; a += 4) {
                const auto c = eye.At(PartX + 4 + a, y + b);
                ink += IsOrange(c), light += Cream(c);
            }
        if (cream >= 4 && plain <= 2) {
            if (out.part || ink < 2) // the nose is a thin line
                return false;
            out.part = i;
        } else if (plain < 5) {
            if (++turning > 1)
                return false;
        } else if (ink >= 4 && light < 3) {
            if (out.hovered)
                return false;
            out.hovered = i;
        } else if (light < 4) {
            if (++turning > 1)
                return false;
        }
    }
    return out.part.has_value();
}
void ReadPalette(const Eye& eye, Sight& out) {
    int ground = 0;
    for (std::size_t r = 0; r + 1 < PaletteSide; ++r)
        for (std::size_t c = 0; c + 1 < PaletteSide; ++c)
            ground += Near(eye.At(CellX + CellWide / 2 + CellWide * int(c), CellY + CellHigh / 2 + CellHigh * int(r)), PaletteGround, 8);
    if (ground < 70) // of 81
        return;
    std::size_t read = 0;
    for (std::size_t i = 0; i < Cells; ++i)
        read += (out.palette[i] = Flat(eye, CellX + CellWide * int(i % PaletteSide), CellY + CellHigh * int(i / PaletteSide), FillSpots, 10)).has_value();
    if (read < Cells * 9 / 10)
        out.palette = {};
    else
        out.mode = Mode::Palette;
}
void ReadSide(const Eye& eye, Sight& out) {
    std::size_t read = 0;
    for (std::size_t i = 0; i < Pads; ++i) {
        std::array<int, 4> votes{};
        for (const auto& s : PadSpots) {
            const int side = i % 2 ? -1 : 1; // rounded on the outside
            ++votes[std::size_t(PadTile(eye.At(PadX[i % 2] + side * s.x, PadY[i / 2] + s.y)))];
        }
        for (std::size_t t = 1; t < votes.size(); ++t)
            if (votes[t] + 2 >= int(PadSpots.size()))
                out.pad[i] = Tile(t), ++read;
    }
    // The ground of the page is as pale as a button that is not to be pressed: one at least must be white.
    if (read < Pads - 1 || std::ranges::none_of(out.pad, [](auto t) { return t == Tile::Plain || t == Tile::Aimed; }))
        out.pad = {};
    if (out.HasPad())
        return;
    read = 0;
    std::size_t paper = 0;
    for (std::size_t i = 0; i < Quick; ++i) {
        out.quick[i] = Flat(eye, QuickX[i % 2], QuickY + QuickStep * int(i / 2), FillSpots, 12);
        read += out.quick[i].has_value();
        paper += out.quick[i] && Cream({int(*out.quick[i] >> 16), int(*out.quick[i] >> 8 & 255), int(*out.quick[i] & 255)});
    }
    if (read < Quick - 1 || paper > 1)
        out.quick = {};
}
bool ReadNature(const Eye& eye, Sight& out) {
    int tiles = 0;
    for (std::size_t t = 0; t < Traits; ++t) {
        for (std::size_t s = 0; s < TraitSteps; ++s) {
            int rest = 0, chosen = 0;
            for (const auto& p : StepSpots) {
                const auto c = eye.At(StepX + StepWide * int(s) + p.x, TraitY + TraitHigh * int(t) + p.y);
                rest += Near(c, StepColours[s], 12), chosen += Near(c, StepChosen, 14);
            }
            tiles += rest >= 3 || chosen >= 3;
            if (chosen >= 3) {
                if (out.nature[t])
                    return out.nature = {}, false;
                out.nature[t] = std::uint8_t(s + 1);
            }
        }
        if (tiles < int(t + 1) * int(TraitSteps) - 2)
            return out.nature = {}, false;
    }
    return true;
}

// Film: the hand, always upright and opaque. From the tip of its finger; its white, its dark edge (60 pictures of it).
constexpr std::array<Point, 12> HandWhite{{{36, 14}, {44, -8}, {58, 12}, {24, 32}, {44, 32}, {22, 14}, {46, 6}, {48, 20}, {34, 26}, {36, 0}, {28, 6}, {54, 2}}};
constexpr std::array<Point, 16> HandDark{{{62, 2}, {48, 38}, {14, 16}, {32, -12}, {2, -8}, {24, 40}, {62, 22}, {50, -12}, {16, 0}, {4, 6}, {36, 42}, {22, 24}, {28, -2}, {10, 26}, {40, -16}, {56, -6}}};
constexpr int HandMisses = 4;
// Where its tip stands from the middle of what it points at: film, the column (14, 28), the list (22, 67).
constexpr int TipX = 14, TipY = 28;

} // namespace

std::optional<std::size_t> Sight::Aimed() const {
    const auto at = std::ranges::find(pad, Tile::Aimed);
    if (at == pad.end() || std::find(at + 1, pad.end(), Tile::Aimed) != pad.end())
        return std::nullopt;
    return std::size_t(at - pad.begin());
}

Sight SightOf(const ScreenView& view) {
    Sight out;
    if (!view.rgba)
        return out;
    const Eye eye{view};
    if (!Column(eye, out)) {
        out = {};
        if (ReadNature(eye, out))
            out.mode = Mode::Nature;
        return out;
    }
    out.mode = Mode::Face;
    ReadPalette(eye, out);
    if (out.mode == Mode::Palette)
        return out;
    ReadSide(eye, out);
    for (int x = TabLeft; x < TabRight && !out.tab; x += 4)
        if (IsOrange(eye.At(x, TabY)) && IsOrange(eye.At(x + 8, TabY)))
            out.tab = x;
    int dark = 0;
    for (const auto& p : {Point{-12, 0}, Point{12, 0}, Point{0, -12}, Point{0, 12}}) {
        const auto c = eye.At(UndoX + p.x, UndoY + p.y);
        dark += c.r < 110 && c.g < 120 && c.b < 130; // #002240, as the keys beside it
    }
    out.undo = dark >= 3;
    return out;
}

std::optional<Point> HandOf(const ScreenView& view) {
    if (!view.rgba)
        return std::nullopt;
    const Eye eye{view};
    const auto white = [](const Rgb& c) { return c.r >= 222 && c.g >= 222 && c.b >= 222; };
    const auto dark = [](const Rgb& c) { return c.r < 110 && c.g < 110 && c.b < 125; };
    std::optional<Point> best;
    int least = HandMisses + 1;
    for (int y = 20; y < ScreenHeight - 46; y += 2) // the tip of a hand whose palm is over the edge is not looked for
        for (int x = 40; x < ScreenWidth - 46; x += 2) { // on the right column of buttons its side may be over the edge
            if (!white(eye.At(x + HandWhite[0].x, y + HandWhite[0].y)) || !white(eye.At(x + HandWhite[1].x, y + HandWhite[1].y)))
                continue;
            int misses = 0;
            for (const auto& p : HandDark)
                if ((misses += x + p.x < ScreenWidth && !dark(eye.At(x + p.x, y + p.y))) >= least)
                    break;
            for (const auto& p : HandWhite)
                if (misses < least)
                    misses += x + p.x < ScreenWidth && !white(eye.At(x + p.x, y + p.y));
            if (misses < least)
                least = misses, best = Point{x, y};
        }
    return best;
}

namespace {
// The cell of a row of `count`, `step` apart from `first`; -1: between two.
int CellOf(int v, int first, int step, int count, int slack) {
    const int i = int(std::lround(double(v - first) / step));
    return i >= 0 && i < count && std::abs(v - first - i * step) <= slack ? i : -1;
}
} // namespace

Place PlaceOf(const Sight& sight, const Point& tip) {
    using Zone = Place::Zone;
    if (sight.mode == Mode::Palette) {
        const int c = CellOf(tip.x, CellX + TipX + 4, CellWide, int(PaletteSide), 26), r = CellOf(tip.y, CellY + TipY, CellHigh, int(PaletteSide), 28);
        return c >= 0 && r >= 0 ? Place{Zone::Palette, c, r} : Place{};
    }
    if (sight.mode != Mode::Face)
        return {};
    if (In(tip.x, PartX, PartX + 34)) {
        const int row = CellOf(tip.y, PartY + TipY, PartStep, int(Parts), 14);
        return row >= 0 ? Place{Zone::Column, 0, row} : Place{};
    }
    if (tip.x >= 1640) {
        const int x = tip.x - TipX - 6;
        if (sight.HasQuick())
            return {Zone::Side, x > (QuickX[0] + QuickX[1]) / 2, int(std::lround(double(tip.y - TipY - QuickY) / QuickStep))};
        if (const auto at = sight.Aimed()) // the highlight says it better
            return PlaceOfPad(*at);
        return {Zone::Side, x > (PadX[0] + PadX[1]) / 2, int(std::lround(double(tip.y - TipY - PadY[0]) / 100.))};
    }
    if (tip.x >= 760) // film: 888, 1044, 1197, 1350
        return {Zone::List, std::clamp(int(std::lround((tip.x - 888) / 154.)), 0, 4), 0};
    return {};
}
Place PlaceOfPart(std::size_t part) { return {Place::Zone::Column, 0, int(part)}; }
Place PlaceOfPad(std::size_t pad) { return {Place::Zone::Side, int(pad % 2), int(pad / 2)}; }
Place PlaceOfQuick(std::size_t quick) { return {Place::Zone::Side, int(quick % 2), int(quick / 2)}; }
Place PlaceOfCell(std::size_t cell) { return {Place::Zone::Palette, int(cell % PaletteSide), int(cell / PaletteSide)}; }

} // namespace tlc::mii
