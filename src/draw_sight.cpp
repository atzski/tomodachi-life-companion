// SPDX-License-Identifier: GPL-3.0-or-later
#include "draw_sight.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <span>

namespace tlc::brush {
namespace {

struct Rgb {
    int r, g, b;
};
struct Point {
    int x, y;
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

// Files: P_MenuBar_00, over the whole width, y -10 to 170. Between the top of the screen and the tiles, and under them.
constexpr Rgb Bar{255, 184, 0};
constexpr int BarTop = 12, BarBottom = 162, BarLeft = 300, BarRight = 1600, BarSamples = 14, BarNear = 6;
// Files: the centres. The tools of the artist's mode, those of the simple one, undo and redo of both.
constexpr Point Undo{92, 94}, Redo{221, 94};
constexpr std::array<int, Tools> ArtistX{408, 528, 649, 769, 889, 1010, 1131, 1252, 1373, 1494};
constexpr int ArtistY = 93;
constexpr int MostHidden = 2; // ours: the make-up may leave some out, nothing says which
struct Light {
    Tool tool;
    int x;
};
constexpr std::array<Light, 4> LightX{{{Tool::Stamp, 681}, {Tool::Paint, 801}, {Tool::Pen, 922}, {Tool::Eraser, 1043}}};
constexpr int LightY = 91;
constexpr Point ModeButton{1248, 93}; // "Artist", in the simple mode only, 252 x 140
// Files: the nine colours, in the column on the right.
constexpr int SlotX = 1847, SlotY = 249;
constexpr float SlotStep = 93.75f;
// Files: the canvas, 768 wide in its frame of 808.
constexpr int CanvasX = 576, CanvasY = 230, CanvasStep = 768 / Sight::Grid;

// Where a tile shows its own colour whatever its icon, its small arrow or its key say (from the textures).
constexpr std::array<Point, 9> ToolSpots{{{-42, -42}, {46, 24}, {-37, 42}, {32, -48}, {-48, 1}, {48, -14}, {-5, -46}, {-40, -19}, {7, 45}}};
constexpr std::array<Point, 6> UndoSpots{{{0, -50}, {7, 43}, {52, -7}, {-41, -13}, {5, 0}, {33, -37}}};
constexpr std::array<Point, 6> RedoSpots{{{0, -50}, {-8, 43}, {-49, -1}, {40, -13}, {-10, 35}, {-39, 25}}};
// [MII] Film of the make-up: the ring of a colour at rest; the one of the colour in use, smaller and 4 px lower.
constexpr std::array<Point, 8> RingSpots{{{-27, 29}, {-13, 34}, {-2, 34}, {10, 32}, {-13, -34}, {-5, -35}, {14, -40}, {23, -39}}};
constexpr std::array<Point, 8> UsedSpots{{{-31, 32}, {-19, 38}, {-5, 39}, {9, 38}, {-22, -28}, {-10, -29}, {13, -33}, {25, -34}}};
constexpr std::array<Point, 5> FillSpots{{{0, 0}, {24, -22}, {-8, 12}, {24, 3}, {-10, -20}}};

// Files: white; amber from #FFE253 to #FFF1A8 as it pulses; #FF8000; white at 50 of 255 over the bar, whether the
// game mixes it in linear light or not.
Tile TileOf(const Rgb& c) {
    const auto in = [](int v, int low, int high) { return v >= low && v <= high; };
    if (c.r < 244)
        return Tile::Unread;
    if (c.g >= 240 && c.b >= 225)
        return Tile::Plain;
    if (in(c.g, 218, 246) && in(c.b, 60, 190))
        return Tile::Aimed;
    if (in(c.g, 112, 144) && c.b < 40)
        return Tile::Active;
    if (in(c.g, 188, 211) && in(c.b, 35, 170)) // [MII] film: up to 157
        return Tile::Pale;
    return Tile::Unread;
}
// What most of the spots agree on: all but two.
Tile Vote(const Eye& eye, Point centre, std::span<const Point> spots) {
    std::array<std::size_t, 5> votes{};
    for (const auto& s : spots)
        ++votes[std::size_t(TileOf(eye.At(centre.x + s.x, centre.y + s.y)))];
    for (std::size_t i = 1; i < votes.size(); ++i)
        if (votes[i] + 2 >= spots.size())
            return Tile(i);
    return Tile::Unread;
}
std::optional<std::uint32_t> Fill(const Eye& eye, Point centre) {
    const auto first = eye.At(centre.x, centre.y);
    for (const auto& s : FillSpots) {
        const auto c = eye.At(centre.x + s.x, centre.y + s.y);
        if (std::max({std::abs(c.r - first.r), std::abs(c.g - first.g), std::abs(c.b - first.b)}) > 12)
            return std::nullopt; // something is over it
    }
    return std::uint32_t(first.r) << 16 | std::uint32_t(first.g) << 8 | std::uint32_t(first.b);
}
std::optional<std::size_t> Only(std::span<const Tile> tiles, Tile wanted) {
    const auto at = std::ranges::find(tiles, wanted);
    if (at == tiles.end() || std::find(at + 1, tiles.end(), wanted) != tiles.end())
        return std::nullopt;
    return std::size_t(at - tiles.begin());
}

} // namespace

std::optional<std::size_t> Sight::Active(bool slot) const {
    return slot ? Only(slots, Tile::Active) : Only(tools, Tile::Active);
}
std::optional<std::size_t> Sight::Aimed(bool slot) const { return slot ? Only(slots, Tile::Aimed) : Only(tools, Tile::Aimed); }

Sight SightOf(const ScreenView& view, bool canvas) {
    Sight out;
    if (!view.rgba)
        return out;
    const Eye eye{view};
    int bar = 0;
    for (int i = 0; i < BarSamples; ++i)
        for (const int y : {BarTop, BarBottom}) {
            const auto c = eye.At(BarLeft + (BarRight - BarLeft) * i / (BarSamples - 1), y);
            bar += std::abs(c.r - Bar.r) <= BarNear && std::abs(c.g - Bar.g) <= BarNear && c.b <= BarNear;
        }
    if (bar < 2 * BarSamples - 3)
        return out;
    out.undo = Vote(eye, Undo, UndoSpots);
    out.redo = Vote(eye, Redo, RedoSpots);
    if (out.undo == Tile::Unread || out.redo == Tile::Unread)
        return {};
    for (std::size_t i = 0; i < Tools; ++i)
        out.tools[i] = Vote(eye, {ArtistX[i], ArtistY}, ToolSpots);
    if (std::ranges::count(out.tools, Tile::Unread) <= MostHidden) {
        out.mode = Mode::Artist;
        for (std::size_t i = 0; i < Slots; ++i) {
            const Point at{SlotX, SlotY + int(std::lround(SlotStep * float(i)))};
            out.slots[i] = Vote(eye, at, RingSpots);
            if (out.slots[i] == Tile::Unread && Vote(eye, at, UsedSpots) == Tile::Active)
                out.slots[i] = Tile::Active;
            if (out.slots[i] != Tile::Unread)
                out.colours[i] = Fill(eye, at);
        }
        if (std::ranges::count(out.slots, Tile::Unread) > 2) // another panel over them
            out.slots = {}, out.colours = {};
    } else {
        out.tools = {};
        std::size_t read = 0;
        for (const auto& l : LightX)
            read += (out.tools[std::size_t(l.tool)] = Vote(eye, {l.x, LightY}, ToolSpots)) != Tile::Unread;
        int button = 0; // the plate of "Artist", around its words
        for (const int x : {-100, 100})
            for (const int y : {-38, 30}) // [MII] film: its plate is 92 high
                button += TileOf(eye.At(ModeButton.x + x, ModeButton.y + y)) != Tile::Unread;
        if (read < LightX.size() || button < 3)
            return {};
        out.mode = Mode::Simple;
    }
    for (int y = 0; canvas && y < CanvasStep * Sight::Grid; y += 2) // the thinnest pen is a few pixels wide
        for (int x = 0; x < CanvasStep * Sight::Grid; x += 2) {
            const auto c = eye.At(CanvasX + x, CanvasY + y);
            auto& sum = out.canvas[std::size_t(y / CanvasStep * Sight::Grid + x / CanvasStep)];
            sum = (sum ^ unsigned(c.r << 16 | c.g << 8 | c.b)) * 16777619u;
        }
    return out;
}

int Changed(const Sight& a, const Sight& b) {
    int x0 = Sight::Grid, y0 = Sight::Grid, x1 = -1, y1 = -1;
    for (int y = 0; y < Sight::Grid; ++y)
        for (int x = 0; x < Sight::Grid; ++x)
            if (const auto i = std::size_t(y * Sight::Grid + x); a.canvas[i] != b.canvas[i])
                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    return x1 < 0 ? 0 : (std::max(x1 - x0, y1 - y0) + 1) * CanvasStep;
}

} // namespace tlc::brush
