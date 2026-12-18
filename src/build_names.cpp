// SPDX-License-Identifier: GPL-3.0-or-later
#include "build_names.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

#include "canvas.h"

namespace tlc {
namespace {

// The game sets each letter on its own fraction of a pixel, so a line is up to 2 % wider or narrower than ours and
// its letters up to 2 px aside. The drawing is stretched to the width seen, then compared part by part, each
// where it fits best nearby: the worst part counts, so that one other word is enough to say no.
constexpr float Stretch = 0.035f;
constexpr int Part = 18, Aside = 3, Up = 2; // px: a part, about a letter; how far it is looked for
// Captures: the right name at 0.28 at most, another one at 0.72 at least. Drawn by us, the two nearest names of the
// game are at 0.44 (French).
constexpr float Enough = 0.34f, Margin = 0.7f;

struct Extent {
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1;
    int Width() const { return x1 - x0 + 1; }
    int Height() const { return y1 - y0 + 1; }
};
Extent ExtentOf(const Mask& m) {
    Extent e;
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if (m.r[std::size_t(y) * std::size_t(m.width) + std::size_t(x)] > 96)
                e = {std::min(e.x0, x), std::min(e.y0, y), std::max(e.x1, x), std::max(e.y1, y)};
    return e;
}
Mask Cropped(const Mask& m, const Extent& e) {
    Mask out{e.Width(), e.Height(), {}, {}};
    out.r.reserve(std::size_t(out.width) * std::size_t(out.height));
    for (int y = e.y0; y <= e.y1; ++y)
        for (int x = e.x0; x <= e.x1; ++x)
            out.r.push_back(m.r[std::size_t(y) * std::size_t(m.width) + std::size_t(x)]);
    return out;
}
Mask Widened(const Mask& m, int width) {
    if (width == m.width)
        return m;
    Mask out{width, m.height, {}, {}};
    out.r.resize(std::size_t(width) * std::size_t(m.height));
    const float k = float(m.width) / float(width);
    for (int x = 0; x < width; ++x) {
        const float u = std::clamp((float(x) + .5f) * k - .5f, 0.f, float(m.width - 1));
        const int a = int(u), b = std::min(a + 1, m.width - 1);
        const float f = u - float(a);
        for (int y = 0; y < m.height; ++y) {
            const auto row = std::size_t(y) * std::size_t(m.width);
            out.r[std::size_t(y) * std::size_t(width) + std::size_t(x)] =
                std::uint8_t(std::lround(float(m.r[row + std::size_t(a)]) * (1 - f) + float(m.r[row + std::size_t(b)]) * f));
        }
    }
    return out;
}
// Both are cut at their ink, and `b` is as wide as `a`.
float Difference(const Mask& a, const Mask& b, float stop) {
    const int height = std::max(a.height, b.height);
    const auto at = [](const Mask& m, int x, int y) {
        return x < 0 || y < 0 || x >= m.width || y >= m.height ? 0 : int(m.r[std::size_t(y) * std::size_t(m.width) + std::size_t(x)]);
    };
    float worst = 0;
    for (int x0 = 0; x0 < a.width; x0 += Part / 2) {
        const int x1 = std::min(a.width, x0 + Part);
        float best = 1;
        for (int dy = -Up; dy <= Up + (a.height - b.height > 0 ? a.height - b.height : 0); ++dy)
            for (int dx = -Aside; dx <= Aside; ++dx) {
                int off = 0, ink = 0;
                for (int y = -Up; y < height + Up; ++y)
                    for (int x = x0; x < x1; ++x) {
                        const int p = at(a, x, y), q = at(b, x + dx, y - dy);
                        off += std::abs(p - q), ink += std::max(p, q);
                    }
                // Hardly any ink in a part (a space, the end of a letter): its edges alone do not count.
                best = std::min(best, float(off) / float(std::max(ink, 255 * Part * 3)));
            }
        worst = std::max(worst, best);
        if (worst >= stop || x1 == a.width)
            break;
    }
    return worst;
}

} // namespace

Mask EditNames::Draw(const GameArt& art, const std::string& name, EditText where) {
    const float scale = where == EditText::Balloon ? BalloonNameScale : where == EditText::Hand ? HandNameScale : HandCountScale;
    const float room = where == EditText::Balloon ? BalloonNameWidth : where == EditText::Hand ? HandNameWidth : HandCountWidth;
    const GameArt::Canvas ruler{art, 0, 0};
    const float width = std::min(room, ruler.Width(name, scale * 48));
    GameArt::Canvas c{art, int(width) + 24, 96};
    c.Text(12, 48, name, {scale, draw::White}, 0, room);
    Mask all{c.w, c.h, {}, {}};
    for (const auto& p : c.px)
        all.r.push_back(std::uint8_t(std::lround(std::min(p.a, 1.f) * 255)));
    const auto ink = ExtentOf(all);
    return ink.x1 < 0 ? Mask{} : Cropped(all, ink);
}

EditNames::Score EditNames::Compare(const GameArt& art, const EditLabel& label, EditText where) {
    Score out;
    const auto ink = ExtentOf(label.ink);
    if (ink.x1 < 0 )
        return out;
    const auto seen = Cropped(label.ink, ink);
    auto& drawn = drawn_[std::size_t(where)];
    if (drawn.empty())
        for (const auto& name : names_)
            drawn.push_back(Draw(art, name, where));
    for (std::size_t i = 0; i < drawn.size(); ++i) {
        const auto& d = drawn[i];
        if (d.width <= 0 || std::abs(d.width - seen.width) > std::max(4.f, float(seen.width) * Stretch) || std::abs(d.height - seen.height) > 4)
            continue;
        const float error = Difference(seen, Widened(d, seen.width), out.next);
        if (error < out.error)
            out.next = out.error, out.error = error, out.best = i;
        else
            out.next = std::min(out.next, error);
    }
    return out;
}

std::optional<std::size_t> EditNames::Read(const GameArt& art, const EditLabel& label, EditText where) {
    const auto s = Compare(art, label, where);
    return s.best != SIZE_MAX && s.error < Enough && s.error < s.next * Margin ? std::optional{s.best} : std::nullopt;
}

} // namespace tlc
