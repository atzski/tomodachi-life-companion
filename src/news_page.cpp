// SPDX-License-Identifier: GPL-3.0-or-later
#include "news_page.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <numbers>
#include <utility>

#include "canvas.h"
#include "zstd_decode.h"

namespace tlc {
namespace news {
namespace {

using draw::Colour;
using draw::Raw;
using motion::Key;

constexpr int Width = 1240, Height = 1080;
// Event_News_00 / N_LoopBG_00, brought closer to the globe: ours. The rings' centre there: tx 5195.
constexpr double WallScale = .7, RingsX = 5195;

// W_BlurLine_09, 07 and 08: Event_News_00_Loop, tx (each key with the slope that leaves it). Heights: ours, the
// game's six lines are all in the rings' lower half. The last key of 09 is 6334 in the file, which jumps by 21: ours.
constexpr auto Line9 = motion::Table<1100>({{0, 6355 - RingsX, 5.1719}, {320, 8010 - RingsX, 5.1719}, {320, 8010 - RingsX, -8.6477},
                                            {760, 4205 - RingsX, -8.6477}, {760, 4205 - RingsX, 6.3235}, {1100, 6355 - RingsX, 6.3235}}, WallScale);
constexpr auto Line7 = motion::Table<1100>({{0, 7035 - RingsX, -1.7097}, {310, 6505 - RingsX, -1.7097}, {310, 6505 - RingsX, -8.2094},
                                            {716, 3172 - RingsX, -8.2094}, {716, 3172 - RingsX, 10.0599}, {1100, 7035 - RingsX, 10.0599}}, WallScale);
constexpr auto Line8 = motion::Table<1100>({{0, 4772 - RingsX, -6.4421}, {380, 2324 - RingsX, -6.4421}, {380, 2324 - RingsX, 7.1546},
                                            {891, 5980 - RingsX, 7.1546}, {891, 5980 - RingsX, -5.7799}, {1100, 4772 - RingsX, -5.7799}}, WallScale);
constexpr int LineWidth = 1226, LineHeight = 92; // 1752 x 130 of the game
constexpr std::array<int, Lines> LineY{164, 284, 554};
constexpr std::array<Colour, Lines> LineColour{Raw(0, 211, 255), Raw(0, 115, 176), Raw(0, 19, 255)};
constexpr float Glass = 210.f / 255; // P_Capture_01: what the wall shows is that much of the moving layer

// The wipe, in the game's pixels from the middle of the screen (linear keys; our page has the same middle).
constexpr int Slant = 197; // 1080 tall, turned by 20 degrees: its edges lean that much each way
constexpr int BodyEdge = 1130, PaneWidth = 2680; // ours: where the opaque part of a pane ends, so that it covers our page
constexpr int StreakWidth = 240;                 // ours: the light ones
constexpr int Coarse = 4;                         // their pictures: a quarter of the size

constexpr int LetterWidth = 660, LetterMargin = 12; // ours; NewsTitle_00 is 820 x 245
constexpr int LetterHeight = LetterWidth * 245 / 820;

} // namespace

int LineX(std::size_t line, int frame) {
    frame %= Loop;
    return line == 0 ? motion::At(Line9, frame) : line == 1 ? motion::At(Line7, frame) : motion::At(Line8, frame);
}

Size SizeOf(std::size_t piece) {
    if (piece == Cover || piece == Blue)
        return {PaneWidth / Coarse, Height / Coarse};
    if (piece == Streak || piece == BlueStreak)
        return {(StreakWidth + 2 * Slant + 6) / Coarse, Height / Coarse};
    if (piece == Backdrop)
        return {Width, Height};
    if (piece == Letters)
        return {LetterWidth + 2 * LetterMargin, LetterHeight + 2 * LetterMargin};
    if (piece == Shade)
        return {2 * Radius, 2 * Radius};
    if (piece < Ring0)
        return {LineWidth / 2, LineHeight};
    if (piece < Stills)
        return {Width, LineHeight};
    return {Cells, Cells};
}

std::string KeyOf(std::size_t piece) {
    return piece < Stills ? "module:tlc:news:" + std::to_string(piece) : "module:tlc:news:globe:" + std::to_string(piece - Stills);
}

std::optional<int> PaneX(std::size_t pane, int in, int out) {
    const auto line = [](int f, int f0, int f1, int a, int b) {
        return motion::Round(a + double(b - a) * std::clamp(double(f - f0) / (f1 - f0), 0., 1.));
    };
    const bool coming = out < 3; // the panes of the way in leave under the others at frame 3
    switch (pane) {
    case 0: // P_MotionFade_12, ahead of the cyan one: 600, ours
        return out < 0 && in <= 24 ? std::optional{line(in, 0, 24, -930, 2517) - 600} : std::nullopt;
    case 1: // P_MotionFade_00
        return coming ? std::optional{line(in, 0, 24, -2690, 297)} : std::nullopt;
    case 2: // P_MotionFade_04, then P_MotionFade_09
        if (out >= 0)
            return out < Out ? std::optional{line(out, 0, 12, -277, 2900)} : std::nullopt;
        return in >= 16 ? std::optional{line(in, 16, 32, -2240, 260)} : std::nullopt;
    default: // P_MotionFade_13, at the blue one's back: 250, ours
        return out >= 0 && out < Out ? std::optional{line(out, 0, 12, -1207, 2010) - 250} : std::nullopt;
    }
}

namespace {

float Clamp(float v) {
    return std::clamp(v, 0.f, 1.f);
}

// A pane of the game's wipe, whose edges lean, from its colour above to the one below. `left` and `right` are
// its edges at half the height, in pixels of the canvas.
Picture Leaning(Size size, float left, float right, Colour top, Colour bottom) {
    const auto& srgb = draw::SrgbTable();
    Picture out{std::uint32_t(size.w), std::uint32_t(size.h), std::vector<std::uint8_t>(std::size_t(size.w) * std::size_t(size.h) * 4, 255)};
    for (int y = 0; y < size.h; ++y) {
        const auto colour = draw::Mix(top, bottom, (float(y) + .5f) / float(size.h));
        const std::array<std::uint8_t, 3> rgb{srgb[std::size_t(colour.r * 4096 + .5f)], srgb[std::size_t(colour.g * 4096 + .5f)],
                                              srgb[std::size_t(colour.b * 4096 + .5f)]};
        const float lean = ((float(y) + .5f) / float(size.h) - .5f) * 2 * Slant; // as on the capture of a wipe
        for (int x = 0; x < size.w; ++x) {
            const float at = (float(x) + .5f) * Coarse - lean;
            const float cover = Clamp((at - left) / Coarse + .5f) * Clamp((right - at) / Coarse + .5f);
            auto* p = out.rgba.data() + (std::size_t(y) * std::size_t(size.w) + std::size_t(x)) * 4;
            std::ranges::copy(rgb, p);
            p[3] = std::uint8_t(std::lround(cover * 255));
        }
    }
    return out;
}

// A pane whose mask is one quarter, mirrored twice, turned by -20 degrees as all the rings are, with the
// colours of its corners (top left, top right, bottom left, bottom right).
struct Ring {
    const Mask& mask;
    float w, h;
    std::array<Colour, 4> corners;
};

// What is drawn from the two layouts, all at once: their files are read and unpacked one time.
std::optional<std::vector<std::optional<Picture>>> DrawStills(const PageDraw& draw) {
    const auto rom = draw.Rom();
    const auto masks = LayoutMasks(rom, "Event_News_00", {"CasterBack_Base00^s", "CasterBackL_Base00^s", "NewsEarth_M^s", "SquareDot4_00^s",
                                                          "BlurLineWd_L^s", "BlurLineWd_R^s", "NewsBGBack_01_Light^s"});
    const auto walls = LayoutPictures(rom, "Event_News_00", {"NewsBGBack_01^o"}, draw.Astc());
    const auto title = LayoutMasks(rom, "Event_NewsFade_00", {"NewsTitle_00^s", "NewsEarthLight^s"});
    if (!masks || !walls || !title || (*walls)[0].width == 0 || (*walls)[0].height == 0)
        return std::nullopt;
    const auto& light = (*masks)[6];
    const auto& wall = (*walls)[0];
    const auto& linear = draw::LinearTable();
    // Bilinear, at a place of the game's 1920 x 1080.
    const auto at_wall = [&](float x, float y) {
        x = x * float(wall.width) / 1920 - .5f, y = y * float(wall.height) / 1080 - .5f;
        const float fx = std::floor(x), fy = std::floor(y);
        const auto texel = [&](int i, int j) {
            const auto a = std::size_t(std::clamp(i, 0, int(wall.width) - 1)), b = std::size_t(std::clamp(j, 0, int(wall.height) - 1));
            const auto* p = wall.rgba.data() + (b * wall.width + a) * 4;
            return Colour{linear[p[0]], linear[p[1]], linear[p[2]], 1};
        };
        const int i = int(fx), j = int(fy);
        return draw::Mix(draw::Mix(texel(i, j), texel(i + 1, j), x - fx), draw::Mix(texel(i, j + 1), texel(i + 1, j + 1), x - fx), y - fy);
    };
    const auto quarter = [](const Mask& m, float s, float t) { // 0 to 1 over the whole pane
        return m.At((1 - std::abs(2 * s - 1)) * float(m.width), (1 - std::abs(2 * t - 1)) * float(m.height));
    };
    const std::array<Ring, 4> rings{{{(*masks)[0], 1050, 1050, {Raw(0, 0, 255), Raw(0, 0, 255), Raw(0, 255, 255), Raw(0, 255, 255)}},
                                     {(*masks)[0], 945, 1050, {Raw(148, 255, 255), Raw(148, 255, 255, 163), Raw(148, 255, 255), Raw(148, 255, 255)}},
                                     {(*masks)[1], 1470, 1764, {Raw(0, 0, 245), Raw(0, 0, 25), Raw(0, 0, 245), Raw(0, 0, 25)}},
                                     {(*masks)[2], 870, 1000, {Raw(0, 35, 210), Raw(0, 35, 210), Raw(1, 2, 134), Raw(1, 2, 134)}}}};
    const float turn = -20 * std::numbers::pi_v<float> / 180, cos = std::cos(turn), sin = std::sin(turn);

    std::vector<std::optional<Picture>> out(Stills);
    std::vector<float> ring(std::size_t(Width) * Height); // how much of the rings hides the lines
    {
        GameArt::Canvas c{draw.Art(), Width, Height};
        for (int y = 0; y < Height; ++y) {
            for (int x = 0; x < Width; ++x) {
                const float px = float(x) + .5f, py = float(y) + .5f;
                // The wall, 1.3 times closer (ours), without its light nor its chair: they are lower.
                Colour p = at_wall(960 + (px - GlobeX) / 1.3f, std::min(py / 1.3f, 505.f));
                // What it shows: the plain blue of the lines not drawn here (W_BlurLine_03 to 05), deeper towards the
                // desk as on the captures, then the rings.
                Colour layer = draw::Mix(p, draw::Mix(Raw(0, 17, 204), Raw(0, 3, 160), Clamp(py / 800)), .95f);
                const float dx = px - GlobeX, dy = GlobeY - py, rx = cos * dx + sin * dy, ry = -sin * dx + cos * dy;
                float& hidden = ring[std::size_t(y) * Width + std::size_t(x)];
                for (const auto& r : rings) {
                    const float s = rx / (r.w * float(WallScale)) + .5f, t = .5f - ry / (r.h * float(WallScale));
                    if (s < 0 || t < 0 || s >= 1 || t >= 1)
                        continue;
                    const auto colour = draw::Mix(draw::Mix(r.corners[0], r.corners[1], s), draw::Mix(r.corners[2], r.corners[3], s), t);
                    const float a = quarter(r.mask, s, t) * colour.a;
                    layer = draw::Mix(layer, colour, a);
                    hidden += (1 - hidden) * a;
                }
                // Ours: a little more than the glass, the light of that wall is too near here; more on the rings, whose dark
                // side it would turn to brown.
                p = draw::Mix(p, layer, .9f + .07f * hidden);
                // P_SquareDot_00, seen through the same glass; P_DisLight_00, additive, above the globe (ours).
                p = draw::Mix(p, Raw(0, 0, 0), (*masks)[3].At(float(x % 4) + .5f, float(y % 4) + .5f) * .23f);
                const float lx = (px - GlobeX) / 995 + .5f, ly = (py - 55) / 238 + .5f;
                if (lx >= 0 && lx < 1 && ly >= 0 && ly < 1) {
                    const float l = light.At(lx * float(light.width), ly * float(light.height)) * 210 / 255;
                    p.r += l, p.g += l, p.b += l;
                }
                // The globe's ground: what is between its cells and its round edge (Event_NewsFade_00, EarthBase).
                const float edge = Clamp(Radius + .5f - std::hypot(dx, dy));
                if (edge > 0)
                    p = draw::Mix(p, draw::Mix(Raw(0, 199, 255), Raw(0, 25, 255), Clamp(.5f - dy / (2 * Radius))), edge);
                // The desk, at its own size: its edge follows the one of the picture (measured on it).
                const float e = 825 - (1 - std::sqrt(std::max(0.f, 1 - dx * dx / (950.f * 950)))) * 130;
                if (const float desk = Clamp(py - e); desk > 0)
                    p = draw::Mix(p, at_wall(px + 340, py), desk);
                c.Put(x, y, {std::min(p.r, 1.f), std::min(p.g, 1.f), std::min(p.b, 1.f), 1}, 1);
            }
        }
        out[Backdrop] = c.Finish();
    }
    for (std::size_t i = 0; i < Lines; ++i) {
        // The line: its two ends, and plain between them.
        auto size = SizeOf(Line0 + i);
        GameArt::Canvas c{draw.Art(), size.w, size.h};
        const auto &left = (*masks)[4], &right = (*masks)[5];
        c.Paint(0, 0, float(size.w), float(size.h), [&](float x, float y, Colour& colour) {
            colour = LineColour[i];
            const float gx = x * 2 / float(WallScale), far = float(LineWidth) / float(WallScale) - gx, t = y / float(size.h);
            const float m = gx < far ? left.At(std::min(gx, float(left.width) - .5f), t * float(left.height))
                                     : right.At(float(right.width) - std::min(far, float(right.width) - .5f), t * float(right.height));
            return m * Glass;
        });
        out[Line0 + i] = c.Finish();
        // What passes before it: the rings as they are on the backdrop.
        size = SizeOf(Ring0 + i);
        Picture front{std::uint32_t(size.w), std::uint32_t(size.h), std::vector<std::uint8_t>(std::size_t(size.w) * std::size_t(size.h) * 4)};
        for (int y = 0; y < size.h; ++y) {
            for (int x = 0; x < size.w; ++x) {
                const auto from = (std::size_t(y + LineY[i]) * Width + std::size_t(x));
                auto* p = front.rgba.data() + (std::size_t(y) * Width + std::size_t(x)) * 4;
                std::copy_n(out[Backdrop]->rgba.data() + from * 4, 3, p);
                p[3] = std::uint8_t(std::lround(ring[from] * 255));
            }
        }
        out[Ring0 + i] = std::move(front);
    }
    {
        // The light on the globe. The rim is the game's (P_EarthLight); the dark side and the soft light are ours,
        // after its shades (NewsEarthSh_70 to 89), where the light comes from above on the left.
        GameArt::Canvas c{draw.Art(), 2 * Radius, 2 * Radius};
        const auto& rim = (*title)[1];
        for (int y = 0; y < c.h; ++y) {
            for (int x = 0; x < c.w; ++x) {
                const float u = (float(x) + .5f) / Radius - 1, v = 1 - (float(y) + .5f) / Radius, r = std::hypot(u, v);
                const float in = Clamp((1 - r) * Radius + .5f);
                if (in <= 0)
                    continue;
                const float z = std::sqrt(std::max(0.f, 1 - r * r)), lit = -.45f * u + .55f * v + .7f * z;
                c.Put(x, y, Raw(0, 0, 26), Clamp(.75f - lit) * .55f * in);
                c.Put(x, y, Raw(90, 255, 255), std::pow(Clamp(lit), 12.f) * .14f * in);
                c.Put(x, y, Raw(0, 255, 255), quarter(rim, (u + 1) / 2, (1 - v) / 2) * Clamp(.6f + .5f * (v - u)) * in);
            }
        }
        out[Shade] = c.Finish();
    }
    {
        // NewsTitle_00, white as everywhere in the game, with a border in the blue of the badge (NewsLogo_*): ours,
        // so that it reads on the globe.
        const auto size = SizeOf(Letters);
        const auto& m = (*title)[0];
        std::vector<float> shape(std::size_t(size.w) * std::size_t(size.h));
        for (int y = 0; y < LetterHeight; ++y)
            for (int x = 0; x < LetterWidth; ++x)
                shape[std::size_t(y + LetterMargin) * std::size_t(size.w) + std::size_t(x + LetterMargin)] =
                    m.At((float(x) + .5f) * float(m.width) / LetterWidth, (float(y) + .5f) * float(m.height) / LetterHeight);
        GameArt::Canvas c{draw.Art(), size.w, size.h};
        constexpr int Reach = 8;
        constexpr float Border = 7;
        for (int y = 0; y < size.h; ++y) {
            for (int x = 0; x < size.w; ++x) {
                float border = 0;
                for (int j = std::max(0, y - Reach); j <= std::min(size.h - 1, y + Reach); ++j)
                    for (int i = std::max(0, x - Reach); i <= std::min(size.w - 1, x + Reach); ++i)
                        if (const float s = shape[std::size_t(j) * std::size_t(size.w) + std::size_t(i)]; s > border)
                            border = std::max(border, s * Clamp(Border + .5f - std::hypot(float(i - x), float(j - y))));
                c.Put(x, y, Raw(0, 25, 255), border);
                c.Put(x, y, draw::White, shape[std::size_t(y) * std::size_t(size.w) + std::size_t(x)]);
            }
        }
        out[Letters] = c.Finish();
    }
    return out;
}

} // namespace
} // namespace news

std::optional<Picture> NewsPage::Draw(const PageDraw& draw, const std::string& rest) {
    using namespace news;
    static constexpr std::string_view Word = "globe:";
    const bool turning = rest.starts_with(Word);
    const auto* first = rest.data() + (turning ? Word.size() : 0);
    const auto* last = rest.data() + rest.size();
    std::size_t n = 0;
    const auto [end, error] = std::from_chars(first, last, n);
    if (error != std::errc{} || end != last || n >= (turning ? std::size_t(Frames) : Stills))
        return std::nullopt;
    if (!turning && n < Backdrop) { // the colours of P_MotionFade_00, 12, 04 (09 is the same one turned over) and 13
        static constexpr std::array<std::array<Colour, 2>, Backdrop> Panes{{{Raw(47, 255, 255), Raw(5, 173, 255)},
                                                                           {Raw(230, 255, 255), Raw(193, 255, 255)},
                                                                           {Raw(0, 0, 255), Raw(0, 0, 135)},
                                                                           {Raw(0, 149, 255), Raw(0, 72, 255)}}};
        const bool wide = n == Cover || n == Blue;
        return Leaning(SizeOf(n), wide ? PaneWidth / 2 - BodyEdge : Slant + 3, wide ? PaneWidth / 2 + BodyEdge : Slant + 3 + StreakWidth,
                       Panes[n][0], Panes[n][1]);
    }
    std::scoped_lock lock{drawing_};
    drawn_ = fresh_ = true;
    if (!turning) {
        if (stills_.empty() || !stills_[n]) {
            auto all = DrawStills(draw);
            if (!all)
                return std::nullopt;
            stills_ = std::move(*all);
        }
        auto out = std::exchange(stills_[n], std::nullopt);
        if (std::ranges::none_of(stills_, [](const auto& p) { return p.has_value(); }))
            stills_.clear();
        return out;
    }
    // The globe, as the model is: a sphere under a map of the world. Two by two looks a cell.
    constexpr int Fine = Cells * 2;
    if (!globe_) {
        const auto file = draw.Rom()("Tex/MiiNewsGlobe_Body_Alb.bntx.zs");
        const auto bytes = file ? ZstdDecode(*file, 16u << 20) : std::nullopt;
        auto map = bytes ? BntxImage(*bytes, "", draw.Astc()) : std::nullopt;
        if (!map || map->width < 2 || map->height < 2)
            return std::nullopt;
        Globe g{std::uint32_t(map->width), std::uint32_t(map->height), std::move(map->pixels), std::vector<Globe::Look>(std::size_t(Fine) * Fine)};
        // The axis of the badge's wire globe (NewsLogoAnime_00 to 08): its meridians and parallels fit a lean of 22
        // degrees and a tilt of 34, found on the nine pictures.
        constexpr float Degree = std::numbers::pi_v<float> / 180;
        const float cr = std::cos(22 * Degree), sr = std::sin(22 * Degree), cp = std::cos(34 * Degree), sp = std::sin(34 * Degree);
        constexpr float Inside = 1 - 2.f / Radius; // the round edge is the backdrop's
        for (int j = 0; j < Fine; ++j) {
            for (int i = 0; i < Fine; ++i) {
                const float x = (float(i) + .5f) / Cells - 1, y = 1 - (float(j) + .5f) / Cells, r = x * x + y * y;
                if (r > Inside * Inside)
                    continue;
                const float z = std::sqrt(1 - r), a = cr * x + sr * y, b = -sr * x + cr * y;
                const float lon = std::atan2(a, -sp * b + cp * z), lat = std::asin(std::clamp(cp * b + sp * z, -1.f, 1.f));
                g.looks[std::size_t(j) * Fine + std::size_t(i)] = {(lon / (2 * std::numbers::pi_v<float>) + .5f) * float(g.side_x),
                                                                  std::max(0.f, (.5f - lat / std::numbers::pi_v<float>) * float(g.side_y))};
            }
        }
        globe_ = std::move(g);
    }
    const auto& g = *globe_;
    const auto& linear = draw::LinearTable();
    const auto& srgb = draw::SrgbTable();
    const float shift = float(n * Step) / Turn * float(g.side_x);
    Picture out{Cells, Cells, std::vector<std::uint8_t>(std::size_t(Cells) * Cells * 4)};
    for (int y = 0; y < Cells; ++y) {
        for (int x = 0; x < Cells; ++x) {
            std::array<float, 3> sum{};
            int seen = 0;
            for (int k = 0; k < 4; ++k) {
                const auto look = g.looks[std::size_t(y * 2 + k / 2) * Fine + std::size_t(x * 2 + k % 2)];
                if (look.v < 0)
                    continue;
                ++seen;
                const float u = look.u - shift + float(g.side_x) - .5f, v = std::max(0.f, look.v - .5f);
                const auto i = std::uint32_t(u), j = std::min(std::uint32_t(v), g.side_y - 1);
                const float s = u - float(i), t = v - float(j);
                const auto* top = g.rgba.data() + std::size_t(j) * g.side_x * 4;
                const auto* low = g.rgba.data() + std::size_t(std::min(j + 1, g.side_y - 1)) * g.side_x * 4;
                const auto a = std::size_t(i % g.side_x) * 4, b = std::size_t((i + 1) % g.side_x) * 4;
                for (std::size_t c = 0; c < 3; ++c)
                    sum[c] += (linear[top[a + c]] * (1 - s) + linear[top[b + c]] * s) * (1 - t) +
                              (linear[low[a + c]] * (1 - s) + linear[low[b + c]] * s) * t;
            }
            if (!seen)
                continue;
            auto* p = out.rgba.data() + std::size_t(y * Cells + x) * 4;
            for (std::size_t c = 0; c < 3; ++c)
                p[c] = srgb[std::size_t(std::clamp(sum[c] / float(seen), 0.f, 1.f) * 4096 + .5f)];
            p[3] = std::uint8_t(seen * 255 / 4);
        }
    }
    if (n + 1 == std::size_t(Frames)) // the last one asked for
        globe_.reset();
    return out;
}

// What the page needs, in order, a few at a time: the host takes 128 requests, for every page.
bool NewsPage::Ask(PageTick& tick) {
    using namespace news;
    static const auto names = [] {
        std::array<std::string, Slots> out;
        for (std::size_t i = 0; i < Slots; ++i)
            out[i] = "news.want" + std::to_string(i);
        return out;
    }();
    std::size_t slot = 0;
    for (std::size_t i = 0; i < Pieces && slot < Slots; ++i) {
        if (!here_[i] && !(here_[i] = tick.Here(keys_[i])))
            tick.Text(names[slot++].c_str(), keys_[i]);
    }
    return slot == 0;
}

void NewsPage::Keys(std::string tag) {
    if (tag == tag_ && !keys_.empty())
        return;
    tag_ = std::move(tag);
    keys_.clear();
    for (std::size_t i = 0; i < news::Pieces; ++i)
        keys_.push_back(news::KeyOf(i) + tag_);
}

std::vector<std::string> NewsPage::Opening() const {
    return came_ ? std::vector<std::string>(keys_.begin(), keys_.begin() + std::ptrdiff_t(news::Stills)) : std::vector<std::string>{};
}

void NewsPage::Publish(PageTick& tick) {
    using namespace news;
    if (!tick.shown || !tick.art) {
        came_ = tick.coming && tick.art;
        if (entered_ || came_)
            left_ = tick.now;
        entered_.reset(), wipe_.reset(), open_.reset(), turning_.reset();
        if (came_)
            Keys(tick.Tag());
        panes_ = came_ && std::ranges::all_of(keys_.begin(), keys_.begin() + Backdrop, [&](const auto& key) { return tick.Here(key); });
        // What was drawn in one go and never asked for, as the host had it already. Not while the host still takes
        // it, one picture after the other: the next one would draw everything again.
        if (drawn_) {
            if (std::unique_lock lock{drawing_, std::try_to_lock}; lock) {
                if (std::exchange(fresh_, false))
                    left_ = tick.now;
                else if (!left_ || tick.now - *left_ >= Forget)
                    globe_.reset(), stills_.clear(), drawn_ = false;
            }
        }
        return;
    }
    if (!entered_) {
        entered_ = tick.now;
        here_.fill(false); // the host may have forgotten them
        if (!std::exchange(came_, false)) // what was asked for ahead keeps its keys
            Keys(tick.Tag());
    }
    const bool all = Ask(tick);
    const auto waited = tick.now - *entered_;
    const bool stills = std::ranges::all_of(here_.begin(), here_.begin() + Stills, [](bool h) { return h; });
    const bool globe = here_[Stills];
    if (!wipe_ && here_[Cover] && here_[Streak] && here_[Blue] && here_[BlueStreak])
        wipe_ = tick.now;
    const int in = wipe_ ? motion::FramesOf(tick.now - *wipe_) : -1;
    if (!open_ && in >= In && (all || (stills && globe && waited >= Patience) || waited >= GiveUp))
        open_ = tick.now;
    const int out = open_ ? motion::FramesOf(tick.now - *open_) : -1;
    if (!turning_ && open_ && all)
        turning_ = tick.now;

    // Without the globe (its file is missing), the studio and the letters all the same, once it is given up.
    const bool ready = stills && in >= Covered && (globe || open_);
    tick.I64("news.ready", ready);
    tick.I64("news.wave", !ready); // under the studio it would only be drawn again and again
    tick.Alpha("news.fx", 255);
    const int turn = turning_ ? motion::FramesOf(tick.now - *turning_) / Step % Frames : 0;
    static const auto still_names = [] {
        std::array<std::string, Stills> out;
        for (std::size_t i = 0; i < Stills; ++i)
            out[i] = "news.still" + std::to_string(i);
        return out;
    }();
    for (std::size_t i = 0; i < Stills; ++i)
        if (here_[i])
            tick.Text(still_names[i].c_str(), keys_[i]);
    if (globe)
        tick.Text("news.globe", keys_[Stills + std::size_t(turn)]);
    static constexpr std::array<const char*, Lines> LineNames{"news.line0_x", "news.line1_x", "news.line2_x"};
    for (std::size_t i = 0; i < Lines; ++i)
        tick.I64(LineNames[i], LineX(i, std::max(0, out)));
    static constexpr std::array<const char*, Panes> PaneNames{"news.pane0", "news.pane1", "news.pane2", "news.pane3"};
    static constexpr std::array<const char*, Panes> PlaceNames{"news.pane0_x", "news.pane1_x", "news.pane2_x", "news.pane3_x"};
    for (std::size_t i = 0; i < Panes; ++i) {
        const auto x = wipe_ ? PaneX(i, in, out) : std::nullopt;
        tick.I64(PaneNames[i], x.has_value());
        tick.I64(PlaceNames[i], x.value_or(0));
    }
    tick.Moving(wipe_ && (in <= In || (open_ && out <= Out)));
}

} // namespace tlc
