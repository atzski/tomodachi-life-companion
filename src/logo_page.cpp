// SPDX-License-Identifier: GPL-3.0-or-later
#include "logo_page.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <limits>
#include <utility>

#include "canvas.h"

namespace tlc {
namespace logo {
namespace {

using motion::At;
using motion::Last;
using motion::Round;
using motion::Table;

// Common_Title_00.bflyt: P_TitleWW_<n> and its white side P_TitleWWbg_<n>, in N_Title_WW (x -10). y is up
// and is the one of the end of RegularIn.
struct Glyph {
    double x, y, w, h, side_x, side_y;
};
constexpr std::array<Glyph, Letters> Title{{{-210, 173, 100, 134, 0, 0},
                                            {-160, 162, 90, 110, 1, -1},
                                            {-89, 162, 120, 110, 0, -1},
                                            {-15, 162, 90, 110, 0, -1},
                                            {49, 165, 90, 110, 0, 0},
                                            {97, 162, 90, 110, 1, -1},
                                            {141, 157, 90, 110, 1, -1},
                                            {198, 164, 90, 120, 1, -2},
                                            {245, 168, 60, 120, 1, -1},
                                            {-84, 16, 120, 188, 1, -1},
                                            {-13, 20, 80, 188, 0, 0},
                                            {51, 21, 90, 198, 0, 0},
                                            {124, -6, 108, 136, 1, -1}}};
constexpr double TitleX = -10, TitleY = -38; // N_Title_WW at the end
constexpr double BalloonWidth = 912, BalloonHeight = 728;
constexpr double MiddleX = 620, MiddleY = 536; // of the balloon; ours: what is seen of it is in the middle
// "Companion", in the place of the game's subtitle (N_TitleSub_00 with P_TitleSub_00: -154 from the
// middle), larger than it as on the player's own logo: ours. The sign: N_TitleSubSign_R (RegionLanguageType, frame 1).
constexpr int WordWidth = 880, WordHeight = 250;
constexpr double WordY = -150, SignX = 346, SignY = -84, SignSide = 80;

// When things start. The game: letters at 42, then every 10 frames, "Life" 26 after the last of them; the
// balloon jumps 14 after the last letter. Ours: these numbers.
constexpr int FirstLetter = 14, LetterStep = 2, LifeGap = 3, Jump = 48;
constexpr int StartOf(std::size_t letter) {
    return FirstLetter + LetterStep * int(letter) + (letter >= TopLetters ? LifeGap : 0);
}

// RegularIn, each from its first key; y up, in the game's pixels, from where it rests.
constexpr auto BalloonIn = Table<40>({{0, 0, 0}, {40, 255, 0}});
constexpr auto BalloonSwell = Table<50>({{0, 1, .001}, {12, 1.02, 0}, {36, .99, 0}, {50, 1, 0}}, 1000); // ours after 36
constexpr auto LetterIn = Table<8>({{0, 0, 0}, {8, 255, 0}});
constexpr auto LetterScale = Table<36>({{0, 1, 0}, {12, 1.2, 0}, {36, 1, 0}}, 1000);
constexpr auto LetterRise = Table<36>({{0, 10, 3}, {12, 46, 0}, {36, 0, 0}}, Scale);
constexpr auto LetterAside = Table<36>({{0, 0, 1.6667}, {12, 20, 0}, {36, 0, 0}}, Scale); // T, i, L and e, outwards
constexpr auto BalloonJump = Table<50>({{0, 0, 0}, {20, 18, 0}, {36, -18, 0}, {50, 0, 0}}, Scale);
constexpr auto NameJump = Table<50>({{0, -46, 0}, {20, 18, 0}, {36, -18, 0}, {50, 0, 0}}, Scale); // title and subtitle
constexpr auto WordIn = Table<14>({{4, 0, 0}, {14, 255, 0}});
// P_TitleSubSign_R: turned by 45 degrees and lower, then in its place, with a pulse each time.
constexpr int SignFrame = 32, SignTurns = 50;
constexpr auto SignIn = Table<34>({{32, 0, 0}, {34, 255, 0}});
constexpr auto SignPulse = Table<4>({{0, 1.1, 0}, {2, 1.35, 0}, {4, 1.1, 0}}, 1000);
constexpr auto SignPulse2 = Table<8>({{0, 1, 0}, {4, 1.26, 0}, {8, 1, 0}}, 1000);
static_assert(Jump + Last(WordIn) == Lands);
static_assert(StartOf(Letters - 1) + Last(LetterScale) <= Settled && Jump + SignTurns + Last(SignPulse2) == Settled);
// [DEBUT] The wait: the letter starts from where it rests, not 10 lower; the sign, after the last of them. Ours.
constexpr auto LetterHop = Table<36>({{0, 0, 3}, {12, 46, 0}, {36, 0, 0}}, Scale);
constexpr int HopOf(std::size_t letter) { return StartOf(letter) - FirstLetter; }
static_assert(HopOf(Letters - 1) + Last(LetterHop) + Last(SignPulse2) < Stir);

Rect Around(double x, double y, double w, double h) {
    const int width = Round(w * Scale), height = Round(h * Scale);
    return {Round(MiddleX + x * Scale - width / 2.), Round(MiddleY - y * Scale - height / 2.), width, height};
}

} // namespace

Rect RestOf(std::size_t piece) {
    if (piece == Balloon)
        return Around(0, 0, BalloonWidth, BalloonHeight);
    if (piece == Wordmark) {
        const auto r = Around(0, WordY, 0, 0);
        return {r.x - WordWidth / 2, r.y - WordHeight / 2, WordWidth, WordHeight};
    }
    if (piece == Sign)
        return Around(SignX, SignY, SignSide, SignSide);
    const bool side = piece < Faces;
    const auto& g = Title[piece - (side ? Sides : Faces)];
    return Around(TitleX + g.x + (side ? g.side_x : 0), TitleY + g.y + (side ? g.side_y : 0), g.w, g.h);
}

Pose PoseOf(std::size_t piece, int frame) {
    if (const int stir = StirAt(frame); frame > Settled) { // [DEBUT]
        if (stir <= 0 || piece == Wordmark)
            return {};
        if (piece == Balloon)
            return {0, 0, At(BalloonSwell, stir)};
        if (piece == Sign)
            return {0, 0, At(SignPulse2, stir - HopOf(Letters - 1) - Last(LetterHop))};
        const int f = stir - HopOf((piece - Sides) % Letters);
        return {0, (piece - Sides) % Letters < TopLetters ? -At(LetterHop, f) : 0, At(LetterScale, f)};
    }
    const int jump = frame - Jump;
    if (piece == Balloon)
        return {0, -At(BalloonJump, jump), At(BalloonSwell, frame - FirstLetter), At(BalloonIn, frame)};
    if (piece == Wordmark)
        return {0, -At(NameJump, jump), 1000, At(WordIn, jump)};
    if (piece == Sign) {
        const bool turned = jump < SignTurns;
        return {turned ? Round(-26 * Scale) : 0, -At(NameJump, jump) + (turned ? Round(-8 * Scale) : 0),
                turned ? At(SignPulse, jump - SignFrame + 2) : At(SignPulse2, jump - SignTurns), At(SignIn, jump),
                turned ? -45 : 0};
    }
    const auto letter = (piece - Sides) % Letters;
    const int f = frame - StartOf(letter);
    const bool top = letter < TopLetters;
    const int aside = letter == 0 || letter == TopLetters ? -1 : letter == TopLetters - 1 || letter == Letters - 1 ? 1 : 0;
    return {aside * At(LetterAside, f), -At(NameJump, jump) - (top ? At(LetterRise, f) : 0), At(LetterScale, f), At(LetterIn, f)};
}

namespace {

// ---- The word -------------------------------------------------------------------------------------
// Distances are measured at twice the size, then two by two pixels become one.
constexpr int Fine = 2;

// Squared distance to the nearest set cell along one line, after Felzenszwalb and Huttenlocher.
void Along(std::vector<float>& f, std::vector<float>& out, std::vector<int>& v, std::vector<float>& z, int n) {
    int k = 0;
    v[0] = 0, z[0] = -std::numeric_limits<float>::max(), z[1] = std::numeric_limits<float>::max();
    for (int q = 1; q < n; ++q) {
        float s;
        for (;; --k) {
            const int p = v[std::size_t(k)];
            s = ((f[std::size_t(q)] + float(q * q)) - (f[std::size_t(p)] + float(p * p))) / float(2 * (q - p));
            if (s > z[std::size_t(k)] || k == 0)
                break;
        }
        if (s > z[std::size_t(k)])
            ++k;
        v[std::size_t(k)] = q, z[std::size_t(k)] = s, z[std::size_t(k) + 1] = std::numeric_limits<float>::max();
    }
    k = 0;
    for (int q = 0; q < n; ++q) {
        while (z[std::size_t(k) + 1] < float(q))
            ++k;
        const int p = v[std::size_t(k)];
        out[std::size_t(q)] = float((q - p) * (q - p)) + f[std::size_t(p)];
    }
}
// How far each cell is from the shape: above 0 outside, below 0 inside.
std::vector<float> Distances(const std::vector<bool>& set, int w, int h) {
    constexpr float Far = 1e6f;
    const auto side = [&](bool inside) {
        std::vector<float> d(set.size());
        for (std::size_t i = 0; i < d.size(); ++i)
            d[i] = set[i] != inside ? 0 : Far;
        const auto n = std::size_t(std::max(w, h));
        std::vector<float> f(n), out(n), z(n + 1);
        std::vector<int> v(n);
        for (int x = 0; x < w; ++x) {
            for (int y = 0; y < h; ++y)
                f[std::size_t(y)] = d[std::size_t(y * w + x)];
            Along(f, out, v, z, h);
            for (int y = 0; y < h; ++y)
                d[std::size_t(y * w + x)] = out[std::size_t(y)];
        }
        for (int y = 0; y < h; ++y) {
            std::copy_n(d.begin() + y * w, w, f.begin());
            Along(f, out, v, z, w);
            std::copy_n(out.begin(), w, d.begin() + y * w);
        }
        return d;
    };
    auto out = side(false);
    const auto in = side(true);
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = std::sqrt(out[i]) - std::sqrt(in[i]);
    return out;
}

enum class Paint { Plain, Dots, Stripes };
struct Character {
    const char* text;
    float size;            // of the font, to the others
    float fat;             // how far the face goes beyond the glyph, in pixels of the canvas
    unsigned face, light, side; // seen on screen: near the player's own logo
    Paint paint;
};
// Ours: the colours, the patterns and the sizes are near those of the logo the player drew for the
// companion (its file is not packaged, nor read).
constexpr std::array<Character, 9> WordLetters{{{"C", 1.22f, 4.5f, 0x1AA626, 0x36B93C, 0x0B7A1C, Paint::Dots},
                                                {"o", 1, 4.5f, 0x0080E2, 0x1E95EE, 0x0455A5, Paint::Stripes},
                                                {"m", 1, 4.5f, 0x0080E2, 0x1E95EE, 0x0455A5, Paint::Stripes},
                                                {"p", 1, 4.5f, 0x0080E2, 0x1E95EE, 0x0455A5, Paint::Stripes},
                                                {"a", 1, 2.2f, 0x1EAA26, 0x3ABD3F, 0x0B7A1C, Paint::Dots},
                                                {"n", 1, 4.5f, 0xFB1F52, 0xFB1F52, 0xB90A38, Paint::Plain},
                                                {"i", 1, 3.6f, 0xFD5A04, 0xFD5A04, 0xC23800, Paint::Plain},
                                                {"o", 1, 4.5f, 0xFD7004, 0xFF8C1E, 0xC84A00, Paint::Stripes},
                                                {"n", 1, 4.5f, 0xFD4F02, 0xFD4F02, 0xBE2E00, Paint::Plain}}};
constexpr float Rim = 4.5f, Deep = 6, Glow = 12, Tight = 3.5f, Wide = 812; // ours, in pixels of the canvas

Picture DrawWord(const GameArt& art) {
    using draw::Seen;
    const int w = WordWidth * Fine, h = WordHeight * Fine;
    GameArt::Canvas big{art, w, h};
    // The letters one by one: their places, then how far every cell is from each of them.
    float em = 100, natural = 0;
    for (const auto& c : WordLetters)
        natural += big.Width(c.text, c.size * em);
    const float letters = Wide - float(WordLetters.size() - 1) * Tight;
    em *= letters / natural; // whatever the font, the word has its width
    struct Field {
        int x, w;
        std::vector<float> d;
    };
    std::vector<Field> fields;
    float at = (float(WordWidth) - Wide) / 2;
    constexpr int Pad = 48;
    for (const auto& c : WordLetters) {
        const float width = big.Width(c.text, c.size * em);
        Field f{int(at) * Fine - Pad, (int(width) + 1) * Fine + 2 * Pad, {}};
        GameArt::Canvas cell{art, f.w, h};
        // Canvas::Text puts the base 0.48 em under the line's middle: all the letters stand on one line.
        cell.Text(float(Pad) + (at - std::floor(at)) * Fine, float(Fine) * (165 - c.size * em * 0.48f), c.text,
                  {c.size * em * Fine / 48, draw::White});
        std::vector<bool> set(cell.px.size());
        for (std::size_t i = 0; i < set.size(); ++i)
            set[i] = cell.px[i].a >= .5f;
        f.d = Distances(set, f.w, h);
        fields.push_back(std::move(f));
        at += width + Tight;
    }
    const auto distance = [&](const Field& f, int x, int y) {
        x -= f.x;
        return x < 0 || y < 0 || x >= f.w || y >= h ? 99.f * Fine : f.d[std::size_t(y * f.w + x)];
    };
    const auto cover = [](float d) { return std::clamp(.5f - d, 0.f, 1.f); };
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            // Under them all: an orange glow, as the game's own subtitle has, and one white rim.
            float rim = 999, glow = 999;
            for (std::size_t i = 0; i < fields.size(); ++i) {
                const auto& f = fields[i];
                const float fat = WordLetters[i].fat * Fine;
                rim = std::min(rim, std::min(distance(f, x, y), distance(f, x, y - int(Deep * Fine))) - fat);
                glow = std::min(glow, distance(f, x - 2 * Fine, y - int((Deep + 5) * Fine)) - fat);
            }
            const float soft = 1 - std::clamp(glow / (Glow * Fine), 0.f, 1.f);
            if (soft > 0)
                big.Put(x, y, Seen(0xE88A00), soft * soft * .75f);
            big.Put(x, y, Seen(0xFFFDF0), cover(rim - Rim * Fine));
            for (std::size_t i = 0; i < fields.size(); ++i) {
                const auto& c = WordLetters[i];
                const float low = [&] { // the depth: the same shape, lower and lower
                    float d = 999;
                    for (int s = 1; s <= int(Deep * Fine); s += 2)
                        d = std::min(d, distance(fields[i], x, y - s));
                    return d;
                }();
                big.Put(x, y, Seen(c.side), cover(low - c.fat * Fine));
                const float d = distance(fields[i], x, y);
                const float face = cover(d - c.fat * Fine);
                if (face <= 0)
                    continue;
                const float px = float(x) / Fine, py = float(y) / Fine;
                float light = 0;
                if (c.paint == Paint::Dots) { // every other row is half a step aside
                    constexpr float Step = 18, Radius = 4.4f;
                    const float row = std::floor(py / (Step * .62f));
                    const float dx = px - (std::floor(px / Step - .5f * std::fmod(row, 2.f)) + .5f + .5f * std::fmod(row, 2.f)) * Step;
                    light = cover((std::hypot(dx, py - (row + .5f) * Step * .62f) - Radius) * Fine);
                } else if (c.paint == Paint::Stripes) {
                    constexpr float Step = 18;
                    const float t = (px + py) * .7071f / Step;
                    light = cover((std::abs(t - std::floor(t) - .5f) * Step - Step * .24f) * Fine);
                }
                big.Put(x, y, draw::Mix(Seen(c.face), Seen(c.light), light), face);
            }
        }
    }
    GameArt::Canvas out{art, WordWidth, WordHeight};
    for (int y = 0; y < WordHeight; ++y) {
        for (int x = 0; x < WordWidth; ++x) {
            auto& p = out.px[std::size_t(y * WordWidth + x)];
            for (int j = 0; j < Fine; ++j) {
                for (int i = 0; i < Fine; ++i) {
                    const auto& s = big.px[std::size_t((y * Fine + j) * w + x * Fine + i)];
                    p.r += s.r, p.g += s.g, p.b += s.b, p.a += s.a;
                }
            }
            constexpr float K = 1.f / (Fine * Fine);
            p = {p.r * K, p.g * K, p.b * K, p.a * K};
        }
    }
    return out.Finish();
}

// ---- The game's own pictures, at our size ---------------------------------------------------------
Picture Enlarged(const GameArt& art, const Picture& p, int w, int h) {
    const auto& linear = draw::LinearTable();
    GameArt::Canvas c{art, w, h};
    const auto texel = [&](int x, int y) {
        x = std::clamp(x, 0, int(p.width) - 1), y = std::clamp(y, 0, int(p.height) - 1);
        const auto* s = p.rgba.data() + (std::size_t(y) * p.width + std::size_t(x)) * 4;
        const float a = float(s[3]) / 255;
        return draw::Colour{linear[s[0]] * a, linear[s[1]] * a, linear[s[2]] * a, a};
    };
    for (int y = 0; y < h; ++y) {
        const float v = (float(y) + .5f) * float(p.height) / float(h) - .5f, v0 = std::floor(v), t = v - v0;
        for (int x = 0; x < w; ++x) {
            const float u = (float(x) + .5f) * float(p.width) / float(w) - .5f, u0 = std::floor(u), s = u - u0;
            const int a = int(u0), b = int(v0);
            c.px[std::size_t(y * w + x)] = draw::Mix(draw::Mix(texel(a, b), texel(a + 1, b), s),
                                                     draw::Mix(texel(a, b + 1), texel(a + 1, b + 1), s), t);
        }
    }
    return c.Finish();
}
Picture Black(const GameArt& art, const Mask& m, int w, int h) { // the material's colour: 0, 0, 0
    GameArt::Canvas c{art, w, h};
    c.Paint(0, 0, float(w), float(h), [&](float x, float y, draw::Colour& out) {
        out = {0, 0, 0, 1};
        return m.At(x * float(m.width) / float(w), y * float(m.height) / float(h));
    });
    return c.Finish();
}

std::string Numbered(const char* before, std::size_t n, const char* after) {
    return std::string(before) + char('0' + n / 10) + char('0' + n % 10) + after;
}

} // namespace
} // namespace logo

// All of them at once, at the first one asked for: their file is read and unpacked one time only. Each
// leaves when it is delivered.
std::optional<Picture> LogoPage::Draw(const PageDraw& draw, const std::string& rest) {
    using namespace logo;
    std::size_t piece = Pieces;
    const auto [end, error] = std::from_chars(rest.data(), rest.data() + rest.size(), piece);
    if (error != std::errc{} || end != rest.data() + rest.size() || piece >= Pieces)
        return std::nullopt;
    std::scoped_lock lock{drawing_};
    if (drawn_.empty() || !drawn_[piece]) {
        std::vector<std::string> faces, others{"Title_Balloon^w", "TitleSub_WW_01^w"};
        for (std::size_t i = 0; i < Letters; ++i) {
            faces.push_back(Numbered("Title_WW_", i, "^s"));
            others.push_back(Numbered("Title_WWbg_", i, "^w"));
        }
        const auto masks = LayoutMasks(draw.Rom(), "Common_Title_00", faces);
        const auto pictures = masks ? LayoutPictures(draw.Rom(), "Common_Title_00", others, draw.Astc()) : std::nullopt;
        if (!pictures)
            return std::nullopt;
        drawn_.assign(Pieces, std::nullopt);
        const auto lay = [&](std::size_t p, const Picture& picture) {
            const auto r = RestOf(p);
            drawn_[p] = Enlarged(draw.Art(), picture, r.w, r.h);
        };
        lay(Balloon, (*pictures)[0]);
        lay(Sign, (*pictures)[1]);
        for (std::size_t i = 0; i < Letters; ++i) {
            lay(Sides + i, (*pictures)[2 + i]);
            const auto r = RestOf(Faces + i);
            drawn_[Faces + i] = Black(draw.Art(), (*masks)[i], r.w, r.h);
        }
        drawn_[Wordmark] = DrawWord(draw.Art());
    }
    return std::exchange(drawn_[piece], std::nullopt);
}

bool LogoPage::Act(PageTick&, std::string_view action, std::int64_t) {
    if (action != "logo_skip" || done_)
        return false;
    skip_ = true;
    return true;
}

void LogoPage::Publish(PageTick& tick) {
    using namespace logo;
    static const auto keys = [] {
        std::array<std::string, Pieces> out;
        for (std::size_t i = 0; i < Pieces; ++i)
            out[i] = "module:tlc:logo:" + std::to_string(i);
        return out;
    }();
    if (!tick.shown && (done_ || !opened_)) // another page came first, or ours is over
        return;
    if (!opened_)
        opened_ = tick.now;
    const auto say = [&](const char* what, int ms, int missing = 0) {
        char line[128];
        std::snprintf(line, sizeof line, "TLC logo %s, %d ms, missing %d", what, ms, missing);
        tick.Log(line);
    };
    if (tick.now - *opened_ >= DarkMost)
        lit_ = true;
    if (!began_ && lit_)
        began_ = tick.now;
    const auto waited = began_ ? tick.now - *began_ : 0;
    // [DEBUT] Played: seen once is enough. Never read: after a while.
    if (!read_ || sees_ || !began_ || (last_ && tick.now - *last_ > Gap))
        read_ = tick.now;
    last_ = tick.now;
    play_ |= IsPlay(tick.context.seen.screen) || tick.now - *read_ >= Blind;
    // Plain yellow until every picture of the logo is here.
    if (!played_ && !done_ && std::ranges::all_of(keys, [&](const auto& key) { return tick.Here(key); })) {
        if (!std::exchange(drawn_all_, true))
            say("all-here", int((tick.now - *opened_) / 1000));
        if (began_)
            played_ = tick.now;
    }
    const int frame = played_ ? motion::FramesOf(tick.now - *played_) : 0;
    frame_ = played_ && tick.shown && !left_ ? frame : -1;
    const bool was_done = done_, was_left = left_.has_value();
    if (!tick.shown || (!played_ && (skip_ || (play_ && waited >= GiveUp)))) {
        done_ = true;
    }
    if (played_ && !left_ && (skip_ || (play_ && (waited >= Longest || (loaded_ && frame >= Shortest)))))
        left_ = tick.now;
    if (!was_left && !was_done && (left_ || done_)) {
        const auto missing = std::ranges::count_if(keys, [&](const auto& key) { return !tick.Here(key); });
        say(!tick.shown ? "leaves-other-page" : skip_ ? "leaves-touched" : IsPlay(tick.context.seen.screen) ? "leaves-game-played" : "leaves-played-or-unseen",
            int((tick.now - *opened_) / 1000), played_ ? 0 : int(missing));
    }
    // Common_Title_00_Out: N_All, 255 to 0 in 10 frames, the same curve as CardOut's neighbours (flat ends).
    static constexpr auto Out = motion::Table<10>({{0, 255, 0}, {10, 0, 0}});
    const int out = left_ ? motion::FramesOf(tick.now - *left_) : 0;
    if (out >= motion::Last(Out))
        done_ = true; // nothing of it is seen any more: the page turns
    // The other pictures only come after those of the logo: the host has one queue.
    tick.I64("logo.more", drawn_all_);
    tick.I64("logo.next", drawn_all_ || tick.now - *opened_ >= OthersWait);
    if (tick.art && !wave_)
        wave_ = tick.now;
    const int wave = wave_ ? motion::FramesOf(tick.now - *wave_) : 0;
    tick.I64("logo.wave_fx", wave_ ? motion::At(motion::MenuIn, wave) : 0);
    tick.Moving(wave_ && wave <= motion::Last(motion::MenuIn));
    // Over, the page may stay a moment more (the host turns none under a finger): nothing shows.
    tick.Moving(played_ && !done_ && (left_ || frame <= Settled || StirAt(frame) >= 0)); // [DEBUT] StirAt
    char name[24];
    const auto publish = [&](const char* what, std::size_t piece) {
        const auto pose = PoseOf(piece, frame);
        const auto send = [&](const char* suffix, int value) {
            std::snprintf(name, sizeof name, "logo.%s%s", what, suffix);
            tick.I64(name, value);
        };
        send("_x", pose.x), send("_y", pose.y), send("_s", pose.scale), send("_r", pose.turn);
        send("_fx", fx::Mul(std::uint8_t(pose.alpha), std::uint8_t(motion::At(Out, out))));
    };
    publish("balloon", Balloon);
    for (std::size_t i = 0; i < Letters; ++i) // a letter and its side: one motion
        publish(("l" + std::to_string(i)).c_str(), Faces + i);
    publish("word", Wordmark);
    publish("sign", Sign);
}

} // namespace tlc
