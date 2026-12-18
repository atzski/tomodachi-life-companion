// SPDX-License-Identifier: GPL-3.0-or-later
// The drawing toolkit of every screen (GameArt, and the pages of build_page, shop_page, studio_page and
// logo_page): the game's masks and fonts on premultiplied linear light. Slow: asset worker only.
// Text needs a loaded GameArt (its fonts); everything else is arithmetic.
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <numbers>
#include <optional>
#include <string>
#include <vector>

#include "game_art.h"

namespace tlc {
namespace draw {

// Colours are the raw numbers of the game's materials: linear light, encoded to sRGB at the end.
struct Colour {
    float r, g, b, a = 1;
};
constexpr Colour Raw(int r, int g, int b, int a = 255) {
    return {float(r) / 255, float(g) / 255, float(b) / 255, float(a) / 255};
}
inline Colour Mix(const Colour& a, const Colour& b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
}

inline constexpr Colour White = Raw(255, 255, 255), Ink = Raw(0, 4, 13), Grey = Raw(80, 80, 80);
inline constexpr Colour Shadow = Raw(0, 0, 0, 50), Orange = Raw(255, 136, 0);

// sRGB byte to linear light; linear light in 4096ths to sRGB byte.
const std::array<float, 256>& LinearTable();
const std::array<std::uint8_t, 4097>& SrgbTable();

// #RRGGBB as seen on a screen (sRGB): for colours measured on pictures. The colours of the game's
// materials are Raw.
inline Colour Seen(unsigned rgb, float alpha = 1) {
    const auto& t = LinearTable();
    return {t[rgb >> 16 & 255], t[rgb >> 8 & 255], t[rgb & 255], alpha};
}

// [MII] The colour of a personality on the sheets, and the end of its game words ("Character/Type16_<label>").
struct TypeLook {
    Colour light;
    const char* label;
};

} // namespace draw
draw::TypeLook LookOfType(std::size_t type); // 0-15

// Premultiplied linear colours. Coordinates are pixels, y down.
struct GameArt::Canvas {
    using Colour = draw::Colour;
    const GameArt& art;
    int w, h;
    std::vector<Colour> px;

    Canvas(const GameArt& a, int width, int height)
        : art{a}, w{width}, h{height},
          px(std::size_t(width) * std::size_t(height), Colour{0, 0, 0, 0}) {}

    void Put(int x, int y, const Colour& c, float cover) {
        const float a = c.a * cover, keep = 1 - a;
        if (a <= 0)
            return;
        Colour& d = px[std::size_t(y) * std::size_t(w) + std::size_t(x)];
        d = {c.r * a + d.r * keep, c.g * a + d.g * keep, c.b * a + d.b * keep, a + d.a * keep};
    }

    // f(x, y, colour) -> coverage, at pixel centres.
    template <class F>
    void Paint(float x, float y, float width, float height, F f) {
        const int x0 = std::max(0, int(std::floor(x))), x1 = std::min(w, int(std::ceil(x + width)));
        const int y0 = std::max(0, int(std::floor(y))), y1 = std::min(h, int(std::ceil(y + height)));
        for (int py = y0; py < y1; ++py) {
            for (int qx = x0; qx < x1; ++qx) {
                Colour c = draw::White;
                const float cover = f(float(qx) + 0.5f, float(py) + 0.5f, c);
                if (cover > 0)
                    Put(qx, py, c, cover);
            }
        }
    }

    // A rounded window of the game: one corner, mirrored three times, and a plain centre.
    static float Window(const Mask& corner, float x, float y, float width, float height) {
        if (x < 0 || y < 0 || x > width || y > height)
            return 0;
        const float dx = std::min(x, width - x), dy = std::min(y, height - y);
        return dx < float(corner.width) && dy < float(corner.height) ? corner.At(dx, dy) : 1;
    }
    void Box(const Mask& corner, float x, float y, float width, float height, const Colour& colour) {
        Paint(x, y, width, height, [&](float a, float b, Colour& c) {
            c = colour;
            return Window(corner, a - x, b - y, width, height);
        });
    }

    // The little outlined shapes: a 768 px tile, turned by 10 degrees around (gx, gy) = (0, 0).
    float Pattern(float gx, float gy, float scale, float tu, float tv) const {
        static const float C = std::cos(-std::numbers::pi_v<float> / 18), S = std::sin(-std::numbers::pi_v<float> / 18);
        const float k = scale / 768;
        float u = (C * gx - S * gy) * k + 0.5f + tu, v = (S * gx + C * gy) * k + 0.5f + tv;
        u -= std::floor(u);
        v -= std::floor(v);
        return art.pattern_.At(u * 768, v * 768);
    }

    float Width(const std::string& text, float size) const;
    // `text`, or its beginning and "..." when it is wider than `max_width` at `scale`.
    std::string Cut(const std::string& text, float scale, float max_width) const;

    struct Style {
        float scale;
        Colour colour;
        std::optional<Colour> outline{};
        bool shadow = false;
    };

    // `y` is the centre of the line, as in the layouts. align: 0 left, 1 centre, 2 right.
    void Text(float x, float y, const std::string& text, const Style& s, int align = 0, float max_width = 0);

    // Words of `text` in lines no wider than `max_width`, at most `max_lines` (the last one may still
    // be too wide: Text squeezes it). Japanese and Chinese are cut between letters.
    std::vector<std::string> Lines(const std::string& text, float scale, float max_width, std::size_t max_lines) const;

    // A picture of sRGB pixels with straight alpha, laid pixel for pixel with its corner at (x, y);
    // with `shade`, only its shape, in that colour.
    void Lay(const Picture& p, int x, int y, const Colour* shade = nullptr) {
        const auto& linear = draw::LinearTable();
        for (std::uint32_t b = 0; b < p.height; ++b) {
            for (std::uint32_t a = 0; a < p.width; ++a) {
                const auto* s = p.rgba.data() + (std::size_t(b) * p.width + a) * 4;
                const int px_ = x + int(a), py_ = y + int(b);
                if (s[3] == 0 || px_ < 0 || py_ < 0 || px_ >= w || py_ >= h)
                    continue;
                Put(px_, py_, shade ? *shade : Colour{linear[s[0]], linear[s[1]], linear[s[2]], 1}, float(s[3]) / 255);
            }
        }
    }

    // A disc of `diameter` showing the part of a portrait centred at (u, v), `zoom` of its pixels wide.
    void Portrait(const Picture& p, float x, float y, float diameter, float u, float v, float zoom) {
        const auto& linear = draw::LinearTable();
        const float r = diameter / 2, step = zoom / diameter;
        const int n = std::max(1, int(std::ceil(step))); // averages the pixels that shrink into one
        Paint(x - r, y - r, diameter, diameter, [&](float px_, float py_, Colour& out) {
            const float cover = std::clamp(r + 0.5f - std::hypot(px_ - x, py_ - y), 0.f, 1.f);
            if (cover <= 0)
                return 0.f;
            out = {0, 0, 0, 1};
            for (int j = 0; j < n; ++j) {
                for (int i = 0; i < n; ++i) {
                    const float su = u + (px_ - x + (float(i) + 0.5f) / float(n) - 0.5f) * step;
                    const float sv = v + (py_ - y + (float(j) + 0.5f) / float(n) - 0.5f) * step;
                    const auto a = std::size_t(std::clamp(int(su), 0, int(p.width) - 1));
                    const auto b = std::size_t(std::clamp(int(sv), 0, int(p.height) - 1));
                    const auto* c = p.rgba.data() + (b * p.width + a) * 4;
                    out.r += linear[c[0]];
                    out.g += linear[c[1]];
                    out.b += linear[c[2]];
                }
            }
            const float k = 1 / float(n * n);
            out = {out.r * k, out.g * k, out.b * k, 1};
            return cover;
        });
    }

    Picture Finish() const {
        Picture out{std::uint32_t(w), std::uint32_t(h), std::vector<std::uint8_t>(px.size() * 4)};
        const auto& table = draw::SrgbTable();
        for (std::size_t i = 0; i < px.size(); ++i) {
            const Colour& c = px[i];
            if (c.a <= 0)
                continue;
            const auto code = [&](float v) {
                return table[std::size_t(std::clamp(v / c.a, 0.f, 1.f) * 4096 + 0.5f)];
            };
            out.rgba[i * 4] = code(c.r);
            out.rgba[i * 4 + 1] = code(c.g);
            out.rgba[i * 4 + 2] = code(c.b);
            out.rgba[i * 4 + 3] = std::uint8_t(std::lround(std::min(c.a, 1.f) * 255));
        }
        return out;
    }
};

// Masks (BC4, BC5) of one layout of the game, in the order of `names`; nullopt when one is missing.
std::optional<std::vector<Mask>> LayoutMasks(const RomReader& read, const std::string& layout,
                                             const std::vector<std::string>& names);
// The same for coloured pictures (ASTC too), as pictures of sRGB pixels; `side`: at most so many pixels
// on their longer side, 0 for all of them. Never larger than the game's.
std::optional<std::vector<Picture>> LayoutPictures(const RomReader& read, const std::string& layout,
                                                   const std::vector<std::string>& names, const AstcDecoder& astc, int side = 0);

} // namespace tlc
