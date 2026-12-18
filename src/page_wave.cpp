// SPDX-License-Identifier: GPL-3.0-or-later
#include "page_wave.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>
#include <string>

#include "canvas.h"

namespace tlc::wave {
namespace {

using fx::Key;

// One layer at one frame: where its pane is and how its mask lies on it. P_BtmBG_00 and P_Btm_00, 2054 x 1080,
// moved down by -y; the mask is projected in the pane's own pixels (TexCoordGen of the material), so `su` and `sv`
// are its scales and not a stretch; `bend` is the strength of Indirect_Wave.
struct Layer {
    float y, v, su, sv, bend;
};
float Value(std::span<const Key> keys, int frame) {
    return float(fx::Hermite(keys, frame));
}
Layer LayerAt(bool front, int step) {
    const bool in = step <= End;
    const int f = in ? step : step - End;
    static constexpr Key BackIn[]{{0, -693.11, 49.5079}, {20, 0, 0}}, BackOut[]{{10, 0, 0}, {21, -527.01, 0}};
    static constexpr Key FrontIn[]{{0, -960, 37}, {20, -220, 7.5003}}, FrontOut[]{{0, -220, 7.5003}, {20, -659.99, 0}};
    static constexpr Key BackV[]{{0, .51, .0158}, {20, .81, 0}}, FrontV[]{{0, .53, .0889}, {9, 1.33, .1355}, {20, 3.24, 0}};
    static constexpr Key BackSu[]{{0, 4.25, -.165}, {20, .95, 0}}, FrontSu[]{{0, 4.2574, -.1654}, {20, .95, 0}};
    static constexpr Key SuOut[]{{0, .95, 0}, {10, 2.0058, 0}, {20, .95, 0}};
    static constexpr Key BackSv[]{{0, .25, .025}, {20, .75, 0}}, FrontSv[]{{0, .25, 0}, {9, .5, .0475}, {20, 1.2, 0}};
    static constexpr Key BendOut[]{{0, .2, 0}, {20, 0, 0}};
    if (front)
        return in ? Layer{Value(FrontIn, f), Value(FrontV, f), Value(FrontSu, f), Value(FrontSv, f), .2f}
                  : Layer{Value(FrontOut, f), 3.24f, Value(SuOut, f), 1.2f, Value(BendOut, f)};
    return in ? Layer{Value(BackIn, f), Value(BackV, f), Value(BackSu, f), Value(BackSv, f), .2f}
              : Layer{Value(BackOut, f), .81f, Value(SuOut, f), .75f, Value(BendOut, f)};
}

// A layer over its mask, in the pane's axes: x from the screen's middle, y down from it.
struct Field {
    const Mask& mask;
    const Mask& bend;
    Layer layer;

    float Column(float x) const { // in texels, 0 to the width
        const float u = (x / 2000 * layer.su + .5f + Shift(x, false)) * float(mask.width);
        return u - std::floor(u / float(mask.width)) * float(mask.width);
    }
    float Shift(float x, bool down) const { // the last row of Indirect_Wave: the rest is below the pane (clamped)
        return (bend.At((x / 2054 + .5f) * float(bend.width), float(bend.height) - .5f, down) - .5f) * 2 * layer.bend;
    }
    float At(float x, float y) const {
        const float v = ((y + layer.y) / 128 * layer.sv + .5f + layer.v + Shift(x, true)) * float(mask.height);
        return mask.At(Column(x), std::clamp(v, .5f, float(mask.height) - .5f));
    }
    float RowAt(float x, float v) const { // the y of a row of the mask
        return ((v / float(mask.height) - .5f - layer.v - Shift(x, true)) / layer.sv) * 128 - layer.y;
    }
};

// The rows between which a column of the mask goes from nothing to full, its crossing between them.
struct Rise {
    float from, middle, to;
};
Rise RiseOf(const Mask& m, float u) {
    Rise r{float(m.height), float(m.height), 0};
    for (int row = 0; row < m.height; ++row) {
        const float a = m.At(u, float(row) + .5f);
        if (a > 0 && r.from > float(row))
            r.from = float(row) - .5f; // as far as Mask::At spreads it
        if (a >= .5f && r.middle > float(row))
            r.middle = float(row);
        if (a < 1)
            r.to = float(row) + 1.5f;
    }
    return r;
}

constexpr std::array<const char*, Prints> PrintLayouts{
    "Menu_ShopFade_00", "Menu_ShopFade_00", "Menu_ShopFade_00", "Menu_ShopFade_00",
    "Menu_ShopFade_00", "Menu_ShopFade_00", "Menu_ShopFade_00", "Common_FadeWipe_00"};
constexpr std::array<const char*, Prints> PrintNames{
    "MiiPresentBG_Food^r",  "MiiPresentBG_Clothes^r", "MiiPresentBG_Building^r",  "MiiPresentBG_House^r",
    "MiiPresentBG_Goods^r", "MiiPresentBG_Photo^r",   "MiiPresentBG_UGCEditor^r", "CmnFacePartsBG_00^r"};

} // namespace

bool Art::Load(const RomReader& read) {
    if (places_)
        return true;
    auto masks = LayoutMasks(read, "Menu_ShopFade_00", {"LoopWave_00^s", "LoopWave_01^s", "Indirect_Wave+t"});
    if (!masks || (*masks)[2].g.empty())
        return false;
    constexpr int Columns = Width / 2 + 1;
    auto out = std::make_shared<Places>();
    std::array<std::vector<Rise>, 2> rises;
    for (std::size_t s = 0; s < 2; ++s)
        for (int u = 0; u < (*masks)[s].width; ++u)
            rises[s].push_back(RiseOf((*masks)[s], float(u) + .5f));
    for (int step = 1; step < Steps; ++step) {
        auto& p = out->at[std::size_t(step)];
        std::array<std::array<float, Columns>, 2> edges;
        std::array<float, 2> low{}, high{};
        bool seen = false;
        for (std::size_t s = 0; s < 2; ++s) {
            const Field back{(*masks)[s], (*masks)[2], LayerAt(false, step)}, front{(*masks)[s], (*masks)[2], LayerAt(true, step)};
            float from = std::numeric_limits<float>::max(), to = -from, behind = 0;
            for (int i = 0; i < Columns; ++i) {
                const float x = float(i * 2 - Width / 2);
                const auto& b = rises[s][std::size_t(back.Column(x))];
                const auto& f = rises[s][std::size_t(front.Column(x))];
                from = std::min(from, back.RowAt(x, b.from) - 1);
                to = std::max(to, back.RowAt(x, b.to));
                edges[s][std::size_t(i)] = back.RowAt(x, b.middle);
                behind += front.RowAt(x, f.middle) - back.RowAt(x, b.middle);
            }
            // The upper curtain is the group turned by half a turn: its axes point the other way.
            const int gap = std::max(0, int(std::lround(behind / Columns)));
            low[s] = from, high[s] = to;
            p.back[s] = int(std::floor(from));
            p.front[s] = p.back[s] + gap;
            out->band = std::max(out->band, gap);
            seen |= p.back[s] + Height / 2 < Height && to + float(gap) + Height / 2 > 0;
        }
        p.shut = true;
        for (int i = 0; i < Columns; ++i) // turned: its column i is the other's, from the right
            p.shut &= edges[0][std::size_t(i)] <= -edges[1][std::size_t(Columns - 1 - i)];
        const float tall = std::max(high[0] - low[0], high[1] - low[1]) + 2;
        for (std::size_t k = 0; k < Tall.size() && float(Tall[k]) >= tall; ++k)
            p.size = int(k);
        if (!seen || p.size < 0)
            p.size = -1;
        const int tallest = p.size < 0 ? 0 : Tall[std::size_t(p.size)];
        for (std::size_t s = 0; s < 2; ++s) { // from the top of the screen
            const auto y = [&](int from) { return s == Bottom ? from + Height / 2 : Height / 2 - from - tallest; };
            p.back[s] = y(p.back[s]), p.front[s] = y(p.front[s]);
        }
        if (p.front[Bottom] + tallest <= p.front[Top] || AlphaOf(step) == 0) { // the light curtains meet: nothing but them
            p.size = -1, p.front[Bottom] = p.front[Top];
            continue;
        }
        // While the page is hidden the seam changes slowly: one picture for two frames.
        const auto& last = out->at[std::size_t(step - 1)];
        const bool same = p.shut && last.shut && last.size == p.size && (step < End ? step - Shut : step) % 2 == 1;
        for (std::size_t s = 0; s < 2 && p.size >= 0; ++s)
            p.picture[s] = same ? last.picture[s] : int(out->edges++);
    }
    if (out->edges > MostEdges)
        return false;
    masks_ = std::move(*masks);
    places_ = std::move(out);
    return true;
}

std::optional<Picture> Art::Edge(std::size_t picture) const {
    if (!places_ || picture >= places_->edges)
        return std::nullopt;
    for (int step = 1; step < Steps; ++step) {
        const auto& p = places_->at[std::size_t(step)];
        const std::size_t s = p.picture[Bottom] == int(picture) ? Bottom : p.picture[Top] == int(picture) ? Top : 2;
        if (s > Top)
            continue;
        const Field back{masks_[s], masks_[2], LayerAt(false, step)};
        const float turn = s == Bottom ? 1.f : -1.f;
        Picture out{std::uint32_t(Width / 2), std::uint32_t(Tall[std::size_t(p.size)] / 2), {}};
        out.rgba.assign(std::size_t(out.width) * out.height * 4, 255);
        for (std::uint32_t y = 0; y < out.height; ++y)
            for (std::uint32_t x = 0; x < out.width; ++x) {
                const float gx = float(x * 2 + 1) - float(Width) / 2, gy = float(p.back[s]) + float(y * 2 + 1) - float(Height) / 2;
                const float a = back.At(gx * turn, gy * turn);
                out.rgba[(std::size_t(y) * out.width + x) * 4 + 3] = std::uint8_t(std::lround(std::clamp(a, 0.f, 1.f) * 255));
            }
        return out;
    }
    return std::nullopt;
}

// The print alone, white: 512 x 512 texels that repeat, turned by -10 degrees as in the layouts; that of
// Common_FadeWipe_00 one and a half times as large. Half the size of the screen, as the edges.
std::optional<Picture> Art::Print(const RomReader& read, std::size_t which) {
    if (which >= Prints)
        return std::nullopt;
    const auto masks = LayoutMasks(read, PrintLayouts[which], {PrintNames[which]});
    if (!masks)
        return std::nullopt;
    const auto& m = (*masks)[0];
    const float k = which == Prints - 1 ? 1 / 1.5f : 1.f;
    const float c = std::cos(std::numbers::pi_v<float> / 18), s = std::sin(std::numbers::pi_v<float> / 18);
    const auto turn = [](float v, int side) { return v - std::floor(v / float(side)) * float(side); };
    Picture out{std::uint32_t(Width / 2), std::uint32_t(Height / 2), {}};
    out.rgba.assign(std::size_t(out.width) * out.height * 4, 255);
    for (std::uint32_t y = 0; y < out.height; ++y) {
        const float in = std::min(1.f, float(std::min(y, out.height - 1 - y) * 2 + 1) / PrintEdge), soft = in * in * (3 - 2 * in);
        for (std::uint32_t x = 0; x < out.width; ++x) {
            const float gx = (float(x * 2 + 1) - float(Width) / 2) * k, gy = (float(y * 2 + 1) - float(Height) / 2) * k;
            out.rgba[(std::size_t(y) * out.width + x) * 4 + 3] = std::uint8_t(
                std::lround(std::clamp(m.At(turn(c * gx - s * gy, m.width), turn(s * gx + c * gy, m.height)), 0.f, 1.f) * soft * 255));
        }
    }
    return out;
}

Picture Art::Plain() {
    return {2, 2, std::vector<std::uint8_t>(16, 255)};
}

} // namespace tlc::wave
