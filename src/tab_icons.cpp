// SPDX-License-Identifier: GPL-3.0-or-later
#include "tab_icons.h"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <vector>

#include "canvas.h"

namespace tlc::tabs {
namespace {

// Ours: the room of a drawing on its tab (the plate is 207 x 115, some 85 of it drawn), and its white edge.
constexpr float RoomWidth = 116, RoomHeight = 76, Edge = 4;
constexpr float CentreX = TabWidth / 2.f, CentreY = TabHeight / 2.f - 1.8f; // of the plate (GameArt::Tab)

} // namespace

std::optional<Picture> Draw(const GameArt& art, const RomReader& read, const AstcDecoder& astc, const Icon& icon, bool chosen) {
    const bool ink = std::string_view{icon.texture}.ends_with("^s");
    // The whole drawing, premultiplied linear light.
    int w = 0, h = 0;
    std::vector<draw::Colour> px;
    if (ink) {
        const auto masks = LayoutMasks(read, icon.layout, {icon.texture});
        if (!masks)
            return std::nullopt;
        const auto& m = masks->front();
        w = int(m.width), h = int(m.height);
        px.resize(std::size_t(w) * std::size_t(h));
        for (int y = 0; y < h; ++y)
            for (int x = 0; x < w; ++x) {
                const float a = m.At(float(x) + .5f, float(y) + .5f);
                px[std::size_t(y * w + x)] = {draw::Ink.r * a, draw::Ink.g * a, draw::Ink.b * a, a};
            }
    } else {
        const auto pictures = LayoutPictures(read, icon.layout, {icon.texture}, astc);
        if (!pictures)
            return std::nullopt;
        const auto& p = pictures->front();
        const auto& linear = draw::LinearTable();
        w = int(p.width), h = int(p.height);
        px.resize(std::size_t(w) * std::size_t(h));
        for (std::size_t i = 0; i < px.size(); ++i) {
            const auto* s = p.rgba.data() + i * 4;
            const float a = float(s[3]) / 255;
            px[i] = {linear[s[0]] * a, linear[s[1]] * a, linear[s[2]] * a, a};
        }
    }
    int x0 = w, y0 = h, x1 = 0, y1 = 0; // what is drawn of it
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
            if (px[std::size_t(y * w + x)].a > .1f)
                x0 = std::min(x0, x), x1 = std::max(x1, x + 1), y0 = std::min(y0, y), y1 = std::max(y1, y + 1);
    if (x1 <= x0)
        return std::nullopt;
    const float k = std::max(float(x1 - x0) / RoomWidth, float(y1 - y0) / RoomHeight); // its pixels in one of ours
    const float mx = float(x0 + x1) / 2, my = float(y0 + y1) / 2;
    const auto texel = [&](int x, int y) {
        return x < 0 || y < 0 || x >= w || y >= h ? draw::Colour{0, 0, 0, 0} : px[std::size_t(y * w + x)];
    };
    constexpr int N = 4; // samples a side: enough for a drawing four times too large
    std::vector<draw::Colour> small(std::size_t(TabWidth * TabHeight), draw::Colour{0, 0, 0, 0});
    for (int y = 0; y < TabHeight; ++y)
        for (int x = 0; x < TabWidth; ++x) {
            auto& out = small[std::size_t(y * TabWidth + x)];
            for (int j = 0; j < N * N; ++j) {
                const float u = mx + (float(x) + (float(j % N) + .5f) / N - CentreX) * k - .5f;
                const float v = my + (float(y) + (float(j / N) + .5f) / N - CentreY) * k - .5f;
                const int a = int(std::floor(u)), b = int(std::floor(v));
                const auto c = draw::Mix(draw::Mix(texel(a, b), texel(a + 1, b), u - float(a)),
                                         draw::Mix(texel(a, b + 1), texel(a + 1, b + 1), u - float(a)), v - float(b));
                out.r += c.r / (N * N), out.g += c.g / (N * N), out.b += c.b / (N * N), out.a += c.a / (N * N);
            }
        }
    GameArt::Canvas c{art, TabWidth, TabHeight};
    if (chosen)
        c.Paint(0, 0, TabWidth, TabHeight, [&](float x, float y, draw::Colour& out) {
            out = draw::White;
            constexpr int R = int(Edge) + 1;
            float most = 0;
            for (int j = -R; j <= R; ++j)
                for (int i = -R; i <= R; ++i) {
                    const int a = int(x) + i, b = int(y) + j;
                    if (a >= 0 && b >= 0 && a < TabWidth && b < TabHeight)
                        most = std::max(most, small[std::size_t(b * TabWidth + a)].a *
                                                  std::clamp(Edge + .5f - std::hypot(float(i), float(j)), 0.f, 1.f));
                }
            return most;
        });
    for (std::size_t i = 0; i < small.size(); ++i) {
        auto& d = c.px[i];
        const auto& s = small[i];
        const float keep = 1 - s.a;
        d = {s.r + d.r * keep, s.g + d.g * keep, s.b + d.b * keep, s.a + d.a * keep};
    }
    return c.Finish();
}

} // namespace tlc::tabs
