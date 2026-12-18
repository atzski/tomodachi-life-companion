// SPDX-License-Identifier: GPL-3.0-or-later
#include "name_match.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>

#include "canvas.h"

namespace tlc {
using namespace draw;
namespace {

// See WhichName. On the game's own list the right name is at 0.10-0.16, and the same name with one
// accent or one letter more, less or changed at 0.24 or more (NameLook::error).
constexpr float NameMargin = 0.7f;

struct Extent { // the part of a mask that holds something
    int x0 = 1 << 20, y0 = 1 << 20, x1 = -1, y1 = -1;
    int Width() const { return x1 - x0 + 1; }
    int Height() const { return y1 - y0 + 1; }
};
Extent ExtentOf(const Mask& m) {
    Extent ink;
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if (m.r[std::size_t(y) * std::size_t(m.width) + std::size_t(x)] > 96)
                ink = {std::min(ink.x0, x), std::min(ink.y0, y), std::max(ink.x1, x), std::max(ink.y1, y)};
    return ink;
}
// 0 when the two drawings are the same. An accent or one letter hardly changes a whole name, so this
// is the mean difference in the worst square of 5 px, from 0 to 1. (bx, by) of `b` is laid on the
// corner of `ink`, the part of `a` that counts.
float Difference(const Mask& a, const Extent& ink, const Mask& b, int bx, int by) {
    constexpr int Side = 5, Border = 4;
    const int w = ink.Width() + 2 * Border, h = ink.Height() + 2 * Border;
    const auto at = [](const Mask& m, int x, int y) {
        return x < 0 || y < 0 || x >= m.width || y >= m.height
                   ? 0
                   : int(m.r[std::size_t(y) * std::size_t(m.width) + std::size_t(x)]);
    };
    std::vector<int> sum(std::size_t(w + 1) * std::size_t(h + 1)); // of everything above and left
    const auto total = [&](int x, int y) -> int& { return sum[std::size_t(y) * std::size_t(w + 1) + std::size_t(x)]; };
    int worst = 0;
    for (int y = 1; y <= h; ++y) {
        for (int x = 1; x <= w; ++x) {
            const int dx = x - 1 - Border, dy = y - 1 - Border;
            total(x, y) = std::abs(at(a, ink.x0 + dx, ink.y0 + dy) - at(b, bx + dx, by + dy)) + total(x - 1, y) +
                          total(x, y - 1) - total(x - 1, y - 1);
            if (x >= Side && y >= Side)
                worst = std::max(worst, total(x, y) - total(x - Side, y) - total(x, y - Side) + total(x - Side, y - Side));
        }
    }
    return float(worst) / (255 * Side * Side);
}
} // namespace

std::optional<std::size_t> WhichName(const GameArt& art, const Mask& label, const std::vector<std::string>& names,
                                     const NameLook& look) {
    const auto seen = ExtentOf(label);
    if (seen.x1 < 0)
        return std::nullopt;
    float best = 1, second = 1; // 0: the same drawing
    std::size_t found = 0;
    for (std::size_t i = 0; i < names.size(); ++i) {
        float error = 1;
        // The game places its letters between pixels: try quarters of a pixel, then whole ones.
        for (int phase = 0; phase < 16; ++phase) {
            GameArt::Canvas c{art, 300, 64};
            c.Text(150 + float(phase % 4) / 4, 32 + float(phase / 4) / 4, names[i], {look.scale, White}, 1, look.width);
            Mask drawn{c.w, c.h, {}, {}};
            for (const auto& p : c.px)
                drawn.r.push_back(std::uint8_t(std::lround(std::min(p.a, 1.f) * 255)));
            const auto ink = ExtentOf(drawn);
            if (ink.x1 < 0 || std::abs(ink.Width() - seen.Width()) > 3 || std::abs(ink.Height() - seen.Height()) > 2)
                break;
            for (int shift = 0; shift < 9; ++shift)
                error = std::min(error, Difference(label, seen, drawn, ink.x0 + shift % 3 - 1, ink.y0 + shift / 3 - 1));
        }
        if (error < best) {
            second = best;
            best = error;
            found = i;
        } else {
            second = std::min(second, error);
        }
    }
    return best < look.error && best < second * NameMargin ? std::optional{found} : std::nullopt;
}

// --- The card ---
namespace {
// Five real cards (2026-12-16): the right name at 0.12 to 0.17. What remains is each letter's own place, up to half a
// pixel from ours. The same with one letter or one accent more, less or changed, on them and on 80 invented names
// drawn with such places: 0.31 at least, letters drawn alike (I and l) apart.
constexpr float CardError = 0.22f, CardMargin = 0.7f;
constexpr float CardOutline = 4.5f; // px of white around a letter: where five real cards differ the least, of 3 to 5
constexpr int CardInkLeast = 20, CardUnexplained = 4; // pixels
constexpr float CardSlack = 8;                        // px between the middle of the ink and the layout's
constexpr int CardW = int(CardNameWidth) + 24, CardH = NameCrop::Height;

bool IsInk(const std::uint8_t* p) { // #002240 and its edges
    return p[0] < 40 && std::abs(p[1] - 34) < 26 && std::abs(p[2] - 64) < 30;
}
// How much of a pixel is ink, 0 to 255: the ink has no red at all, its outline is white.
int InkCover(const std::uint8_t* p) {
    static const auto table = [] {
        std::array<int, 256> t{};
        for (std::size_t i = 0; i < t.size(); ++i)
            t[i] = int(std::lround(255 * std::clamp(1 - LinearTable()[i], 0.f, 1.f)));
        return t;
    }();
    return table[p[0]];
}
// Letter after letter, as the game does (real cards, 2026-12-16): each brings its white outline, which covers the edge
// of the one before.
Mask DrawName(const GameArt& art, const std::string& name, float dx, float dy) {
    constexpr int Reach = int(CardOutline) + 1, Side = 2 * Reach + 1, Pad = 8; // Pad: what a letter may stick out
    static const auto disc = [] { // how much of a pixel the outline of a pixel of ink covers
        std::array<float, std::size_t(Side) * Side> table{};
        for (int j = -Reach; j <= Reach; ++j)
            for (int i = -Reach; i <= Reach; ++i)
                table[std::size_t((j + Reach) * Side + i + Reach)] =
                    std::clamp(CardOutline + 0.5f - std::hypot(float(i), float(j)), 0.f, 1.f);
        return table;
    }();
    const GameArt::Canvas ruler{art, 0, 0};
    float size = CardNameScale * 48, width = ruler.Width(name, size);
    if (width > CardNameWidth)
        size *= CardNameWidth / width, width = CardNameWidth;
    float x = CardW / 2.f + dx - width / 2;
    std::vector<float> ink(std::size_t(CardW) * CardH);
    for (std::size_t from = 0, to = 0; from < name.size(); from = to) {
        to = from + 1;
        while (to < name.size() && (std::uint8_t(name[to]) & 0xC0) == 0x80)
            ++to;
        const auto letter = name.substr(from, to - from);
        const float advance = ruler.Width(letter, size);
        const int left = int(std::floor(x)) - Pad, w = int(std::ceil(advance)) + 2 * Pad;
        GameArt::Canvas one{art, w, CardH};
        one.Text(x - float(left), CardH / 2.f + dy, letter, {size / 48, White});
        x += advance;
        std::vector<float> outline(one.px.size());
        for (int v = 0; v < CardH; ++v)
            for (int u = 0; u < w; ++u) {
                const float a = std::min(one.px[std::size_t(v * w + u)].a, 1.f);
                for (int j = std::max(-Reach, -v); a > 0 && j <= Reach && v + j < CardH; ++j)
                    for (int i = std::max(-Reach, -u); i <= Reach && u + i < w; ++i) {
                        auto& o = outline[std::size_t((v + j) * w + u + i)];
                        o = std::max(o, a * disc[std::size_t((j + Reach) * Side + i + Reach)]);
                    }
            }
        for (int v = 0; v < CardH; ++v)
            for (int u = std::max(0, -left); u < w && left + u < CardW; ++u) {
                const auto at = std::size_t(v * w + u);
                const float a = std::min(one.px[at].a, 1.f);
                auto& d = ink[std::size_t(v * CardW + left + u)];
                d = d * (1 - outline[at]) * (1 - a) + a;
            }
    }
    Mask out{CardW, CardH, {}, {}};
    out.r.reserve(ink.size());
    for (const float v : ink)
        out.r.push_back(std::uint8_t(std::lround(std::min(v, 1.f) * 255)));
    return out;
}
// The mean difference in the worst square of 5 px, where the name or its outline is drawn; 1 beyond `stop`.
// (ox, oy): the corner of the drawing in the crop. `near`: where the drawing is, and 2 px around its letters.
float CardDifference(const NameCrop& crop, const Mask& drawn, const std::vector<std::uint8_t>& near, const Extent& d, int ox,
                     int oy, float stop) {
    constexpr int Side = 5, Ring = 3;
    const int x0 = d.x0 - Ring, y0 = d.y0 - Ring, w = d.Width() + 2 * Ring, h = d.Height() + 2 * Ring;
    std::vector<int> sum(std::size_t(w + 1) * std::size_t(h + 1));
    const auto total = [&](int x, int y) -> int& { return sum[std::size_t(y) * std::size_t(w + 1) + std::size_t(x)]; };
    const int limit = int(stop * 255 * Side * Side);
    int worst = 0;
    for (int y = 1; y <= h; ++y) {
        for (int x = 1; x <= w; ++x) {
            const int dx = x0 + x - 1, dy = y0 + y - 1, cx = ox + dx, cy = oy + dy;
            int e = 0;
            if (dx >= 0 && dy >= 0 && dx < drawn.width && dy < drawn.height && cx >= 0 && cy >= 0 && cx < NameCrop::Width &&
                cy < NameCrop::Height) {
                const auto at = std::size_t(dy) * std::size_t(drawn.width) + std::size_t(dx);
                if (near[at])
                    e = std::abs(InkCover(crop.At(cx, cy)) - int(drawn.r[at]));
            }
            total(x, y) = e + total(x - 1, y) + total(x, y - 1) - total(x - 1, y - 1);
            if (x >= Side && y >= Side) {
                worst = std::max(worst, total(x, y) - total(x - Side, y) - total(x, y - Side) + total(x - Side, y - Side));
                if (worst > limit)
                    return 1;
            }
        }
    }
    return float(worst) / (255 * Side * Side);
}
// Letters of the picture that the drawing does not explain: an accent the name has not, another letter.
int Unexplained(const NameCrop& crop, const NameCrop::Ink& ink, const Mask& drawn, int ox, int oy) {
    int n = 0;
    for (int y = ink.y0; y <= ink.y1; ++y)
        for (int x = ink.x0; x <= ink.x1; ++x) {
            if (!IsInk(crop.At(x, y)))
                continue;
            bool said = false;
            for (int j = -1; j <= 1 && !said; ++j)
                for (int i = -1; i <= 1 && !said; ++i) {
                    const int a = x - ox + i, b = y - oy + j;
                    said = a >= 0 && b >= 0 && a < drawn.width && b < drawn.height &&
                           drawn.r[std::size_t(b) * std::size_t(drawn.width) + std::size_t(a)] > 96;
                }
            n += !said;
        }
    return n;
}
} // namespace

NameCrop CutCardName(const std::uint8_t* frame) {
    NameCrop out;
    out.rgba.resize(std::size_t(NameCrop::Width) * NameCrop::Height * 4);
    for (int y = 0; y < NameCrop::Height; ++y)
        std::copy_n(frame + (std::size_t(NameCrop::Top + y) * 1920 + NameCrop::Left) * 4, std::size_t(NameCrop::Width) * 4,
                    out.rgba.data() + std::size_t(y) * NameCrop::Width * 4);
    return out;
}

bool NameCrop::Ink::MayBeName() const {
    return count >= CardInkLeast && std::abs(float(x0 + x1 + 1) / 2 + Left - CardNameX) <= CardSlack &&
           std::abs(float(y0 + y1 + 1) / 2 + Top - CardNameY) <= 2 * CardSlack; // the middle of the line, not of the ink
}

NameCrop::Ink NameCrop::Letters() const {
    Ink ink;
    ink.hash = 0xCBF29CE484222325ull;
    for (int y = 0; y < Height; ++y)
        for (int x = 0; x < Width; ++x) {
            if (!IsInk(At(x, y)))
                continue;
            ink.x0 = std::min(ink.x0, x), ink.y0 = std::min(ink.y0, y);
            ink.x1 = std::max(ink.x1, x), ink.y1 = std::max(ink.y1, y);
            ++ink.count;
            ink.hash = (ink.hash ^ std::uint64_t(y * Width + x)) * 0x100000001B3ull;
        }
    return ink;
}

bool NameCrop::Whole(const Ink& ink) const {
    constexpr int Reach = 3, Aside = 9; // px: within the outline, and beyond it
    constexpr int Off = 20;             // of 255; ours: 3 at most on four real cards, 69 under the game's hand
    if (ink.count == 0 || ink.y0 < Reach || ink.y1 >= Height - Reach || ink.x0 < Aside || ink.x1 >= Width - Aside)
        return false;
    const auto& srgb = SrgbTable();
    const auto outline = [&](const std::uint8_t* p) { // ink, white, or between the two
        const float a = float(InkCover(p)) / 255;
        const auto off = [&](int c, float full) { return std::abs(c - int(srgb[std::size_t(std::lround((1 + (full - 1) * a) * 4096))])); };
        return off(p[1], draw::Ink.g) <= Off && off(p[2], draw::Ink.b) <= Off;
    };
    int white = 0; // none of it while the card fades
    for (int y = ink.y0; y <= ink.y1; ++y)
        for (int x = ink.x0; x <= ink.x1; ++x) {
            if (!IsInk(At(x, y)))
                continue;
            for (const auto* p : {At(x - Reach, y), At(x + Reach, y), At(x, y - Reach), At(x, y + Reach)}) {
                if (!outline(p))
                    return false;
                white = std::max(white, std::min({int(p[0]), int(p[1]), int(p[2])}));
            }
        }
    if (white < 250)
        return false;
    for (int y = ink.y0; y <= ink.y1; ++y)
        for (const int x : {ink.x0 - Aside, ink.x1 + Aside})
            if (const auto* p = At(x, y); std::min({p[0], p[1], p[2]}) >= 235) // white: a speech bubble, a menu
                return false;
    return true;
}

std::string_view Trimmed(std::string_view s) {
    // White_Space of Unicode, and the characters of no width.
    const auto space = [](std::uint32_t c) {
        return (c >= 9 && c <= 13) || c == 0x20 || c == 0x85 || c == 0xA0 || c == 0x1680 || c == 0x180E ||
               (c >= 0x2000 && c <= 0x200F) || (c >= 0x2028 && c <= 0x202F) || (c >= 0x205F && c <= 0x2064) || c == 0x3000 ||
               c == 0xFEFF;
    };
    const auto read = [](std::string_view c) { // one character; 0: not valid, and no space
        const auto b = [&](std::size_t i) { return std::uint32_t(std::uint8_t(c[i])); };
        return c.size() == 1   ? b(0)
               : c.size() == 2 ? (b(0) & 31) << 6 | (b(1) & 63)
               : c.size() == 3 ? (b(0) & 15) << 12 | (b(1) & 63) << 6 | (b(2) & 63)
                               : 0;
    };
    const auto tail = [](char c) { return (std::uint8_t(c) & 0xC0) == 0x80; };
    while (!s.empty()) {
        std::size_t n = 1;
        while (n < s.size() && n < 4 && tail(s[n]))
            ++n;
        if (!space(read(s.substr(0, n))))
            break;
        s.remove_prefix(n);
    }
    while (!s.empty()) {
        std::size_t n = 1;
        while (n < s.size() && n < 4 && tail(s[s.size() - n]))
            ++n;
        if (!space(read(s.substr(s.size() - n))))
            break;
        s.remove_suffix(n);
    }
    return s;
}

CardNames::CardNames(std::shared_ptr<const GameArt> art, const std::vector<std::string>& names) : art_{std::move(art)} {
    for (const auto& name : names) {
        Entry e{std::string(Trimmed(name)), -1, 0, std::nullopt};
        if (!e.name.empty()) {
            const auto ink = ExtentOf(DrawName(*art_, e.name, 0, 0));
            if (ink.x1 >= 0)
                e.width = ink.Width(), e.height = ink.Height();
        }
        names_.push_back(std::move(e));
    }
}

float CardNames::Error(const NameCrop& crop, const NameCrop::Ink& ink, const Entry& entry) const {
    const int w = ink.x1 - ink.x0 + 1, h = ink.y1 - ink.y0 + 1;
    // Drawn at quarters of a pixel below: never more than one pixel wider or higher than entry's.
    if (entry.width < 0 || std::abs(entry.width - w) > 5 || std::abs(entry.height - h) > 4)
        return 1;
    float error = 1;
    for (int phase = 0; phase < 16; ++phase) { // the game places its letters between pixels
        const auto drawn = DrawName(*art_, entry.name, float(phase % 4) / 4, float(phase / 4) / 4);
        const auto d = ExtentOf(drawn);
        if (d.x1 < 0 || std::abs(d.Width() - w) > 4 || std::abs(d.Height() - h) > 3)
            continue;
        std::vector<std::uint8_t> near(drawn.r.size());
        for (int y = 0; y < drawn.height; ++y)
            for (int x = 0; x < drawn.width; ++x) {
                const auto v = drawn.r[std::size_t(y) * std::size_t(drawn.width) + std::size_t(x)];
                if (v > 0)
                    near[std::size_t(y) * std::size_t(drawn.width) + std::size_t(x)] = 1;
                for (int j = -2; v > 200 && j <= 2; ++j)
                    for (int i = -2; i <= 2; ++i)
                        if (x + i >= 0 && y + j >= 0 && x + i < drawn.width && y + j < drawn.height)
                            near[std::size_t(y + j) * std::size_t(drawn.width) + std::size_t(x + i)] = 1;
            }
        for (int shift = 0; shift < 9; ++shift) {
            const int ox = ink.x0 - d.x0 + shift % 3 - 1, oy = ink.y0 - d.y0 + shift / 3 - 1;
            const float e = CardDifference(crop, drawn, near, d, ox, oy, error);
            if (e < error && Unexplained(crop, ink, drawn, ox, oy) <= CardUnexplained)
                error = e;
        }
    }
    return error;
}

CardNames::Score CardNames::Compare(const NameCrop& crop) const {
    Score out;
    const auto ink = crop.Letters();
    if (!ink.MayBeName())
        return out;
    for (std::size_t i = 0; i < names_.size(); ++i) {
        const float e = Error(crop, ink, names_[i]);
        if (e < out.error)
            out = {i, e, out.error};
        else
            out.next = std::min(out.next, e);
    }
    return out;
}

NameCrop CardNames::Draw(const GameArt& art, const std::string& name, float dx, float dy) {
    const auto drawn = DrawName(art, name, CardNameX - NameCrop::Left - CardW / 2.f + dx, CardNameY - NameCrop::Top - CardH / 2.f + dy);
    static_assert(CardW == NameCrop::Width);
    NameCrop out;
    out.rgba.reserve(drawn.r.size() * 4);
    const auto& srgb = SrgbTable();
    for (const auto v : drawn.r) {
        const float a = float(v) / 255;
        const auto mix = [&](float ink) { return srgb[std::size_t(std::lround((1 + (ink - 1) * a) * 4096))]; };
        out.rgba.insert(out.rgba.end(), {mix(Ink.r), mix(Ink.g), mix(Ink.b), 255});
    }
    return out;
}

// Once per name: would another name of the save pass for it on its own card?
bool CardNames::Twin(std::size_t index) {
    auto& entry = names_[index];
    if (!entry.twin) {
        entry.twin = false;
        const auto card = Draw(*art_, entry.name);
        const auto ink = card.Letters();
        for (std::size_t i = 0; i < names_.size() && !*entry.twin; ++i)
            entry.twin = i != index && Error(card, ink, names_[i]) < CardError;
    }
    return *entry.twin;
}

std::optional<std::size_t> CardNames::Read(const NameCrop& crop) {
    const auto s = Compare(crop);
    return s.best != SIZE_MAX && s.error < CardError && s.error < s.next * CardMargin && !Twin(s.best) ? std::optional{s.best}
                                                                                                   : std::nullopt;
}

} // namespace tlc
