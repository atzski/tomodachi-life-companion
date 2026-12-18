// SPDX-License-Identifier: GPL-3.0-or-later
#include "build_draw.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <utility>

#include "canvas.h"

namespace tlc {
namespace {

using Canvas = GameArt::Canvas;
using draw::Colour;

// Button_CategoryIcon_00: its cream, and its orange once chosen.
const Colour Cream = draw::Raw(255, 228, 155), Lit = draw::Raw(255, 55, 0);

// The visible part of an icon: x0, y0, x1, y1, ends excluded.
std::array<int, 4> Visible(const Picture& p) {
    std::array<int, 4> r{int(p.width), int(p.height), 0, 0};
    for (int y = 0; y < int(p.height); ++y)
        for (int x = 0; x < int(p.width); ++x)
            if (p.rgba[(std::size_t(y) * p.width + std::size_t(x)) * 4 + 3] > 24) {
                r[0] = std::min(r[0], x), r[1] = std::min(r[1], y);
                r[2] = std::max(r[2], x + 1), r[3] = std::max(r[3], y + 1);
            }
    return r[0] < r[2] ? r : std::array<int, 4>{0, 0, int(p.width), int(p.height)};
}
// Its visible part around (cx, cy), as large as the box takes it, 1.15 times its own size at most.
void Icon(Canvas& c, const Picture& p, float cx, float cy, float width, float height, float alpha) {
    if (p.width < 2 || p.height < 2)
        return;
    const auto seen = Visible(p);
    const float iw = float(seen[2] - seen[0]), ih = float(seen[3] - seen[1]), k = std::min({width / iw, height / ih, 1.15f});
    const float x0 = cx - iw * k / 2, y0 = cy - ih * k / 2;
    const auto& linear = draw::LinearTable();
    c.Paint(x0, y0, iw * k, ih * k, [&](float x, float y, Colour& out) {
        const float u = std::clamp((x - x0) / k + float(seen[0]) - .5f, 0.f, float(p.width - 1)),
                    v = std::clamp((y - y0) / k + float(seen[1]) - .5f, 0.f, float(p.height - 1));
        const auto ix = std::min(std::uint32_t(u), p.width - 2), iy = std::min(std::uint32_t(v), p.height - 2);
        const float tx = u - float(ix), ty = v - float(iy);
        float sum[4]{};
        for (std::uint32_t j = 0; j < 2; ++j)
            for (std::uint32_t i = 0; i < 2; ++i) {
                const auto* s = p.rgba.data() + (std::size_t(iy + j) * p.width + ix + i) * 4;
                const float a = float(s[3]) / 255 * (i ? tx : 1 - tx) * (j ? ty : 1 - ty);
                sum[0] += linear[s[0]] * a, sum[1] += linear[s[1]] * a, sum[2] += linear[s[2]] * a, sum[3] += a;
            }
        if (sum[3] <= 0)
            return 0.f;
        out = {sum[0] / sum[3], sum[1] / sum[3], sum[2] / sum[3], 1};
        return sum[3] * alpha;
    });
}
// A sign `side` wide around (cx, cy), turned by `quarters` clockwise, four samples a pixel. `half`: its left (-1) or its
// right (1) alone, in the middle.
void Mark(Canvas& c, const Mask& m, float cx, float cy, float side, const Colour& colour, bool mirror = false, int quarters = 0,
          int half = 0) {
    const float k = float(std::max(m.width, m.height)) / side;
    c.Paint(cx - side / 2, cy - side / 2, side, side, [&](float x, float y, Colour& out) {
        out = colour;
        float sum = 0;
        for (const float dy : {-.25f, .25f})
            for (const float dx : {-.25f, .25f}) {
                float u = (x + dx - cx) * (mirror ? -1 : 1), v = y + dy - cy;
                if (half)
                    u += float(half) * side / 4;
                if (u * float(half) < 0)
                    continue;
                for (int i = 0; i < quarters; ++i)
                    u = std::exchange(v, -u);
                u = u * k + float(m.width) / 2, v = v * k + float(m.height) / 2;
                if (u >= 0 && v >= 0 && u < float(m.width) && v < float(m.height))
                    sum += m.At(u, v);
            }
        return sum / 4;
    });
}
void Pilled(Canvas& c, float x, float y, float w, float h, const Colour& colour) {
    c.Paint(x, y, w, h, [&](float px, float py, Colour& out) {
        out = colour;
        const float r = h / 2, qx = std::max(0.f, std::abs(px - x - w / 2) - w / 2 + r);
        return std::clamp(r + .5f - std::hypot(qx, py - y - r), 0.f, 1.f);
    });
}
void Disc(Canvas& c, float cx, float cy, float r, const Colour& colour) {
    c.Paint(cx - r - 1, cy - r - 1, 2 * r + 2, 2 * r + 2, [&](float x, float y, Colour& out) {
        out = colour;
        return std::clamp(r + .5f - std::hypot(x - cx, y - cy), 0.f, 1.f);
    });
}
// How many: large, white on the game's navy.
void Number(Canvas& c, float x, float cy, int count, bool off) {
    const auto text = std::to_string(std::clamp(count, 0, 999));
    const float h = 56, w = std::max(h, c.Width(text, .72f * 48) + 28);
    Colour back = draw::Ink;
    back.a = off ? .35f : 1.f;
    Pilled(c, x, cy - h / 2, w, h, back);
    c.Text(x + w / 2, cy, text, {.72f, draw::White}, 1, w - 12);
}

} // namespace

Picture BuildArt::Card(const std::string& icon, int count, Look look) const {
    Canvas c{art_, CardWidth, CardHeight};
    const float w = CardWidth - 8, h = CardHeight - 10;
    c.Box(art_.MiddleCorner(), 4, 8, w, h, draw::Shadow);
    c.Box(art_.MiddleCorner(), 4, 3, w, h, look == Look::Chosen ? Lit : Colour(draw::White));
    if (look == Look::Chosen)
        c.Box(art_.MiddleCorner(), 12, 11, w - 16, h - 16, draw::White);
    if (const auto p = icon.empty() || !icons_ ? nullptr : icons_(icon, 256))
        Icon(c, *p, CardWidth / 2.f, CardHeight / 2.f - 4, 232, 212, look == Look::Off ? .35f : 1.f);
    Number(c, 20, CardHeight - 48, count, look == Look::Off);
    return c.Finish();
}

std::optional<Picture> BuildArt::Shelf(std::size_t shelf, bool chosen) const {
    if (!art_.HasItems() || shelf > 4)
        return std::nullopt;
    Canvas c{art_, ShelfSide, ShelfSide};
    Mark(c, art_.DropBase(), ShelfSide / 2.f, ShelfSide / 2.f, ShelfSide - 2, chosen ? Lit : Cream);
    if (shelf == 0) { // the sign of the elements
        const auto icon = LayoutPictures(read_, "Button_IEBbuild_00", {"IconBuild^w"}, astc_, 76);
        if (!icon)
            return std::nullopt;
        const auto& p = icon->front();
        c.Lay(p, (ShelfSide - int(p.width)) / 2, (ShelfSide - int(p.height)) / 2);
        return c.Finish();
    }
    if (cache_.shelves.empty()) { // in the order of EditShelf
        auto masks = LayoutMasks(read_, "Menu_Item_00", {"IconCatObj^s", "IconCatFence^s", "IconCatPlant^s", "IconCatFacility^s"});
        if (!masks)
            return std::nullopt;
        cache_.shelves = std::move(*masks);
    }
    Mark(c, cache_.shelves[shelf - 1], ShelfSide / 2.f, ShelfSide / 2.f, 74, draw::Ink);
    return c.Finish();
}

// As the game's own cursor is while it is in hand: white, outlined.
bool BuildArt::Dropper(Canvas& c, float cx, float cy, float side, float alpha) const {
    const auto p = LayoutPictures(read_, "Island_Cursor_00", {"UGCEditor_IconCursorDropper00^w"}, astc_);
    if (p)
        Icon(c, p->front(), cx, cy, side, side, alpha);
    return p.has_value();
}

const Mask* BuildArt::Sign(BuildTool tool) const {
    if (cache_.tools.empty()) {
        // The editor's own signs: its arrow back, its view from above, its turn, its little arrow; and
        // the way back of the menus.
        constexpr std::array<std::pair<const char*, const char*>, 5> From{
            {{"Island_Edit_01", "IconIslandToolArrow_01^s"},
             {"Island_Edit_01", "IconIslandToolBirdView^s"},
             {"Button_IETool_00", "IconIslandTool_10^s"},
             {"Button_IEToolOption_00", "IconIslandDetail_00^s"},
             {"Common_FooterKey_00", "IconFooterBack^s"}}};
        std::vector<Mask> got;
        for (const auto& [layout, name] : From) {
            auto one = LayoutMasks(read_, layout, {name});
            if (!one)
                return nullptr;
            got.push_back(std::move(one->front()));
        }
        cache_.tools = std::move(got);
    }
    switch (tool) {
    case BuildTool::Undo:
    case BuildTool::Redo: return &cache_.tools[0];
    case BuildTool::Above: return &cache_.tools[1];
    case BuildTool::TurnLeft:
    case BuildTool::TurnRight: return &cache_.tools[2];
    case BuildTool::Back: return &cache_.tools[4];
    default: return &cache_.tools[3];
    }
}

std::optional<Picture> BuildArt::Plate(BuildTool tool, Look look, int width, int height) const {
    const auto* sign = Sign(tool);
    if (!sign)
        return std::nullopt;
    Canvas c{art_, width, height};
    const float w = float(width) - 8, h = float(height) - 12;
    const bool off = look == Look::Off, place = tool == BuildTool::Place;
    if (!off)
        c.Box(art_.MiddleCorner(), 4, 9, w, h, draw::Shadow);
    c.Box(art_.MiddleCorner(), 4, 3, w, h,
          off ? Colour{1, 1, 1, .45f} : look == Look::Chosen || place ? Lit : Colour(draw::White));
    Colour ink = (place || look == Look::Chosen) && !off ? draw::White : draw::Ink;
    ink.a = off ? .3f : 1.f;
    const float cx = float(width) / 2, cy = 3 + h / 2;
    // The game's own word, on the plates it writes one on.
    if (const char* word = place ? "T_BtnSet_Create00" : tool == BuildTool::PutAway ? "T_BtnPutAway_00" : tool == BuildTool::Undo ? "T_BtnPutAway_01" : nullptr) {
        if (const auto at = words_.find(std::string("Island_Edit_01/") + word); at != words_.end())
            c.Text(cx, cy, at->second, {place ? 1.15f : .95f, ink}, 1, w - 40);
        return c.Finish();
    }
    if (tool == BuildTool::Dropper) {
        if (!Dropper(c, cx, cy, 92, off ? .3f : 1.f))
            return std::nullopt;
        return c.Finish();
    }
    const int half = tool == BuildTool::TurnLeft ? -1 : tool == BuildTool::TurnRight ? 1 : 0; // of "L" and of "R"
    Mark(c, *sign, cx, cy, half ? 124.f : std::min(h * .78f, 96.f), ink, false, 0, half);
    return c.Finish();
}

std::optional<Picture> BuildArt::Pad(const std::string& icon, std::optional<int> count, bool dropper) const {
    const auto* arrow = Sign(BuildTool::Count);
    if (!arrow)
        return std::nullopt;
    constexpr float S = PadSide, M = S / 2;
    Canvas c{art_, PadSide, PadSide};
    Disc(c, M, M + 6, M - 10, draw::Shadow);
    Disc(c, M, M - 2, M - 10, draw::White);
    Disc(c, M, M - 2, M - 26, Cream);
    Disc(c, M, M - 2, 190, draw::White); // BuildPage::Slow: the cross inside, the stick outside
    for (int q = 0; q < 4; ++q) {        // up, right, down, left
        const float dx = q == 1 ? 1.f : q == 3 ? -1.f : 0.f, dy = q == 0 ? -1.f : q == 2 ? 1.f : 0.f;
        Mark(c, *arrow, M + dx * 296, M - 2 + dy * 296, 112, draw::Ink, false, q);
    }
    if (dropper) {
        if (!Dropper(c, M, M - 2, 180, 1))
            return std::nullopt;
    } else if (const auto p = icon.empty() || !icons_ ? nullptr : icons_(icon, 256))
        Icon(c, *p, M, M - 2, 250, 250, 1);
    if (count && !dropper)
        Number(c, M + 74, M + 118, *count, false);
    return c.Finish();
}
Picture BuildArt::Knob() const {
    Canvas c{art_, KnobSide, KnobSide};
    constexpr float M = KnobSide / 2.f;
    Colour ring = draw::Orange;
    ring.a = .55f;
    Disc(c, M, M, M - 2, ring);
    Disc(c, M, M, M - 14, Colour{1, 1, 1, .35f});
    return c.Finish();
}

std::optional<Picture> BuildArt::Pill(const std::vector<std::pair<BuildTool, Look>>& tools) const {
    Canvas c{art_, int(tools.size()) * SignSide + 2 * PillSide, SignSide};
    Pilled(c, 0, 0, float(c.w), SignSide, draw::Seen(0x00142E, .80f));
    for (std::size_t i = 0; i < tools.size(); ++i) {
        const auto [tool, look] = tools[i];
        const auto* sign = Sign(tool);
        if (!sign)
            return std::nullopt;
        const float cx = float(PillSide + int(i) * SignSide + SignSide / 2), cy = SignSide / 2.f;
        if (look == Look::Chosen)
            Disc(c, cx, cy, 35, Lit);
        Mark(c, *sign, cx, cy, 58, look == Look::Off ? Colour{1, 1, 1, .28f} : Colour(draw::White), tool == BuildTool::Redo);
    }
    return c.Finish();
}

std::optional<Picture> BuildArt::Arrow(bool left) const {
    const auto* arrow = Sign(BuildTool::Count);
    if (!arrow || !art_.HasItems())
        return std::nullopt;
    Canvas c{art_, SignSide, SignSide};
    Mark(c, art_.DropBase(), SignSide / 2.f, SignSide / 2.f, SignSide - 2, Cream);
    Mark(c, *arrow, SignSide / 2.f, SignSide / 2.f, 54, draw::Ink, false, left ? 3 : 1);
    return c.Finish();
}

Picture BuildArt::Where() const {
    Canvas c{art_, WhereWidth, SignSide};
    const auto word = words_.find("Island_Menu_00/L_Build_00-T_Text_00");
    if (word == words_.end())
        return c.Finish();
    const float w = std::min(float(WhereWidth), c.Width(word->second, .7f * 48) + 130), x = (WhereWidth - w) / 2;
    Pilled(c, x + 1, 4, w - 2, SignSide - 4, draw::Shadow);
    Pilled(c, x, 0, w - 2, SignSide - 6, draw::White);
    if (const auto icon = LayoutPictures(read_, "Button_IEBbuild_00", {"IconBuild^w"}, astc_, 64))
        c.Lay(icon->front(), int(x) + 18, (SignSide - 6 - int(icon->front().height)) / 2);
    c.Text(x + 94, (SignSide - 6) / 2.f, word->second, {.7f, draw::Ink}, 0, w - 120);
    return c.Finish();
}

} // namespace tlc
