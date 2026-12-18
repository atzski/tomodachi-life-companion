// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_art.h"
#include "canvas.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

#include "island_map.h"
#include "thoughts.h"
#include "zstd_decode.h"

#if defined(__clang__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wunused-function"
#pragma clang diagnostic ignored "-Wsign-compare"
#elif defined(_MSC_VER)
#pragma warning(push, 0)
#pragma warning(disable : 4505 4365 4244 4456 4457 4701)
#endif
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include "stb_truetype.h"
#if defined(__clang__)
#pragma clang diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

namespace tlc {
using namespace draw;
namespace {

constexpr std::size_t MaxFile = 64 * 1024 * 1024;

constexpr Colour PortraitBack{1, 0.6308f, 0.1022f}; // #FFD05A, the light shape of the game's list

struct Type { // one frame of the sheet's TypeCharacter animation
    Colour dark, light;
    const char* label;
};
// Same order as Family in island.h; labels of ReplaceMsg/Character.msbt.
constexpr std::array<Type, 16> Types{{
    {Raw(255, 201, 121), Raw(255, 191, 92), "Fuwafuwa"}, {Raw(255, 230, 45), Raw(255, 222, 13), "Nikoniko"},
    {Raw(255, 188, 56), Raw(255, 175, 18), "Honwaka"},   {Raw(255, 153, 71), Raw(255, 139, 41), "Mattari"},
    {Raw(255, 107, 148), Raw(255, 86, 133), "Kirakira"}, {Raw(237, 39, 46), Raw(244, 23, 29), "Gangan"},
    {Raw(255, 81, 66), Raw(255, 66, 48), "Waiwai"},      {Raw(245, 63, 31), Raw(244, 49, 14), "Meramera"},
    {Raw(95, 204, 28), Raw(86, 182, 27), "Mojimoji"},    {Raw(0, 178, 109), Raw(0, 156, 95), "Kicchiri"},
    {Raw(13, 92, 92), Raw(13, 77, 77), "Sin"},           {Raw(6, 127, 36), Raw(5, 108, 31), "Jikkuri"},
    {Raw(78, 203, 245), Raw(48, 186, 233), "Tekipaki"},  {Raw(26, 109, 255), Raw(13, 95, 237), "Baribari"},
    {Raw(51, 64, 255), Raw(38, 50, 233), "Sabasaba"},    {Raw(107, 71, 255), Raw(93, 56, 237), "Bassari"},
}};
struct Group {
    Colour pill;
    const char* label;
};
constexpr std::array<Group, 4> Groups{{{Raw(233, 95, 0), "Nagomi"},
                                       {Raw(178, 1, 0), "Nori"},
                                       {Raw(0, 55, 8), "Cool"},
                                       {Raw(3, 23, 156), "Dry"}}};

struct BondLook {
    Colour card, text;
    Colour label;             // ink of its word on a link (Island_RelationGraphMulti_00_TypeRelation)
    const char *word, *meter; // labels of ReplaceMsg/Relation and ReplaceMsg/RelationMeterRank
    Word plain;               // ours, when the game's word is missing
};
// Indexed by Relation. Know and Friend were compared with the game; which of its other colours
// goes with which tie is inferred (docs/DESIGN_SYSTEM.md). `card` is also the colour of the links of
// Island_RelationGraphMulti_00, frame for frame.
constexpr Colour FamilyCard = Raw(255, 176, 87), FamilyText = Raw(127, 85, 38), FamilyLabel = Raw(0, 21, 24);
constexpr std::array<BondLook, 15> Looks{{
    {Raw(146, 190, 229), Raw(43, 55, 95), Raw(0, 35, 66), "Other", "Know", Word::TieOther},
    {Raw(22, 180, 80), Raw(0, 76, 27), Raw(0, 35, 66), "Know", "Know", Word::TieKnow},
    {Raw(255, 212, 0), Raw(140, 116, 0), Raw(66, 13, 0), "Friend", "Friend", Word::TieFriend},
    {Raw(122, 99, 0), Raw(82, 41, 0), Raw(23, 12, 0), "ExFriend", "ExFriend", Word::TieExFriend},
    {Raw(255, 60, 120), Raw(229, 11, 76), Raw(66, 13, 0), "Lover", "Lover", Word::TieLover},
    {Raw(154, 63, 159), Raw(83, 13, 87), Raw(35, 0, 66), "ExLover", "ExLover", Word::TieExLover},
    {Raw(255, 41, 69), Raw(229, 0, 41), Raw(66, 13, 0), "Couple", "Couple", Word::TieCouple},
    {Raw(148, 33, 79), Raw(59, 22, 46), Raw(24, 0, 4), "Divorce", "Divorce", Word::TieDivorce},
    {FamilyCard, FamilyText, FamilyLabel, "Parent", "ParentAndChild", Word::TieParent},
    {FamilyCard, FamilyText, FamilyLabel, "Child", "ParentAndChild", Word::TieChild},
    {FamilyCard, FamilyText, FamilyLabel, "BrotherSisterOlder", "Family", Word::TieOlder},
    {FamilyCard, FamilyText, FamilyLabel, "BrotherSisterYounger", "Family", Word::TieYounger},
    {FamilyCard, FamilyText, FamilyLabel, "GrandParent", "Relative", Word::TieGrandParent},
    {FamilyCard, FamilyText, FamilyLabel, "GrandChild", "Relative", Word::TieGrandChild},
    {FamilyCard, FamilyText, FamilyLabel, "Relative", "Relative", Word::TieRelative},
}};

// A secret love: the pink of the game's lists (W_LoveBg_00, W_RelationBg_00), links and arrows (frame 7 of
// Island_RelationGraphMulti_00, 8 of Island_RelationGraph_01, with the ink there), the badge of a mutual one
// (TypeLove, frame 3). Its words (ReplaceMsg/RelationState) are the game's or nothing.
constexpr Colour LoveColour = Raw(255, 96, 143), MutualColour = Raw(255, 71, 95);
constexpr Colour LoveLabel = Raw(13, 5, 0), LoveArrowInk = Raw(25, 1, 6);

// One letter of UTF-8; a broken one is a letter too, never a loop.
std::uint32_t LetterAt(const std::string& s, std::size_t& i) {
    const auto c = std::uint8_t(s[i++]);
    const int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    std::uint32_t v = more == 3 ? c & 7u : more == 2 ? c & 15u : more == 1 ? c & 31u : c;
    for (int k = 0; k < more && i < s.size(); ++k)
        v = v << 6 | (std::uint8_t(s[i++]) & 63u);
    return v;
}

// What is drawn of a text. U+2060 (some French names) only forbids a line break and U+200B only allows one: they have
// no ink, and the advance a font may give them would leave a gap.
std::vector<std::uint32_t> CodePoints(const std::string& s) {
    std::vector<std::uint32_t> out;
    for (std::size_t i = 0; i < s.size();) {
        const auto v = LetterAt(s, i);
        if (v != 0x2060 && v != 0x200B)
            out.push_back(v);
    }
    return out;
}

std::string GameWord(const Messages& words, const std::string& label, const std::string& plain) {
    const auto it = words.find(label);
    return it == words.end() || it->second.empty() ? plain : it->second;
}
// The game has a second form, "<label>_00", for feminine words: in these languages only. In the others the same label
// is a plural (USen, EUen), or a word that does not stand alone; the German one of a character neither.
std::string Gendered(Lang lang, const Messages& words, const std::string& label, bool feminine, const char* plain) {
    const auto base = GameWord(words, label, plain);
    const bool two = lang == Lang::EUfr || lang == Lang::USfr || lang == Lang::EUes || lang == Lang::USes ||
                     lang == Lang::EUit || lang == Lang::EUnl ||
                     (lang == Lang::EUde && !label.starts_with("Character/"));
    return feminine && two ? GameWord(words, label + "_00", base) : base;
}
std::string Capital(std::string s) {
    return UpperFirst(std::move(s));
}
std::string LevelText(Lang lang, const Messages& words, std::int32_t stored) {
    auto text = GameWord(words, "MiiTouch_MiiProfile_00/SatisfyLevel", Say(lang, Word::Level));
    if (const auto tag = text.find('\x01'); tag != std::string::npos)
        text.resize(tag);
    return text + std::to_string(std::int64_t{stored} + 1); // stored from 0, shown from 1
}

// The fonts of a script, as fcpx/System_00.bfcpx of its archive lists them: the font that every layout used here names.
// That file gives the size, the rise and the ranges too (with that sign the middle of each font's letters is at the one of the
// Latin capitals, to half a unit). Its other fonts are the symbols of the console's keys, and
// one of the console itself, which the game's files do not have.
struct FontRange {
    std::uint32_t first, last;
};
constexpr std::array<FontRange, 7> KoreanLetters{{{0x1100, 0x11FF}, {0x3130, 0x318F}, {0xA960, 0xA97F}, {0xAC00, 0xD7FF},
                                                  {0xFF61, 0xFF64}, {0x3001, 0x3002}, {0xFF0C, 0xFF0E}}};
constexpr std::array<FontRange, 6> TraditionalLetters{{{0x3400, 0x9FFF}, {0xF900, 0xFAFF}, {0x2E80, 0x2FDF}, {0x3100, 0x312F},
                                                       {0x3001, 0x3002}, {0xFF0C, 0xFF0E}}};
constexpr std::array<FontRange, 7> SimplifiedLetters{{{0x3400, 0x9FFF}, {0xF900, 0xFAFF}, {0x2E80, 0x2FDF}, {0x3100, 0x312F},
                                                      {0x3001, 0x3002}, {0xFF0C, 0xFF0E}, {0x2026, 0x2026}}};
struct FontOf {
    const char* file;
    float scale = 1, rise = 0;
    std::span<const FontRange> only{};
};
struct FontSet {
    const char* archive;
    std::vector<FontOf> fonts; // digits first, then the script's own letters, then all the rest
};
FontSet FontsOf(Script script) {
    switch (script) {
    case Script::Korean:
        return {"Font/Font_KRko.Nin_NX_NVN.bfarc.zs", {{"scft/NinDev-TCNumber.bfttf"},
                {"scft/FOTK-YoonGulimPro790_KRko.bfotf", 0.96f, 6, KoreanLetters}, {"scft/ninP_SeuratCapie-EB_003.bfotf"}}};
    case Script::Simplified:
        return {"Font/Font_CNzh.Nin_NX_NVN.bfarc.zs", {{"scft/NinDev-TCNumber.bfttf"},
                {"scft/FZLanTYK_Te_CNzh.bfttf", 1, 1, SimplifiedLetters}, {"scft/ninP_SeuratCapie-EB_003.bfotf"}}};
    case Script::Traditional:
        return {"Font/Font_TWzh.Nin_NX_NVN.bfarc.zs", {{"scft/NinDev-TCNumberB.bfttf"},
                {"scft/DFPT_Y8_TWzh.bfttf", 1, 4, TraditionalLetters}, {"scft/ninP_SeuratCapie-B_003.bfotf"}}};
    default:
        return {"Font/Font.Nin_NX_NVN.bfarc.zs", {{"scft/NinDev-TCNumber.bfttf"}, {"scft/ninP_SeuratCapie-EB_003.bfotf"}}};
    }
}

// Where a text without spaces may be cut. Never a line that starts with one of the first, nor one that ends with one of
// the second (the usual rule of these scripts; the game cuts its own texts by hand).
constexpr std::u32string_view Closing = U"\u3001\u3002\uFF0C\uFF0E\u30FB\uFF1A\uFF1B\uFF1F\uFF01\uFF09\u300D\u300F\u3011\u3015\u300B\u3009\u30FC"
                                        U"\u3041\u3043\u3045\u3047\u3049\u3063\u3083\u3085\u3087\u308E"
                                        U"\u30A1\u30A3\u30A5\u30A7\u30A9\u30C3\u30E3\u30E5\u30E7\u30EE\u3005\u2026\uFF5E\u301C\u201D\u2019"
                                        U"!?,.:;)%";
constexpr std::u32string_view Opening = U"\uFF08\u300C\u300E\u3010\u3014\u300A\u3008\u201C\u2018(";
bool CutBetween(std::uint32_t a, std::uint32_t b) {
    return (WideLetter(a) || WideLetter(b)) && a != ' ' && b != ' ' && Closing.find(char32_t(b)) == Closing.npos &&
           Opening.find(char32_t(a)) == Opening.npos && !(a >= '0' && a <= '9') && a != 0x2060 && b != 0x2060;
}
// Curve of the game's animations: cubic Hermite between keys, slopes per frame.
struct Key {
    float frame, value, slope;
};
float Curve(std::span<const Key> keys, float t) {
    if (t <= keys.front().frame)
        return keys.front().value;
    for (std::size_t i = 1; i < keys.size(); ++i) {
        const Key &a = keys[i - 1], &b = keys[i];
        if (t >= b.frame)
            continue;
        const float d = b.frame - a.frame, s = (t - a.frame) / d, s2 = s * s, s3 = s2 * s;
        return a.value * (2 * s3 - 3 * s2 + 1) + a.slope * d * (s3 - 2 * s2 + s) +
               b.value * (3 * s2 - 2 * s3) + b.slope * d * (s3 - s2);
    }
    return keys.back().value;
}

} // namespace

draw::TypeLook LookOfType(std::size_t type) { return {Types[type].light, Types[type].label}; } // [MII]

namespace draw {
const std::array<float, 256>& LinearTable() {
    static const auto table = [] {
        std::array<float, 256> t{};
        for (std::size_t i = 0; i < t.size(); ++i) {
            const float s = float(i) / 255;
            t[i] = s <= 0.04045f ? s / 12.92f : std::pow((s + 0.055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return table;
}

const std::array<std::uint8_t, 4097>& SrgbTable() {
    static const auto table = [] {
        std::array<std::uint8_t, 4097> t{};
        for (std::size_t i = 0; i < t.size(); ++i) {
            const double v = double(i) / 4096;
            const double s = v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - 0.055;
            t[i] = std::uint8_t(std::lround(255 * s));
        }
        return t;
    }();
    return table;
}
} // namespace draw

struct GameArt::Font {
    ByteVector data;
    stbtt_fontinfo info{};
    float scale = 1, rise = 0;      // beside the others of its set: its size, and how far up, in 48ths of the size
    std::span<const FontRange> only; // the letters it is asked for; empty: all it has
    bool Has(std::uint32_t code_point) const {
        return only.empty() || std::ranges::any_of(only, [&](const FontRange& r) { return code_point >= r.first && code_point <= r.last; });
    }
    bool Open() {
        return stbtt_InitFont(&info, data.data(), stbtt_GetFontOffsetForIndex(data.data(), 0)) != 0;
    }
};


float GameArt::Canvas::Width(const std::string& text, float size) const {
    float total = 0;
    for (const auto cp : CodePoints(text)) {
        int glyph = 0, advance = 0, bearing = 0;
        const auto* f = art.Face(cp, glyph);
        stbtt_GetGlyphHMetrics(&f->info, glyph, &advance, &bearing);
        total += float(advance) * stbtt_ScaleForMappingEmToPixels(&f->info, size * f->scale);
    }
    return total;
}

std::string GameArt::Canvas::Cut(const std::string& text, float scale, float max_width) const {
    if (Width(text, scale * 48) <= max_width)
        return text;
    static constexpr const char* End = "...";
    std::string out = text;
    while (!out.empty() && Width(out + End, scale * 48) > max_width) {
        while (out.size() > 1 && (std::uint8_t(out.back()) & 0xC0) == 0x80)
            out.pop_back();
        out.pop_back();
        while (!out.empty() && out.back() == ' ')
            out.pop_back();
    }
    return out + End;
}

void GameArt::Canvas::Text(float x, float y, const std::string& text, const Style& s, int align, float max_width) {
    float size = s.scale * 48; // the game's font is 48 units high
    float width = Width(text, size);
    if (max_width > 0 && width > max_width) { // squeeze a long name rather than cut it
        size *= max_width / width;
        width = max_width;
    }
    if (align == 1)
        x -= width / 2;
    else if (align == 2)
        x -= width;
    const float base = y + size * 0.48f; // measured on a capture of the game
    constexpr int Pad = 8;
    const int bw = int(width + size) + 2 * Pad, bh = int(size * 1.6f) + 2 * Pad;
    const int ox = int(std::floor(x)) - Pad, oy = int(std::floor(base - size * 1.1f)) - Pad;
    std::vector<float> cover(std::size_t(bw) * std::size_t(bh));
    std::vector<std::uint8_t> bitmap;
    for (const auto cp : CodePoints(text)) {
        int glyph = 0, advance = 0, bearing = 0, gx0 = 0, gy0 = 0, gx1 = 0, gy1 = 0;
        const auto* f = art.Face(cp, glyph);
        const float k = stbtt_ScaleForMappingEmToPixels(&f->info, size * f->scale), foot = base - size * f->rise / 48;
        const float fx = x - std::floor(x), fy = foot - std::floor(foot);
        stbtt_GetGlyphHMetrics(&f->info, glyph, &advance, &bearing);
        stbtt_GetGlyphBitmapBoxSubpixel(&f->info, glyph, k, k, fx, fy, &gx0, &gy0, &gx1, &gy1);
        const int gw = gx1 - gx0, gh = gy1 - gy0;
        if (gw > 0 && gh > 0 && gw <= 512 && gh <= 512) {
            bitmap.assign(std::size_t(gw) * std::size_t(gh), 0);
            stbtt_MakeGlyphBitmapSubpixel(&f->info, bitmap.data(), gw, gh, gw, k, k, fx, fy, glyph);
            for (int b = 0; b < gh; ++b) {
                for (int a = 0; a < gw; ++a) {
                    const int cx = int(std::floor(x)) + gx0 + a - ox;
                    const int cy = int(std::floor(foot)) + gy0 + b - oy;
                    if (cx < 0 || cy < 0 || cx >= bw || cy >= bh)
                        continue;
                    auto& d = cover[std::size_t(cy) * std::size_t(bw) + std::size_t(cx)];
                    d = std::max(d, float(bitmap[std::size_t(b) * std::size_t(gw) + std::size_t(a)]) / 255);
                }
            }
        }
        x += float(advance) * k;
    }
    const auto at = [&](int a, int b) {
        return a < 0 || b < 0 || a >= bw || b >= bh
                   ? 0.f
                   : cover[std::size_t(b) * std::size_t(bw) + std::size_t(a)];
    };
    const auto lay = [&](const Colour& c, auto sample) {
        for (int b = std::max(0, -oy); b < bh && b + oy < h; ++b)
            for (int a = std::max(0, -ox); a < bw && a + ox < w; ++a)
                Put(a + ox, b + oy, c, sample(a, b));
    };
    if (s.shadow)
        lay(Shadow, [&](int a, int b) { return at(a - 2, b - 2); });
    if (s.outline) {
        // The disc of weights is the same for every pixel; rows without ink add nothing (ours:
        // the same picture, only faster).
        static const auto weights = [] {
            constexpr float Radius = 3.2f; // measured on a capture of the game's sheet
            std::array<float, 81> table{};
            for (int dy = -4; dy <= 4; ++dy)
                for (int dx = -4; dx <= 4; ++dx) {
                    const float far = std::sqrt(float(dx * dx + dy * dy));
                    table[std::size_t((dy + 4) * 9 + dx + 4)] = std::clamp(Radius + 0.5f - far, 0.f, 1.f);
                }
            return table;
        }();
        std::vector<std::uint8_t> inked(std::size_t(bh), 0);
        for (int b = 0; b < bh; ++b)
            inked[std::size_t(b)] = std::any_of(cover.begin() + std::ptrdiff_t(b) * bw,
                                                cover.begin() + std::ptrdiff_t(b + 1) * bw, [](float v) { return v > 0; });
        lay(*s.outline, [&](int a, int b) {
            float best = 0;
            for (int dy = -4; dy <= 4 && best < 1; ++dy) {
                if (b + dy < 0 || b + dy >= bh || !inked[std::size_t(b + dy)])
                    continue;
                const float* row = weights.data() + (dy + 4) * 9 + 4;
                for (int dx = -4; dx <= 4; ++dx)
                    if (row[dx] > 0)
                        best = std::max(best, at(a + dx, b + dy) * row[dx]);
            }
            return best;
        });
    }
    lay(s.colour, at);
}

std::vector<std::string> GameArt::Canvas::Lines(const std::string& text, float scale, float max_width, std::size_t max_lines) const {
    // What is never cut: a word up to its space; in the scripts without spaces, a letter; in German, where a word may be
    // longer than a line, a part up to its hyphen.
    struct Piece {
        std::string text;
        bool spaced; // after the space it was cut at
    };
    std::vector<Piece> pieces;
    bool spaced = false, wide = false;
    for (std::size_t from = 0, at = 0; at < text.size();) {
        const auto start = at;
        const auto letter = LetterAt(text, at);
        wide |= WideLetter(letter);
        if (letter == ' ') {
            pieces.push_back({text.substr(from, start - from), spaced});
            from = at, spaced = true;
            continue;
        }
        auto next = at;
        const auto after = at < text.size() ? LetterAt(text, next) : ' ';
        const bool hyphen = letter == '-' && start > from && after != ' ' && art.lang_ == Lang::EUde;
        if (at == text.size() || letter == 0x200B || (after != ' ' && (hyphen || CutBetween(letter, after)))) {
            pieces.push_back({text.substr(from, at - from), spaced});
            from = at, spaced = false;
        }
    }
    const auto fill = [&](float room) {
        std::vector<std::string> out;
        std::string line;
        for (const auto& piece : pieces) {
            const auto longer = line.empty() ? piece.text : line + (piece.spaced ? " " : "") + piece.text;
            if (!line.empty() && Width(longer, scale * 48) > room && out.size() + 1 < max_lines) {
                out.push_back(line);
                line = piece.text;
            } else {
                line = longer;
            }
        }
        if (!line.empty())
            out.push_back(line);
        return out;
    };
    auto out = fill(max_width);
    if (wide && max_lines == 2 && out.size() == 2) // a name on two lines: halves, not one letter left alone (ours)
        for (float room = max_width / 2; room < max_width; room += max_width / 16)
            if (auto even = fill(room); Width(even.back(), scale * 48) <= room)
                return even;
    return out;
}

const GameArt::Font* GameArt::Face(std::uint32_t code_point, int& glyph) const {
    for (const auto& f : fonts_) {
        glyph = f->Has(code_point) ? stbtt_FindGlyphIndex(&f->info, int(code_point)) : 0;
        if (glyph != 0)
            return f.get();
    }
    glyph = stbtt_FindGlyphIndex(&fonts_.back()->info, '?');
    return fonts_.back().get();
}

std::size_t GameArt::Missing(const std::string& text) const {
    return std::size_t(std::ranges::count_if(CodePoints(text), [&](std::uint32_t letter) {
        return std::ranges::none_of(fonts_, [&](const auto& f) { return f->Has(letter) && stbtt_FindGlyphIndex(&f->info, int(letter)) != 0; });
    }));
}

GameArt::GameArt() = default;
GameArt::GameArt(const GameArt&) = default;
GameArt::~GameArt() = default;

namespace {
Messages WordsOf(const RomReader& read, const std::string& path) {
    Messages out;
    const auto packed = read(path);
    const auto archive = packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
    if (!archive)
        return out;
    for (const std::string name :
         {"ReplaceMsg/Character.msbt", "ReplaceMsg/Relation.msbt", "ReplaceMsg/RelationMeterRank.msbt",
          "ReplaceMsg/RelationState.msbt", // the words of a secret love
          "LayoutMsg/MiiTouch_MiiProfile_00.msbt", "LayoutMsg/MiiTouch_FavoriteFoodList_00.msbt",
          "LayoutMsg/Menu_IslandInfo_00.msbt", "LayoutMsg/Common_Footer_00.msbt", // D2: Sort_*
          // [SHOP] T_Today_00, T_CommonNew_00, GuideAfterUnlock
          "LayoutMsg/Menu_ShopFood_00.msbt", "LayoutMsg/Menu_ShopClothes_00.msbt",
          "LayoutMsg/Menu_ShopHouse_00.msbt", "LayoutMsg/Menu_ShopGoods_00.msbt",
          "LayoutMsg/Island_Edit_01.msbt", "LayoutMsg/Island_Menu_00.msbt", // [BUILD] T_BtnSet_Create00, L_BtnRotate_00...
          "LayoutMsg/MiiEditor_Profile_00.msbt"})                           // [MII] L_Personality_00-T_Parameter_*
    {
        const auto slash = name.find('/') + 1;
        const auto prefix = name.substr(slash, name.size() - slash - 5) + "/";
        for (auto& [label, text] : MsbtTexts(SarcFile(*archive, name)))
            out[prefix + label] = std::move(text);
    }
    return out;
}

// Third line of the game's own version file: the number its archives carry ("100" for 1.0.0).
std::string ProductNumber(const RomReader& read) {
    const auto file = read("System/RegionLangMask.txt");
    if (!file)
        return {};
    const std::string text{file->begin(), file->end()};
    std::size_t at = 0;
    for (int line = 0; line < 2; ++line) {
        at = text.find('\n', at);
        if (at == std::string::npos)
            return {};
        ++at;
    }
    const auto end = std::min(text.find_first_not_of("0123456789", at), text.size());
    return end - at <= 6 ? text.substr(at, end - at) : std::string{};
}
} // namespace

std::string IslandTitleText(const Messages& words, const std::string& name) {
    // One tag, the island's name (probable: Menu_IslandInfo_00/IslandName has no other). Without
    // the game's text, or with more than one tag (not guessed at): the name alone (ours: no words
    // of the game are kept in the code).
    auto text = GameWord(words, "Menu_IslandInfo_00/IslandName", "\x01");
    if (std::ranges::count(text, '\x01') != 1)
        text = "\x01";
    const auto tag = text.find('\x01');
    return UpperFirst(text.replace(tag, 1, name));
}

Messages GameArt::LoadWords(const RomReader& read, const std::string& language, std::string* from) {
    std::vector<std::string> paths;
    if (const auto number = ProductNumber(read); !number.empty())
        paths.push_back("Mals/" + language + ".Product." + number + ".sarc.zs");
    const auto first = "Mals/" + language + ".Product.100.sarc.zs";
    paths.push_back(first);
    paths.push_back("base:" + first); // the game without its update
    for (const auto& path : paths) {
        auto words = WordsOf(read, path);
        if (words.empty())
            continue;
        if (from)
            *from = path;
        return words;
    }
    return {};
}

// The fonts of lang_. Without those of its script, but with the ones of the others: English, whose letters they have;
// never a word without its letters.
bool GameArt::LoadFonts(const RomReader& read, std::string* missing) {
    const auto load = [&](const FontSet& set) {
        const auto packed = read(set.archive);
        const auto archive = packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
        if (!archive) {
            if (missing)
                *missing = set.archive;
            return false;
        }
        std::vector<std::shared_ptr<const Font>> fonts;
        for (const auto& of : set.fonts) {
            auto font = std::make_shared<Font>();
            if (auto plain = PlainFont(SarcFile(*archive, of.file)))
                font->data = std::move(*plain);
            if (font->data.empty() || !font->Open()) {
                if (missing)
                    *missing = of.file;
                return false;
            }
            font->scale = of.scale, font->rise = of.rise, font->only = of.only;
            fonts.push_back(std::move(font));
        }
        const auto weigh = [](const auto& of) {
            std::size_t bytes = 0;
            for (const auto& font : of)
                bytes += font->data.size();
            return bytes;
        };
        bytes_ = bytes_ - weigh(fonts_) + weigh(fonts);
        fonts_ = std::move(fonts);
        return true;
    };
    if (load(FontsOf(ScriptOf(lang_))))
        return true;
    if (ScriptOf(lang_) == Script::Latin || ScriptOf(lang_) == Script::Japanese) // the same fonts
        return false;
    lang_ = DefaultLang;
    return load(FontsOf(Script::Latin));
}

std::shared_ptr<const GameArt> GameArt::In(const RomReader& read, Lang lang) const {
    std::shared_ptr<GameArt> art{new GameArt{*this}};
    art->lang_ = lang;
    if (std::string_view{FontsOf(ScriptOf(lang)).archive} == FontsOf(ScriptOf(lang_)).archive || art->LoadFonts(read, nullptr))
        return art;
    return nullptr;
}

std::shared_ptr<const GameArt> GameArt::Load(const RomReader& read, std::string* missing, Lang lang) {
    const auto lacks = [&](const std::string& what) {
        if (missing)
            *missing = what;
        return nullptr;
    };
    std::shared_ptr<GameArt> art{new GameArt};
    art->lang_ = lang;
    if (!art->LoadFonts(read, missing))
        return nullptr;
    struct Wanted {
        const char* name;
        Mask* into;
    };
    const auto fetch = [&](const char* layout, std::initializer_list<Wanted> list) {
        const auto packed = read(std::string("Layout/") + layout + ".Nin_NX_NVN.blarc.zs");
        const auto archive = packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
        if (!archive) {
            lacks(std::string("Layout/") + layout);
            return false;
        }
        const auto textures = SarcFile(*archive, "timg/__Combined.bntx");
        for (const auto& w : list) {
            auto mask = BntxMask(textures, w.name);
            if (!mask) {
                lacks(std::string("Layout/") + layout + " " + w.name);
                return false;
            }
            art->bytes_ += mask->r.size() + mask->g.size();
            *w.into = std::move(*mask);
        }
        return true;
    };
    Mask wave, bend;
    if (!fetch("MiiTouch_MiiProfile_00", {{"CmnFacePartsBG_00^r", &art->pattern_},
                                          {"ProfCardCorner^s", &art->card_corner_},
                                          {"ProfileCardBaseWave^s", &art->card_wave_},
                                          {"CharacterBg^s", &art->pill_},
                                          {"CornerM^s", &art->corner_},
                                          {"ProfCardRankingBg^s", &art->ranking_},
                                          {"MiiSilhouette_00^s", &art->silhouette_},
                                          {"CircleS_00^s", &art->dot_},
                                          {"Line^s", &art->line_}}) ||
        !fetch("MiiTouch_RelationRanking_00", {{"RankTextBase_L^s", &art->bubble_left_},
                                               {"RankTextBase_R^s", &art->bubble_right_},
                                               {"LoveFightBg^s", &art->badge_}}) ||
        !fetch("MiiTouch_FavoriteFood_00", {{"BtnWdRectSS_00^s", &art->food_row_}, {"CornerS^s", &art->icon_corner_}}) ||
        !fetch("MiiTouch_GaugeStomach_00", {{"StomachBG^s", &art->stomach_back_},
                                            {"Stomach_00^s", &art->stomach_},
                                            {"Stomach_01^s", &art->stomach_inside_}}) ||
        !fetch("Common_GaugeSatisfy_00", {{"Gauge_00^s", &art->gauge_}, {"Gauge_01^s", &art->gauge_base_}}) ||
        !fetch("Button_Main_00", {{"BtnMain_00^s", &art->button_},
                                  {"BtnMain_01^s", &art->button_pressed_},
                                  {"Indirect_Btn_00+r", &art->button_bend_},
                                  {"RoughLine_00^r", &art->rough_}}) ||
        !fetch("Button_CategoryText_00", {{"BtnWdRectSS_01^s", &art->tab_}}) ||
        !fetch("Common_MenuBGPa_00", {{"LoopWave_00^s", &wave}, {"Indirect_Wave+t", &bend}})) {
        return nullptr;
    }
    if (art->pattern_.width != 768 || art->pattern_.height != 768)
        return lacks("CmnFacePartsBG_00 size");
    // The page of things only: the rest of the companion does without it. Icons of the categories
    // as Menu_Item_00 shows them (the first of each row of its own categories), the paper of its list
    // by category (Menu_Item_00_TypeCategory: food, clothes, treasures, building, house), and the
    // marks of one thing (Menu_ItemListTum_00, Common_NewSmall_00).
    auto& icons = art->shelf_icons_;
    auto& papers = art->papers_;
    art->items_ok_ =
        fetch("Menu_Item_00", {{"IconCatFood^s", &icons[0]},
                               {"IconCatTops^s", &icons[1]},
                               {"IconCatCoordinate^s", &icons[2]},
                               {"IconCatOther^s", &icons[3]},
                               {"IconCatObj^s", &icons[4]},
                               {"IconCatGround^s", &icons[5]},
                               {"IconInteriorSet^s", &icons[6]},
                               {"IconCatUGC^s", &icons[7]},
                               {"MiiPresentBG_Food^r", &papers[0]},
                               {"MiiPresentBG_Clothes^r", &papers[1]},
                               {"MiiPresentBG_Goods^r", &papers[2]},
                               {"MiiPresentBG_IslandEdit^r", &papers[3]},
                               {"MiiPresentBG_House^r", &papers[4]}}) &&
        fetch("Button_CategoryIcon_00", {{"DropBtn_00^s", &art->drop_}}) &&
        fetch("Menu_ItemListTum_00", {{"HaveNumBase^s", &art->have_}}) &&
        fetch("Common_NewSmall_00", {{"New_00_00^s", &art->new_dot_}, {"New_00_01^s", &art->new_shadow_}});
    for (const auto& paper : papers)
        art->items_ok_ = art->items_ok_ && paper.width == 512 && paper.height == 512;
    // D2: the arrows of a thing's card; the card does without them.
    art->page_arrow_ok_ = fetch("Common_ArrowPage_00", {{"ArrowPage^s", &art->page_arrow_}}) &&
                          art->page_arrow_.width > 0 && art->page_arrow_.height > 0;
    art->bird_view_ok_ = fetch("Island_Edit_01", {{"IconIslandToolBirdView^s", &art->bird_view_}});
    art->back_ok_ = fetch("Common_FooterKey_00", {{"IconFooterBack^s", &art->back_}});
    // [SEEN] The thought bubbles: nothing is shown without them.
    art->thoughts_ok_ = fetch("Balloon_Icon_00", {{"MiiTouchBalloon_00^s", &art->thought_[0]},
                                                  {"MiiTouchBalloon_01^s", &art->thought_[1]},
                                                  {"MiiTouchBalloon_02^s", &art->thought_[2]},
                                                  {"MiiTouchBalloon_03^s", &art->thought_[3]},
                                                  {"MiiTouchBalloon_04^s", &art->thought_[4]},
                                                  {"MiiTouchBalloonS_00^s", &art->thought_dot_},
                                                  {"IconTrouble_00^s", &art->scribble_[0]},
                                                  {"IconTrouble_01^s", &art->scribble_[1]},
                                                  {"IconTrouble_02^s", &art->scribble_[2]},
                                                  {"IconTrouble_03^s", &art->scribble_[3]}});
    // The page of relations: its links are drawn plainer without these (BC5: colour mix, then shape).
    art->relations_ok_ = fetch("Island_RelationGraphMulti_00", {{"RelationMulti_L^t", &art->link_}, {"RelationMulti_Arrow00^t", &art->link_point_}}) &&
                         fetch("Island_RelationGraph_01", {{"RelationArrow_00^t", &art->arrow_},
                                                       {"OneWayLoveBase_L^s", &art->cloud_[0]},
                                                       {"OneWayLoveBase_C^s", &art->cloud_[1]},
                                                       {"OneWayLoveBase_C2^s", &art->cloud_[2]},
                                                       {"OneWayLoveBase_R^s", &art->cloud_[3]}}) &&
                         art->link_.width == 32 && art->link_.height == 64 && !art->link_.g.empty() &&
                         art->link_point_.width == 32 && art->link_point_.height == 64 && !art->link_point_.g.empty() &&
                         !art->arrow_.g.empty();
    art->wave_ = art->TraceWave(wave, bend);
    art->bytes_ += art->wave_.size() * sizeof(WavePoint);
    return art;
}

// The game bends a fixed mask with a second texture; we keep the row where it becomes opaque.
std::vector<WavePoint> GameArt::TraceWave(const Mask& wave, const Mask& bend) const {
    constexpr int Frames = WaveFrames / WaveStep;
    constexpr float Centre = 540 + 395, Half = 144; // P_Wave_00: 288 px high, centred at y -395
    const std::array<Key, 3> grow_x{{{0, 0, 0}, {250, 0.1f, 0}, {500, 0, 0}}};
    const std::array<Key, 3> grow_y{{{0, 0, 0}, {250, 0.15f, 0}, {500, 0, 0}}};
    std::vector<WavePoint> out(std::size_t(Frames) * WaveColumns);
    std::array<float, WaveColumns> edges{};
    for (int f = 0; f < Frames; ++f) {
        const float t = float(f * WaveStep), slide = t / WaveFrames;
        const float ax = Curve(grow_x, std::fmod(t, 500.f)) * 2, ay = Curve(grow_y, std::fmod(t, 500.f)) * 2;
        const auto solid = [&](float gx, float dy) {
            float bu = gx / float(bend.width) * 0.2f + 0.5f + slide;
            bu = std::fabs(bu - 2 * std::floor(bu / 2 + 0.5f)); // mirrored
            const float bx = bu * float(bend.width);
            const float by = std::clamp(dy / float(bend.height) + 0.5f, 0.f, 1.f) * float(bend.height);
            float u = gx / float(wave.width) + 0.5f + slide + (bend.At(bx, by) - 0.5f) * ax;
            const float v = dy / float(wave.height) + 0.5f + 0.6f + (bend.At(bx, by, true) - 0.5f) * ay;
            u -= std::floor(u);
            return wave.At(u * float(wave.width), std::clamp(v, 0.f, 1.f) * float(wave.height));
        };
        for (int c = 0; c < WaveColumns; ++c) {
            const float gx = (float(c) + 0.5f) * 1240 / WaveColumns - 620;
            float edge = Half;
            for (float dy = -Half; dy < Half; dy += 4) {
                if (solid(gx, dy) < 0.5f)
                    continue;
                float above = dy - 4;
                edge = dy;
                for (int halving = 0; halving < 6; ++halving) {
                    const float middle = (above + edge) / 2;
                    (solid(gx, middle) < 0.5f ? above : edge) = middle;
                }
                break;
            }
            edges[std::size_t(c)] = Centre + std::max(edge, -Half);
        }
        for (int c = 0; c < WaveColumns; ++c) {
            const int left = std::max(c - 1, 0), right = std::min(c + 1, WaveColumns - 1);
            const float slope = (edges[std::size_t(right)] - edges[std::size_t(left)]) / float(right - left);
            const int steep = std::clamp(int(std::lround(slope)), -(WaveSlopes / 2), WaveSlopes / 2) + WaveSlopes / 2;
            const int parts = int(std::lround(edges[std::size_t(c)] * WaveParts));
            out[std::size_t(f) * WaveColumns + std::size_t(c)] = {
                std::int16_t(parts / WaveParts), std::uint8_t(steep * WaveParts + parts % WaveParts)};
        }
    }
    return out;
}

Picture GameArt::WaveEdge(int index) {
    constexpr int W = 1240 / WaveColumns, H = 80;
    const float slope = float(index / WaveParts - WaveSlopes / 2) / W;
    const float middle = 72 + float(index % WaveParts) / WaveParts;
    Picture out{std::uint32_t(W), std::uint32_t(H), {}};
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const float cover = std::clamp(middle + slope * (float(x) + 0.5f - W / 2.f) - float(y), 0.f, 1.f);
            // #FFC100, the background of the page
            out.rgba.insert(out.rgba.end(), {0xFF, 0xC1, 0x00, std::uint8_t(std::lround(cover * 255))});
        }
    }
    return out;
}

Picture GameArt::WavePicture() const {
    Canvas c{*this, 1240, 1080 - WaveTop};
    c.Paint(0, 0, 1240, float(c.h), [&](float x, float y, Colour& out) {
        out = Mix(Raw(255, 179, 48), Raw(255, 163, 26), c.Pattern(x - 620, y + WaveTop - 935, 1, -0.1f, 0.6f));
        return 1.f;
    });
    return c.Finish();
}

namespace {
// Colours of MiiTouch_MiiProfile_00's titles (the "white" of their materials).
constexpr Colour LikeFoodInk = Raw(228, 37, 12), LikeInk = Raw(219, 94, 0), DislikeInk = Raw(26, 51, 145);
// Our facts, in the two styles the sheet had for them since 0.2.0.
constexpr Colour DateBack = Raw(255, 170, 114), DateInk = Raw(125, 4, 0), FactBack = Raw(255, 220, 198);
// The card's paper, with its printed shapes (W_Bg_00).
constexpr Colour PaperDark = Raw(255, 228, 155), PaperLight = Raw(255, 217, 127);
// Where the foods take the place of the relations: the frame of W_RankingBg_00, as on the sheet.
constexpr float TastesLeft = 21, TastesTop = 408;
// The button that swaps them (ours, in the place of the game's "Autres classements" key), centre.
constexpr float SwitchX = 436.5f, SwitchY = 444;
// Room of a title of the sheet: its card; left of that button.
constexpr float SheetTitle = 512, BesideSwitch = 244;
} // namespace

void GameArt::Food(Canvas& c, float x, float y, const FoodLine& line, const IconSource& icons,
                   const Messages& words) const {
    // MiiTouch_FavoriteFood_00 at rest, (x, y) the part's centre, y down. W_Base_01: 600 x 128 at
    // 0.75, its bottom 50 below the centre and 3 to the right, mask BtnWdRectSS_00 (left half,
    // mirrored), colour (250, 250, 250).
    constexpr float K = 0.75f;
    const float x0 = x + 3 - 300 * K, y0 = y + 50 - 128 * K;
    c.Paint(x0, y0, 600 * K, 128 * K, [&](float px_, float py_, Colour& out) {
        out = Raw(250, 250, 250);
        const float u = (px_ - x0) / K;
        return food_row_.At(std::min(u, 600 - u), (py_ - y0) / K);
    });
    // N_Null_09 (bottom 30 below, scale 1.05): W_FoodIconBg_00 60 x 58, white, CornerS corners;
    // P_FoodIcon_00 53 x 0.98, its shadow P_FoodIconSh_00 1 px right and down, black at 50.
    constexpr float N = 1.05f;
    const float ix = x - 245 * N, iy = y + 0.6f;
    c.Box(icon_corner_, ix - 30 * N, iy - 29 * N, 60 * N, 58 * N, White);
    const auto icon = line.state == FoodLine::State::Shown && !line.icon.empty() && icons
                          ? icons(line.icon, FoodIconSide)
                          : nullptr;
    if (icon) {
        const int left = int(std::lround(ix - FoodIconSide / 2.f)), top = int(std::lround(iy - FoodIconSide / 2.f));
        c.Lay(*icon, left + 1, top + 1, &Shadow);
        c.Lay(*icon, left, top);
    }
    // T_FoodName_00: 405 x 1.05 wide, left-aligned, its centre 2.7 above the part's, ink.
    const float tx = x + 2 - 405 * N / 2, ty = y - 2.7f, size = 0.65f * N, room = 405 * N;
    switch (line.state) {
    case FoodLine::State::Shown:
        c.Text(tx, ty, line.name ? *line.name : Say(lang_, Word::NameUnavailable), {size, line.name ? Ink : Grey}, 0, room);
        break;
    case FoodLine::State::Hidden: // the game's word for a food not found yet (its list of foods)
        c.Text(tx, ty, GameWord(words, "MiiTouch_FavoriteFoodList_00/Unknown", Say(lang_, Word::FoodNotGiven)), {size, Ink}, 0, room);
        break;
    case FoodLine::State::Empty:
        c.Text(tx, ty, Say(lang_, Word::NoFood), {0.55f, Grey}, 0, room);
        break;
    case FoodLine::State::Unavailable:
        c.Text(tx, ty, Say(lang_, Word::Unavailable), {0.55f, Grey}, 0, room);
        break;
    }
}

void GameArt::SwitchButton(Canvas& c, float x, float y, const Messages& words) const {
    // Button_Main_00 at rest, as the "Carte" button, at 0.36 of its size.
    constexpr float K = 0.36f;
    const auto lay = [&](const Mask& mask, float dy, const Colour& colour) {
        const float hw = 340 * K, hh = 90 * K, x0 = x - hw, y0 = y + dy * K - hh;
        c.Paint(x0, y0, 2 * hw, 2 * hh, [&](float px_, float py_, Colour& out) {
            out = colour;
            return mask.At((px_ - x0) / (2 * hw) * float(mask.width), (py_ - y0) / (2 * hh) * float(mask.height));
        });
    };
    lay(button_pressed_, 6, Shadow);
    lay(button_pressed_, 0, Raw(200, 200, 200));
    lay(button_, 0, White);
    c.Text(x, y - 4 * K, GameWord(words, "MiiTouch_MiiProfile_00/T_ListChange_00", Say(lang_, Word::OtherRankings)), {0.5f, Ink}, 1,
           2 * 340 * K - 34);
}

void GameArt::Stomach(Canvas& c, float x, float y, std::int32_t fullness, float scale) const {
    // MiiTouch_GaugeStomach_00, N_Nomal_00 (0.35) in L_GaugeStomach_00 (0.9); centre (x, y).
    // P_BG_00: StomachBG, white at 200; P_Base_00: Stomach_00 (255, 90, 50); P_Base_03: Stomach_01
    // (255, 128, 100); P_Gauge_00: Stomach_01 (255, 32, 20) where Stripe8_00 is opaque. That stripe
    // slides from v -14 to +14 over the 100 frames of TraceRatio, frame = EatFullness (probable): one
    // stripe tile is 8 px of the 256 px quad, so the edge goes from 16 px above the bottom (frame 0,
    // below Stomach_01, which ends at row 239) to 16 px below the top (frame 100, above its row 17).
    // From the bottom, the texture being turned by 180 degrees: probable. P_Trace_00 shows the same
    // value under the gauge: hidden, so not drawn.
    const float K = 0.9f * 0.35f * scale;
    const auto lay = [&](const Mask& mask, float side, const Colour& colour, float from_row) {
        const float x0 = x - side * K / 2, y0 = y - side * K / 2;
        c.Paint(x0, y0, side * K, side * K, [&](float px_, float py_, Colour& out) {
            out = colour;
            const float row = (py_ - y0) / K;
            return row < from_row ? 0.f : mask.At((px_ - x0) / K, row);
        });
    };
    lay(stomach_back_, 297, Raw(255, 255, 255, 200), 0);
    lay(stomach_, 256, Raw(255, 90, 50), 0);
    lay(stomach_inside_, 256, Raw(255, 128, 100), 0);
    const float v = -14 + 28 * float(std::clamp(fullness, 0, 100)) / 100;
    lay(stomach_inside_, 256, Raw(255, 32, 20), 256 - (v + 16) * 8);
}

Picture GameArt::Tastes(const SheetFacts& facts, const IconSource& icons, const Messages& words) const {
    // N_Null_01 of MiiTouch_MiiProfile_00, game coordinates as on the sheet. FoodListIn fades the
    // white frame of the relations out (W_RankingBg_00, 255 to 0): this picture covers it with the
    // card's own paper, printed as in Sheet() so that the two meet without a seam.
    Canvas c{*this, TastesWidth, TastesHeight};
    const auto X = [](float gx) { return gx + 946 - TastesLeft; };
    const auto Y = [](float gy) { return 516 - gy - TastesTop; };
    c.Paint(0, 0, TastesWidth, TastesHeight, [&](float x, float y, Colour& out) {
        out = Mix(PaperDark, PaperLight, c.Pattern(x + TastesLeft - 946, y + TastesTop - 516, 1.5f, 0, 0.1f));
        return 1.f;
    });
    c.Text(X(-887), Y(86 - 5), GameWord(words, "MiiTouch_MiiProfile_00/T_Like_00", Say(lang_, Word::Liked)), {0.65f, LikeInk}, 0, BesideSwitch);
    for (std::size_t i = 0; i < facts.liked.size(); ++i)
        Food(c, X(-620), Y(28 - 5 - 64 * float(i)), facts.liked[i], icons, words);
    c.Text(X(-887), Y(-175 - 5), GameWord(words, "MiiTouch_MiiProfile_00/T_Dislike_00", Say(lang_, Word::Disliked)),
           {0.65f, DislikeInk}, 0, SheetTitle);
    for (std::size_t i = 0; i < facts.disliked.size(); ++i)
        Food(c, X(-620), Y(-232 - 5 - 64 * float(i)), facts.disliked[i], icons, words);
    SwitchButton(c, SwitchX - TastesLeft, SwitchY - TastesTop, words);
    return c.Finish();
}

// X and Y turn the game's coordinates (centre of its screen, y up) into those of the sheet.
constexpr float SheetX(float gx) { return gx + 946; }
constexpr float SheetY(float gy) { return 516 - gy; }

// The paper, `CardHeight` pixels of it, then the personality, the name, the happiness and the stomach;
// not `own` [SEEN]: the paper and the name alone, the game showing the rest.
void GameArt::SheetTop(Canvas& c, const Resident& r, const Messages& words, const SheetFacts& facts, float CardHeight, bool own) const {
    const auto X = SheetX;
    const auto Y = SheetY;
    const auto box = [&](const Mask& m, float gx, float gy, float w, float h, const Colour& colour) {
        c.Box(m, X(gx) - w / 2, Y(gy) - h / 2, w, h, colour);
    };
    const Type* type = r.personality ? &Types[*r.personality] : nullptr;

    // Paper, then the wavy header in the colour of the personality, both with the printed shapes.
    const auto printed = [&](const Colour& dark, const Colour& light, auto mask) {
        return [&c, &X, &Y, dark, light, mask](float x, float y, Colour& out) {
            const float cover = mask(x, y);
            if (cover > 0)
                out = Mix(dark, light, c.Pattern(x - X(0), y - Y(0), 1.5f, 0, 0.1f));
            return cover;
        };
    };
    const float left = X(-650) - 284.5f, top = Y(35) - 472; // the top of the game's card
    c.Box(card_corner_, X(-654) - 286, Y(30) - 472, 572, CardHeight, Shadow);
    c.Paint(left, top, 569, CardHeight, printed(PaperDark, PaperLight, [&](float x, float y) {
                return Canvas::Window(card_corner_, x - left, y - top, 569, CardHeight);
            }));
    const float wave_x = X(-650) - 285, wave_y = Y(451) - 58;
    c.Paint(wave_x, wave_y, 570, 116,
            printed(type ? type->dark : Raw(255, 201, 121), type ? type->light : Raw(255, 191, 92),
                    [&](float x, float y) { return card_wave_.At(x - wave_x, y - wave_y); }));

    if (type && own) {
        const Group& group = Groups[*r.personality / 4];
        const auto family = Gendered(lang_, words, std::string("Character/Category4_") + group.label, r.feminine, "");
        const auto kind = Gendered(lang_, words, std::string("Character/Type16_") + type->label, r.feminine, "");
        // Long words ("Perfektionistisch") shrink: the pill stays inside the card, as far from its right as from its left.
        const float px = X(-907), py = Y(490) - 25, room = 569 - 2 * (px - left) - 71;
        const float size = 0.6f * std::min(1.f, room / (c.Width(family, 0.6f * 48) + c.Width(kind, 0.6f * 48)));
        const float fw = c.Width(family, size * 48), kw = c.Width(kind, size * 48);
        if (!kind.empty() && !family.empty()) {
            c.Box(pill_, px, py, fw + kw + 71, 50, type->light);
            c.Box(pill_, px, py, fw + 38, 50, group.pill);
            c.Text(px + 18, Y(493), family, {size, White});
            c.Text(px + fw + 50, Y(493), kind, {size, White, {}, true});
        }
    }
    c.Text(X(-664), own ? Y(439) : 64, r.name, {0.8f, Ink, White}, 1, 440);
    if (!own)
        return;

    // Happiness.
    box(corner_, -713, 340, 382, 88, White);
    const auto happiness = GameWord(words, "MiiTouch_MiiProfile_00/SatisfactionGauge", Say(lang_, Word::Happiness));
    c.Text(X(-886), Y(362), happiness, {0.65f, Ink}, 0, 347);
    if (r.satisfaction_level)
        c.Text(X(-539), Y(362), LevelText(lang_, words, *r.satisfaction_level), {0.7f, Ink}, 2);
    else { // a dash where the word has no room beside the title
        const std::string word = Say(lang_, Word::Unavailable);
        const bool fits = c.Width(happiness, 0.65f * 48) + 10 + c.Width(word, 0.55f * 48) <= 347;
        c.Text(X(-539), Y(362), fits ? word : "-", {0.55f, Grey}, 2);
    }
    if (r.satisfaction_meter) {
        const float gx = X(-713) - 178, gy = Y(323) - 14;
        const float end = 356 * std::clamp(float(*r.satisfaction_meter) / 100, 0.f, 1.f);
        c.Paint(gx, gy, 356, 28, [&](float x, float y, Colour& out) {
            out = Raw(209, 209, 209);
            return gauge_base_.At(x - gx, y - gy);
        });
        c.Paint(gx, gy, end, 28, [&](float x, float y, Colour& out) {
            out = Raw(0, 184, 61);
            return gauge_.At(x - gx, y - gy) * std::clamp(end - (x - gx) + 0.5f, 0.f, 1.f);
        });
    }

    // The stomach, right of the happiness (L_GaugeStomach_00); nothing when the save has no value.
    if (facts.fullness)
        Stomach(c, X(-443), Y(342), *facts.fullness);
}

// Under the top of a sheet opened by hand, as on the game's card: the favourites and the frame of the ties.
void GameArt::SheetOwn(Canvas& c, const Resident& r, const Messages& words, const SheetFacts& facts, const IconSource& icons) const {
    const auto X = SheetX;
    const auto Y = SheetY;
    const auto box = [&](const Mask& m, float gx, float gy, float w, float h, const Colour& colour) {
        c.Box(m, X(gx) - w / 2, Y(gy) - h / 2, w, h, colour);
    };
    // Méga / Super préféré: always on the game's sheet, above its relations.
    c.Text(X(-887), Y(274), GameWord(words, "MiiTouch_MiiProfile_00/T_LikeFood_00", Say(lang_, Word::MostLiked)),
           {0.65f, LikeFoodInk}, 0, SheetTitle);
    Food(c, X(-620), Y(216), facts.favourite[0], icons, words);
    Food(c, X(-620), Y(152), facts.favourite[1], icons, words);

    // Relations: the cards themselves are separate pictures, in a scrolling list, and the title (TiesTitle) goes with them. Tastes() takes the
    // place of this frame when the button swaps them.
    box(ranking_, -650, 108 - 247.5f, 550, 535 - 40, White);
    if (!r.bonds || r.bonds->empty())
        c.Text(X(-650), Y(-100), Say(lang_, r.bonds ? Word::NoneYet : Word::NoneReadable), {0.6f, Grey}, 1);
    SwitchButton(c, SwitchX, SwitchY, words);
}

Picture GameArt::TiesTitle() const {
    Canvas c{*this, TiesTitleWidth, TiesTitleHeight}; // at (331, 423) of the canvas, the sheet at (300, 8)
    c.Text(SheetX(-887) - 31, TiesTitleHeight / 2.f, Say(lang_, Word::Relations), {0.65f, Ink}, 0, BesideSwitch);
    return c.Finish();
}

// [SEEN] The left of a sheet opened by the game: the home, then the ties its card has no room for. The map and the
// cards are other pictures (manifest.json).
void GameArt::SheetVisit(Canvas& c, const Resident& r, Visit visit) const {
    constexpr float Left = 21, Wide = 550, Top = 132, Bottom = 903, Word1 = 59, Ties = 553;
    c.Box(ranking_, Left, Top, Wide, (visit == Visit::Bonds ? Ties - 12 : Bottom) - Top, White);
    c.Text(Word1, Top + 33, Say(lang_, Word::House), {0.65f, Ink});
    if (!r.house)
        c.Text(Left + Wide / 2, Top + 220, Say(lang_, Word::Unavailable), {0.6f, Grey}, 1);
    if (visit == Visit::Bonds) {
        c.Box(ranking_, Left, Ties, Wide, Bottom - Ties, White);
        c.Text(Word1, Ties + 33, Say(lang_, Word::Relations), {0.65f, Ink});
    }
}

Picture GameArt::Sheet(const Resident& r, const Picture* portrait, bool can_see, const Messages& words,
                       const SheetFacts& facts, const IconSource& icons, Visit visit) const {
    // This picture starts at (300, 8) of the canvas. The card keeps the width it has in the game, but
    // is 40 px shorter (its list of relations scrolls), so that it ends above the tabs at y = 948.
    Canvas c{*this, SheetWidth, SheetHeight};
    const bool own = visit == Visit::None;
    SheetTop(c, r, words, facts, 944 - 40, own);
    if (own)
        SheetOwn(c, r, words, facts, icons);
    else
        SheetVisit(c, r, visit);

    // Right column (ours): the face, on the light shape it has in the game's list; facts; what the
    // resident wears; the house.
    constexpr float Disc = 196, FaceX = 756, FaceY = 110, Shrink = Disc / 236; // 236: the list's disc
    if (portrait) {
        c.Portrait(*portrait, FaceX, FaceY, Disc, 118.5f, 118.5f, 236);
    } else {
        c.Paint(FaceX - Disc / 2, FaceY - Disc / 2, Disc, Disc, [&](float x, float y, Colour& out) {
            out = PortraitBack;
            return std::clamp(Disc / 2 + 0.5f - std::hypot(x - FaceX, y - FaceY), 0.f, 1.f);
        });
        const float sx = FaceX - 42 * Shrink, sy = FaceY - 88 * Shrink, k = 1.2f * Shrink; // 1.2 times its size
        c.Paint(sx, sy, 70 * k, 100 * k, [&](float x, float y, Colour& out) {
            out = Colour{Ink.r, Ink.g, Ink.b, 40.f / 255};
            return silhouette_.At((x - sx) / k, (y - sy) / k);
        });
        if (can_see) {
            c.Text(FaceX, FaceY + 43, Say(lang_, Word::SeeListFirst), {0.38f, Ink}, 1, Disc - 16);
            c.Text(FaceX, FaceY + 63, Say(lang_, Word::SeeListSecond), {0.38f, Ink}, 1, Disc - 16);
        }
    }
    const auto card = [&](float top, float height) {
        c.Box(card_corner_, 597, top + 6, 319, height, Shadow);
        c.Box(card_corner_, 597, top, 319, height, White);
    };

    // Facts: birthday, age (ours, the game does not show it) and mood.
    struct Fact {
        std::string label;
        std::optional<std::string> value; // nullopt: the save cannot tell
        Colour back, ink;
    };
    std::vector<Fact> rows;
    rows.push_back({Say(lang_, Word::Birthday),
                    r.birthday && r.birthday->month >= 1 && r.birthday->month <= 12
                        ? std::optional{BirthDate(lang_, r.birthday->day, r.birthday->month)}
                        : std::nullopt,
                    DateBack, DateInk});
    rows.push_back({Say(lang_, Word::Age),
                    facts.age ? std::optional{Age(lang_, *facts.age)} : std::nullopt,
                    FactBack, Ink});
    rows.push_back({Say(lang_, Word::Mood),
                    r.feeling ? std::optional<std::string>{Say(lang_, After(Word::MoodNone, std::size_t(*r.feeling)))} : std::nullopt,
                    FactBack, Ink});
    constexpr float FactsTop = 216, FactsHeight = 220, RowHeight = 46, RowGap = 6;
    card(FactsTop, FactsHeight);
    // A label and a value that do not fit side by side, 14 px between them (ours), take a line each: neither
    // is squeezed ("Anniversaire", "22 septembre").
    constexpr float FactRoom = 892 - 621, FactGap = 14, TwoLines = 72;
    struct Line {
        std::string value;
        float height;
    };
    std::vector<Line> lines;
    float high = -RowGap;
    for (const auto& row : rows) {
        std::string value = row.value.value_or("-"); // the sheet says "-" for what the save cannot tell
        const bool one = c.Width(row.label, 0.5f * 48) + FactGap + c.Width(value, 0.5f * 48) <= FactRoom;
        lines.push_back({std::move(value), one ? RowHeight : TwoLines});
        high += lines.back().height + RowGap;
    }
    const float fit = std::min(1.f, (FactsHeight - 2 * RowGap) / high); // three rows of two lines: closer
    float row_y = FactsTop + (FactsHeight - high * fit) / 2;
    for (std::size_t i = 0; i < rows.size(); ++i) {
        const auto& row = rows[i];
        const float height = lines[i].height * fit, middle = row_y + height / 2, half = lines[i].height > RowHeight ? 15 * fit : 0;
        c.Box(corner_, 607, row_y, 299, height, row.back);
        c.Text(621, middle - half, row.label, {0.5f, row.ink}, 0, FactRoom);
        c.Text(892, middle + half, lines[i].value, {0.5f, row.ink}, 2, FactRoom);
        row_y += height + RowGap * fit;
    }

    // The outfit: the icons of the pieces worn, nothing else (their names: a tap, module.cpp).
    // Unavailable: an empty square and the word; worn nothing: the card alone.
    const auto outfit_height = float(own ? OutfitHeight : OutfitLargeHeight);
    card(OutfitTop, outfit_height);
    if (!facts.outfit) {
        constexpr float Side = OutfitIconMaxSide;
        const float BoxTop = OutfitTop + (outfit_height - Side) / 2;
        c.Box(corner_, OutfitLeft, BoxTop, Side, Side, FactBack);
        c.Text(OutfitLeft + Side + 12, BoxTop + Side / 2, Say(lang_, Word::Unavailable), {0.5f, Grey}, 0, 190);
    } else {
        const auto n = std::min(facts.outfit->size(), OutfitIconMax);
        for (std::size_t i = 0; i < n; ++i) {
            const auto at = OutfitIconRect(n, i, !own);
            c.Box(corner_, float(at.x), float(at.y), float(at.side), float(at.side), FactBack);
            const auto& piece = (*facts.outfit)[i];
            if (const auto icon = piece.icon.empty() || !icons ? nullptr : icons(piece.icon, at.side))
                c.Lay(*icon, at.x, at.y);
        }
    }

    if (!own)
        return c.Finish();
    // The house: the map itself is another picture (manifest.json, sel.map).
    card(580, 216);
    c.Text(617, 604, Say(lang_, Word::House), {0.6f, Ink}, 0, 280);
    if (!r.house)
        c.Text(756, 704, Say(lang_, Word::Unavailable), {0.6f, Grey}, 1);
    return c.Finish();
}

// B2: the game's balloon of the relations' cards (MiiTouch_RelationRanking_00, RankTextBase_L/R,
// 68 px high), stretched to the width of the outfit's zone; the name in the middle. Ours: this use
// of it, the width, the place of the word and its 24 px margins.
Picture GameArt::MiiCard(const Resident& r, const Messages& words, const SheetFacts& facts) const {
    Canvas c{*this, MiiCardWidth, MiiCardHeight};
    SheetTop(c, r, words, facts, MiiCardHeight - 23, true);
    return c.Finish();
}

Picture GameArt::PieceBubble(const std::optional<std::string>& name) const {
    constexpr float W = PieceBubbleWidth, H = 68, Top = (PieceBubbleHeight - H) / 2;
    Canvas c{*this, PieceBubbleWidth, PieceBubbleHeight};
    const float left = float(bubble_left_.width), right = W - float(bubble_right_.width);
    c.Paint(0, Top, W, H, [&](float x, float y, Colour&) {
        return x >= right && x >= left ? bubble_right_.At(x - right, y - Top)
                                       : bubble_left_.At(std::min(x, left), y - Top);
    });
    if (name)
        c.Text(W / 2, Top + H / 2, *name, {0.6f, Ink}, 1, W - 48);
    else
        c.Text(W / 2, Top + H / 2, Say(lang_, Word::NameUnavailable), {0.6f, Grey}, 1, W - 48);
    return c.Finish();
}

namespace {
// The game's word for a secret love: "Amour secret", "Femme qui l'aime" (`feminine`: the one who loves), "Amour
// mutuel"; empty without one.
std::string LoveWord(Lang lang, const Messages& words, Love love, bool feminine) {
    switch (love) {
    case Love::Loves: return GameWord(words, "RelationState/OneSideLove", "");
    case Love::Loved: return Gendered(lang, words, "RelationState/BeOneSideLoved", feminine, "");
    case Love::Mutual: return GameWord(words, "RelationState/BothOneSideLoved", "");
    case Love::None: break;
    }
    return {};
}
// How strongly, in the game's words (ReplaceMsg/RelationMeterRank): a hope for the one who loves in secret, else
// what goes with the tie. Empty before they have met.
std::string FeelingWord(const Messages& words, const Bond& b) {
    if (b.social == Relation::Other || !b.meter)
        return {};
    const auto love = LoveOf(b);
    const bool hope = love == Love::Loves || love == Love::Mutual;
    const std::string label = std::string("RelationMeterRank/") + (hope ? "OnesideLove" : Looks[std::size_t(b.social)].meter);
    const auto rank = std::to_string(FeelingRank(*b.meter));
    const auto calm = GameWord(words, label + "_" + rank, "");
    return b.fighting.value_or(false) ? GameWord(words, label + "_Fight_" + rank, calm) : calm;
}
} // namespace

Picture GameArt::BondCard(const Bond& b, const Resident* other, const Picture* portrait,
                          const Messages& words) const {
    Canvas c{*this, 530, BondCardHeight};
    // Compared with the game: its sheet names the social tie first, even between a mother and son.
    const bool met = b.social != Relation::Other;
    const BondLook& look = Looks[std::size_t(met ? b.social : b.kin)];
    const bool fight = b.fighting.value_or(false);
    const auto X = [](float gx) { return gx + 265; };
    const auto Y = [](float gy) { return 68 - gy * 0.9f; }; // the game's 75 - gy, in 136 px instead of 150
    // A secret love, as the game's list says it: its badge on both sides, its background for the one who loves.
    const auto love = LoveOf(b);
    const auto secret = Capital(LoveWord(lang_, words, love, other && other->feminine));
    const Colour& back = love == Love::Loves ? LoveColour : love == Love::Mutual ? MutualColour : look.card;
    c.Box(corner_, 0, 0, 530, BondCardHeight, Mix(White, back, 156.f / 255)); // the grey of Gray8_00
    if (portrait) {
        c.Portrait(*portrait, 61, 68, 108, 118.5f, 138, 190);
    } else { // the game's own silhouette, as in its empty cards
        constexpr float sx = 21, sy = BondCardHeight - 100;
        c.Paint(sx, sy, 70, 100, [&](float x, float y, Colour& out) {
            out = Colour{Ink.r, Ink.g, Ink.b, 40.f / 255};
            return silhouette_.At(x - sx, y - sy);
        });
    }
    const float lx = X(54) - 196, ly = Y(25) - 4;
    c.Paint(lx, ly, 392, 8, [&](float x, float y, Colour& out) {
        out = Raw(255, 255, 255, 100);
        return line_.At(std::min({x - lx, 392 - x + lx, float(line_.width)}), y - ly);
    });
    const auto name = [&](const BondLook& l) {
        return Capital(Gendered(lang_, words, std::string("Relation/") + l.word, other && other->feminine, Say(lang_, l.plain)));
    };
    // The badge ends at the card's edge and grows to the left; the name has what it leaves.
    const float badge = fight ? std::clamp(c.Width(Say(lang_, Word::Fight), 0.55f * 48) + 14, 130.f, 210.f) : 0;
    c.Text(X(-142), Y(50), other ? other->name : "?", {0.65f, Ink}, 0, fight ? 380 - badge : 385.f);
    if (!met) { // family who do not know each other yet: the game says nothing of their feelings
        c.Text(X(-144), Y(-20), name(look), {0.65f, look.text, White}, 0, 380);
        return c.Finish();
    }
    const float bx = X(44) - 197, by = Y(-37) - 34, right = 394 - float(bubble_right_.width);
    c.Paint(bx, by, 394, 68, [&](float x, float y, Colour&) {
        const float at = x - bx;
        return at < float(bubble_left_.width) ? bubble_left_.At(at, y - by)
               : at > right                   ? bubble_right_.At(at - right, y - by)
                                              : bubble_left_.At(float(bubble_left_.width), y - by);
    });
    const float wide = secret.empty() ? 0 : std::clamp(c.Width(secret, 0.55f * 48) + 14, 132.f, 240.f);
    c.Text(X(-144), Y(5), name(look), {0.65f, look.text, White}, 0, std::min(230.f, 390 - wide)); // a little off the bubble, which is closer
    if (!secret.empty()) { // W_RelationBg_00, as the badge of a fight; higher than the game's, off the words below
        c.Box(badge_, X(256) - wide, Y(4) - 20, wide, 40, love == Love::Mutual ? MutualColour : LoveColour);
        c.Text(X(256) - wide / 2, Y(4), secret, {0.55f, White}, 1, wide - 14);
    } else if (b.kin != Relation::Other) // ours: the game shows family elsewhere. In what the first word leaves, 14 px apart
        c.Text(X(246), Y(6), name(Looks[std::size_t(b.kin)]), {0.5f, FamilyText, White}, 2,
               std::max(140.f, 390 - 14 - std::min(230.f, c.Width(name(look), 0.65f * 48))));
    c.Text(X(38), Y(-37), FeelingWord(words, b), {0.65f, Ink}, 1, 350);
    if (fight) {
        c.Box(badge_, X(256) - badge, Y(51) - 20, badge, 40, Raw(200, 20, 20));
        c.Text(X(256) - badge / 2, Y(54), Say(lang_, Word::Fight), {0.55f, White}, 1, badge - 14);
    }
    return c.Finish();
}

namespace {
// What a tie is called, as the sheet's cards say it.
std::string TieWord(Lang lang, const Messages& words, Relation tie, bool feminine) {
    const BondLook& l = Looks[std::size_t(tie)];
    return Capital(Gendered(lang, words, std::string("Relation/") + l.word, feminine, Say(lang, l.plain)));
}
// What the web of ties writes under a face: what is felt, the colours say the tie; the tie when the game says no more.
std::string WebWord(Lang lang, const Messages& words, const Bond& b, bool feminine) {
    const auto felt = FeelingWord(words, b);
    return felt.empty() ? TieWord(lang, words, ShownTie(b), feminine) : felt;
}
// What two residents are to each other ("Amis", "Mère et fils"), from what `b` is to the one who has the tie.
std::string PairWord(Lang lang, const Messages& words, const Bond& b, bool mine, bool theirs) {
    const auto tie = ShownTie(b);
    const bool elder = tie == Relation::Parent || tie == Relation::OlderSibling || tie == Relation::GrandParent; // the other one is
    const bool ages = elder || tie == Relation::Child || tie == Relation::YoungerSibling || tie == Relation::GrandChild;
    std::string label = "Relation/Pair_";
    switch (tie) {
    case Relation::Parent: case Relation::Child: label += "ParentAndChild"; break;
    case Relation::OlderSibling: case Relation::YoungerSibling: label += "Sibling"; break;
    case Relation::GrandParent: case Relation::GrandChild: label += "GrandParentAndGrandChild"; break;
    default: label += Looks[std::size_t(tie)].word;
    }
    const auto base = GameWord(words, label, Say(lang, Looks[std::size_t(tie)].plain));
    // "_00" two women, "_01" one of each, "_02" the same, the woman first: in the languages of Gendered only.
    const bool two = lang == Lang::EUfr || lang == Lang::USfr || lang == Lang::EUes || lang == Lang::USes || lang == Lang::EUit ||
                     lang == Lang::EUnl || lang == Lang::EUde;
    if (!two || (!mine && !theirs))
        return Capital(base);
    const bool first = elder ? theirs : mine;
    return Capital(GameWord(words, label + (mine && theirs ? "_00" : ages && first ? "_02" : "_01"), base));
}
// The blue of the game's relation screens (WabeFrameBase of Island_RelationGraph_01), printed.
constexpr Colour RelationDark = Raw(146, 190, 229), RelationLight = Raw(161, 205, 244);
constexpr Colour FightBack = Raw(200, 20, 20); // T_Fight_00, LoveFightBg of the ranking
} // namespace

void GameArt::Face(Canvas& c, float x, float y, float d, const Picture* portrait, std::size_t tie) const {
    // Ours: a ring in the colour of the tie, the shadow of the game's portraits (P_MiiSh_00) as Shadow.
    // Without either for the one that is chosen: FacePicture has drawn them.
    const float ring = std::max(3.f, 0.05f * d), r = d / 2 + ring;
    const auto disc = [&](float cx, float cy, float radius, const Colour& colour) {
        c.Paint(cx - radius, cy - radius, 2 * radius, 2 * radius, [&](float px_, float py_, Colour& out) {
            out = colour;
            return std::clamp(radius + 0.5f - std::hypot(px_ - cx, py_ - cy), 0.f, 1.f);
        });
    };
    if (tie != RingSelected) {
        disc(x, y + ring, r, Shadow);
        disc(x, y, r, tie < Looks.size() ? Looks[tie].card : White);
    }
    if (portrait) {
        c.Portrait(*portrait, x, y, d, 118.5f, 118.5f, 236); // the list's disc, as on the sheet
        return;
    }
    disc(x, y, d / 2, PortraitBack);
    const float shrink = d / 236, sx = x - 42 * shrink, sy = y - 88 * shrink, k = 1.2f * shrink; // as the sheet
    c.Paint(sx, sy, 70 * k, 100 * k, [&](float px_, float py_, Colour& out) {
        out = Colour{Ink.r, Ink.g, Ink.b, 40.f / 255};
        return silhouette_.At((px_ - sx) / k, (py_ - sy) / k);
    });
}

void GameArt::Link(Canvas& c, float x0, float y0, float x1, float y1, const Colour& colour, float scale,
                   bool point0, bool point1) const {
    // RelationMulti_L^t across the link, read in its inner column: red mixes the material's black (0)
    // with the tie's colour, green is the shape; 64 rows, the line's middle at 33.
    const float dx = x1 - x0, dy = y1 - y0, length = std::hypot(dx, dy);
    if (length < 1)
        return;
    const float ux = dx / length, uy = dy / length, half = 13 * scale;
    // A point of the game (RelationMulti_Arrow00^t, 32 texels long, to the right) takes the place of the end of the line.
    const float head = relations_ok_ ? std::min(32 * scale, length / 2) : 0;
    const auto point = [&](float tip_x, float tip_y, float vx, float vy) {
        const float r = 32 * scale + 1, mx = tip_x - vx * head / 2, my = tip_y - vy * head / 2;
        c.Paint(mx - r, my - r, 2 * r, 2 * r, [&](float px_, float py_, Colour& out) {
            const float along = (px_ - tip_x) * vx + (py_ - tip_y) * vy + head, across = (py_ - tip_y) * vx - (px_ - tip_x) * vy;
            const float u = along / scale, v = 33 + across / scale;
            if (along < 0 || u > 31 || v < 1 || v > 62)
                return 0.f;
            out = Mix(Raw(0, 0, 0), colour, link_point_.At(u, v));
            return link_point_.At(u, v, true);
        });
    };
    if (point0)
        point(x0, y0, -ux, -uy);
    if (point1)
        point(x1, y1, ux, uy);
    const float first = point0 ? head : 0, last = point1 ? length - head : length;
    constexpr float Piece = 24; // painted piece by piece: a long slanted link has a large box
    for (float from = first; from < last; from += Piece) {
        const float to = std::min(last, from + Piece);
        const float ax = x0 + ux * from, ay = y0 + uy * from, bx = x0 + ux * to, by = y0 + uy * to;
        c.Paint(std::min(ax, bx) - half, std::min(ay, by) - half, std::fabs(bx - ax) + 2 * half,
                std::fabs(by - ay) + 2 * half, [&](float px_, float py_, Colour& out) {
                const float along = (px_ - x0) * ux + (py_ - y0) * uy, across = (py_ - y0) * ux - (px_ - x0) * uy;
                if (along < from || along >= to || std::fabs(across) > half)
                    return 0.f;
                if (!relations_ok_) { // its bright middle only, 12 rows
                    out = colour;
                    return std::clamp(6 * scale + 0.5f - std::fabs(across), 0.f, 1.f);
                }
                const float row = 33 + across / scale;
                out = Mix(Raw(0, 0, 0), colour, link_.At(31.5f, row));
                return link_.At(31.5f, row, true);
            });
    }
}

void GameArt::Cloud(Canvas& c, float x, float y, float height, const Messages& words) const {
    const auto text = Capital(LoveWord(lang_, words, Love::Loves, false));
    if (text.empty())
        return;
    const float size = 0.0122f * height, wide = std::min(c.Width(text, size * 48) + 1.25f * height, float(RelationFaceSide) - 4), x0 = x - wide / 2;
    if (!relations_ok_) {
        c.Box(badge_, x0, y, wide, height, LoveColour);
    } else {
        // W_LoveBase_00, 384 x 288, its body on the rows 50 to 236, as wide as the words take; the tail is not stretched.
        const float k = height / 186, top = y - 50 * k;
        c.Paint(x0, y - 2, wide, 230 * k + 4, [&](float px_, float py_, Colour& out) {
            out = LoveColour;
            const float u = (px_ - x0) / wide * 384, v = (py_ - top) / k;
            const float body = u < 128 ? cloud_[0].At(u, v) : u < 256 ? cloud_[1].At(u - 128, v) : cloud_[3].At(u - 256, v);
            const float w = (px_ - x) / k + 40;
            return std::max(body, w >= 0 && w <= 79 && v <= 286 ? cloud_[2].At(w, v) : 0.f);
        });
    }
    c.Text(x, y + height / 2, text, {size, LoveArrowInk}, 1, wide - 0.6f * height);
}

void GameArt::Arrow(Canvas& c, float x, float y, float wide, float k, bool left, const Colour& colour) const {
    if (!relations_ok_) {
        c.Box(corner_, x, y + 32 * k, wide, 84 * k, colour);
        return;
    }
    // RelationArrow_00, 488 x 148: red mixes the tie's colour with the white of the edge, green is the shape.
    constexpr float Tail = 60, Head = 138;
    const float length = wide / k;
    c.Paint(x, y, wide, 148 * k, [&](float px_, float py_, Colour& out) {
        const float at = (left ? x + wide - px_ : px_ - x) / k, v = (py_ - y) / k;
        const float u = at < Tail ? at : at > length - Head ? 488 - (length - at) : Tail + (at - Tail) / (length - Tail - Head) * (488 - Tail - Head);
        out = Mix(colour, White, arrow_.At(u, v));
        return arrow_.At(u, v, true);
    });
}

void GameArt::Badge(Canvas& c, float x, float y, float k) const {
    const float wide = std::clamp(c.Width(Say(lang_, Word::Fight), 0.5f * 48) + 12, 130.f, 190.f); // as much on both sides
    c.Box(badge_, x + (65 - wide / 2) * k, y, wide * k, 40 * k, FightBack);
    c.Text(x + 65 * k, y + 20 * k, Say(lang_, Word::Fight), {0.5f * k, White}, 1, (wide - 12) * k);
}

// [SEEN] Balloon_Icon_00, TypeColor and Loop, in the order of the layout: the dots' shadows, the bubble's, the dots
// (P_S_0n), the bubble (P_BalloonLoop_00, 128 units), then the scribble (P_Trouble_00, 70 units, 4 to the right of its
// middle), black, which does not breathe with the bubble. Shape and colour go with the kind; Unknown is the layout's
// own white one.
std::optional<Picture> GameArt::Marker(MarkerKind kind, int drawing, int side) const {
    if (!thoughts_ok_ || drawing < 0 || drawing >= thoughts::Drawings || side < 8 || side > 256)
        return std::nullopt;
    struct Look {
        std::size_t shape;
        Colour colour;
    };
    static constexpr Look Thoughts[]{{0, White},
                                     {0, Raw(255, 255, 0)},
                                     {1, Raw(255, 55, 0)},
                                     {2, Raw(0, 101, 255)},
                                     {3, Raw(255, 123, 123)},
                                     {4, Raw(119, 0, 10)}};
    const Look& look = Thoughts[std::size_t(kind)];
    Canvas c{*this, side, side};
    const float k = float(side) * MarkBlob / 128, middle = float(side) / 2;
    // Every texel counts: the textures are far larger than what is drawn.
    const auto lay = [&](const Mask& m, float x, float y, float units, const Colour& colour) {
        const float size = units * k, left = middle + x * k - size / 2, top = middle + y * k - size / 2;
        const float step = float(m.width) / size;
        const int n = std::clamp(int(std::ceil(step)), 1, 16);
        c.Paint(left, top, size, size, [&](float px, float py, Colour& out) {
            out = colour;
            float sum = 0;
            for (int j = 0; j < n; ++j)
                for (int i = 0; i < n; ++i) {
                    const float u = px - left + (float(i) + 0.5f) / float(n) - 0.5f;
                    const float v = py - top + (float(j) + 0.5f) / float(n) - 0.5f;
                    if (u >= 0 && v >= 0 && u < size && v < size)
                        sum += m.At(u * step, v * step);
                }
            return sum / float(n * n);
        });
    };
    const int frame = drawing * thoughts::DrawingFrames;
    const float breath = float(motion::At(thoughts::Breath, frame)) / 1000;
    const std::array dots{thoughts::DotAt(0, frame), thoughts::DotAt(1, frame)};
    const auto dot = [&](const thoughts::Dot& d, float x, float y, const Colour& colour) {
        if (d.size * k >= 1)
            lay(thought_dot_, d.x + x, y - d.y, d.size, colour);
    };
    for (const auto& d : dots)
        dot(d, 1, 4, Raw(0, 0, 0, 100));
    lay(thought_[look.shape], 1, 2, 128 * (breath + 0.04f), Raw(0, 0, 0, 80));
    for (const auto& d : dots)
        dot(d, 0, 0, look.colour);
    lay(thought_[look.shape], 0, 0, 128 * breath, look.colour);
    lay(scribble_[std::size_t(drawing % thoughts::Scribbles)], 4, 0, 70, Raw(0, 0, 0));
    return c.Finish();
}

Picture GameArt::FacePicture(const Picture* portrait, std::size_t ring, float diameter, std::optional<float> badge,
                             std::optional<float> cloud, const Messages* words) const {
    Canvas c{*this, RelationFaceSide, RelationFaceSide};
    constexpr float Middle = RelationFaceSide / 2.f;
    if (ring == RingSelected) { // ours: the orange of the tab that is chosen, then white
        const auto disc = [&](float radius, const Colour& colour) {
            c.Paint(Middle - radius, Middle - radius, 2 * radius, 2 * radius, [&](float x, float y, Colour& out) {
                out = colour;
                return std::clamp(radius + 0.5f - std::hypot(x - Middle, y - Middle), 0.f, 1.f);
            });
        };
        disc(diameter / 2 + SelectedRing, Raw(255, 55, 0));
        disc(diameter / 2 + 3.5f, White);
    }
    Face(c, Middle, Middle, diameter, portrait, ring);
    if (cloud && words)
        Cloud(c, Middle, Middle + *cloud, RelationCloudOf({0, 0, diameter}).height, *words);
    if (badge)
        Badge(c, Middle - 65 * RelationBadgeOf({0, 0, diameter}).scale, Middle + *badge, RelationBadgeOf({0, 0, diameter}).scale);
    return c.Finish();
}

// The card of the island's map, the field in the blue of the game's relation screens.
Picture GameArt::RelationsField() const {
    Canvas c{*this, RelationsWidth, RelationsHeight};
    c.Box(card_corner_, 4, 10, RelationsWidth - 8, RelationsHeight - 34, Shadow);
    c.Box(card_corner_, 4, 4, RelationsWidth - 8, RelationsHeight - 34, White);
    c.Paint(FieldX, FieldY, FieldWidth, FieldHeight, [&](float x, float y, Colour& out) {
        out = Mix(RelationDark, RelationLight, c.Pattern(x - FieldX, y - FieldY, 1.5f, 0, 0.1f));
        return Canvas::Window(corner_, x - FieldX, y - FieldY, FieldWidth, FieldHeight);
    });
    return c.Finish();
}

Picture GameArt::Relations(const Island& island, std::size_t centre, const std::vector<const Picture*>& faces,
                           const Messages& words) const {
    Canvas c{*this, RelationsWidth, RelationsHeight};
    if (!island.residents || centre >= island.residents->size())
        return c.Finish();
    const auto& residents = *island.residents;
    const Resident& me = residents[centre];
    const auto face_of = [&](std::size_t i) { return i < faces.size() ? faces[i] : nullptr; };
    std::vector<const Bond*> ties;
    std::vector<std::size_t> who;
    for (const auto k : ShownBonds(island, me)) {
        ties.push_back(&(*me.bonds)[k]);
        who.push_back(std::size_t(std::ranges::find(residents, ties.back()->slot, &Resident::slot) - residents.begin()));
    }
    const auto layout = LayOutRelations(ties.size());
    const auto& mid = layout.middle;
    // Links as wide as the game's for the largest faces, thinner with smaller ones.
    const float k = layout.around.empty() ? 1 : std::clamp(layout.around.front().diameter / 144, 0.35f, 1.f);

    const auto word_room = [](const RelationNode& n) { // of the line under a name, inside the field
        return std::min(1.6f * n.diameter, 2 * std::min(n.x - FieldX, FieldX + FieldWidth - n.x) - 12);
    };

    // Links first, under the faces, as in Island_RelationGraphMulti_00.
    for (std::size_t i = 0; i < ties.size(); ++i) {
        const float d = layout.around[i].diameter, s = RelationNameScale(d) * 48;
        const float name_wide = std::min(c.Width(residents[who[i]].name, s), RelationNameWidth(d));
        const float word_wide = std::min(c.Width(WebWord(lang_, words, *ties[i], residents[who[i]].feminine), 0.9f * s), word_room(layout.around[i]));
        auto [x, y] = RelationLinkEnd(layout, i, name_wide / 2 + 6, word_wide / 2 + 6); // and their outline
        // Never through the name under the middle. A secret love as Island_RelationGraphMulti_00: pink, a point at the one
        // who is loved, clear of the face.
        const auto love = LoveOf(*ties[i]);
        const bool out = love == Love::Loves || love == Love::Mutual, in = love == Love::Loved || love == Love::Mutual;
        const auto &n = layout.around[i];
        const float dx = n.x - mid.x, dy = n.y - mid.y, full = std::max(std::hypot(dx, dy), 1.f), ux = dx / full, uy = dy / full;
        const float mine = std::min(c.Width(me.name, 48 * RelationNameScale(mid.diameter)), RelationNameWidth(mid.diameter)) / 2 + 6;
        float from = RelationLinkStart(layout, i, mine), to = std::hypot(x - mid.x, y - mid.y);
        if (out)
            to = std::min(to, full - d / 2 - std::max(3.f, 0.05f * d) - 4);
        if (in)
            from = std::max(from, mid.diameter / 2 + std::max(3.f, 0.05f * mid.diameter) + 4);
        if (from < to)
            Link(c, mid.x + ux * from, mid.y + uy * from, mid.x + ux * to, mid.y + uy * to,
                 love == Love::None ? Looks[std::size_t(ShownTie(*ties[i]))].card : LoveColour, k, in, out);
    }
    const auto name = [&](const RelationNode& n, const std::string& text) {
        c.Text(n.x, n.y + n.diameter / 2 + 6 + 0.6f * 48 * RelationNameScale(n.diameter), text,
               {RelationNameScale(n.diameter), Ink, White}, 1, RelationNameWidth(n.diameter));
    };
    for (std::size_t i = 0; i < ties.size(); ++i) {
        const auto& n = layout.around[i];
        Face(c, n.x, n.y, n.diameter, face_of(who[i]), std::size_t(ShownTie(*ties[i])));
        name(n, residents[who[i]].name);
        const auto love = LoveOf(*ties[i]);
        const bool cloud = layout.words_below && (love == Love::Loved || love == Love::Mutual);
        if (cloud)
            Cloud(c, n.x, RelationCloudOf(n).y, RelationCloudOf(n).height, words);
        if (ties[i]->fighting.value_or(false)) { // the ranking's badge, at the top of the face
            const auto badge = RelationBadgeOf(n, cloud);
            Badge(c, badge.x, badge.y, badge.scale);
        }
    }
    Face(c, mid.x, mid.y, mid.diameter, face_of(centre), SIZE_MAX);
    if (layout.words_below && std::ranges::any_of(ties, [](const Bond* b) { return LoveOf(*b) == Love::Loves || LoveOf(*b) == Love::Mutual; })) {
        const auto cloud = RelationCloudOf(mid);
        Cloud(c, mid.x, cloud.y, cloud.height, words);
    }
    name(mid, me.name);
    if (ties.empty()) {
        c.Text(mid.x, mid.y + mid.diameter / 2 + 90, Say(lang_, me.bonds ? Word::NoTieYet : Word::TiesUnavailable),
               {0.6f, Grey}, 1);
        return c.Finish();
    }
    // Words: under the names while there is room (the game writes them on its links, which are longer
    // than ours); else RelationKey.
    for (std::size_t i = 0; layout.words_below && i < ties.size(); ++i) {
        const auto& n = layout.around[i];
        const auto& l = Looks[std::size_t(ShownTie(*ties[i]))];
        const bool secret = LoveOf(*ties[i]) == Love::Loves || LoveOf(*ties[i]) == Love::Mutual;
        const float s = RelationNameScale(n.diameter);
        c.Text(n.x, n.y + n.diameter / 2 + 6 + 1.78f * 48 * s, WebWord(lang_, words, *ties[i], residents[who[i]].feminine),
               {0.9f * s, secret ? LoveLabel : l.label, secret ? LoveColour : l.card}, 1, word_room(n));
    }
    return c.Finish();
}

Picture GameArt::RelationKey(const Island& island, std::size_t centre, const Messages& words) const {
    Canvas c{*this, RelationKeyWidth, RelationKeyHeight};
    if (!island.residents || centre >= island.residents->size())
        return c.Finish();
    const Resident& me = (*island.residents)[centre];
    std::vector<Relation> seen;
    for (const auto k : ShownBonds(island, me))
        if (const auto tie = ShownTie((*me.bonds)[k]); std::ranges::find(seen, tie) == seen.end())
            seen.push_back(tie);
    std::ranges::sort(seen);
    struct Entry {
        std::string text;
        Colour ink, colour;
    };
    std::vector<Entry> entries;
    for (const auto tie : seen)
        entries.push_back({TieWord(lang_, words, tie, false), Looks[std::size_t(tie)].label, Looks[std::size_t(tie)].card});
    for (const auto k : ShownBonds(island, me)) // one word for the pink links, whichever way their points go
        if (LoveOf((*me.bonds)[k]) != Love::None) {
            if (auto secret = Capital(LoveWord(lang_, words, Love::Loves, false)); !secret.empty())
                entries.push_back({std::move(secret), LoveLabel, LoveColour});
            break;
        }
    float total = 0;
    for (const auto& e : entries)
        total += c.Width(e.text, 0.5f * 48) + 30;
    const float squeeze = std::min(1.f, (RelationKeyWidth - 20) / std::max(total, 1.f));
    float x = RelationKeyWidth / 2.f - total * squeeze / 2;
    for (const auto& e : entries) {
        const float w = (c.Width(e.text, 0.5f * 48) + 30) * squeeze;
        c.Text(x + w / 2, RelationKeyHeight / 2.f, e.text, {0.5f * squeeze, e.ink, e.colour}, 1, w - 8);
        x += w;
    }
    return c.Finish();
}

Picture GameArt::RelationPair(const Resident& a, const Resident& b, const Picture* face_a, const Picture* face_b,
                              const Messages& words) const {
    // After Island_RelationGraph_01: the two faces, what they are to each other, and one arrow each way, in the colour
    // of that way's tie with its feeling inside; over the one in love, the cloud. Ours: the card, in the paper of the
    // sheet's lines, and the place of each thing.
    Canvas c{*this, PairWidth, PairHeight};
    const Bond* there = TieTo(a, b.slot);
    const Bond* back = TieTo(b, a.slot);
    const Bond* any = there ? there : back;
    const BondLook& kind = Looks[std::size_t(any ? ShownTie(*any) : Relation::Other)];
    constexpr float Top = PairCloud, Body = PairHeight - PairCloud - 6;
    c.Box(card_corner_, 0, Top + 6, PairWidth, Body, Shadow);
    c.Box(card_corner_, 0, Top, PairWidth, Body, White);
    c.Box(corner_, 8, Top + 8, PairWidth - 16, Body - 16, Mix(White, kind.card, 110.f / 255));
    const auto who = [&](float x, const Resident& r, const Picture* face, const Bond* tie) {
        Face(c, x, PairFaceY, PairFace, face, RingWhite);
        c.Text(x, Top + 131, r.name, {0.46f, Ink, White}, 1, 140);
        if (const auto love = tie ? LoveOf(*tie) : Love::None; love == Love::Loves || love == Love::Mutual)
            Cloud(c, x, 1, 38, words);
    };
    constexpr float K = 0.49f, Left = 158, Wide = PairFaceLeft + PairFaceRight - 2 * Left, Middle = Left + Wide / 2;
    const bool fight = (there && there->fighting.value_or(false)) || (back && back->fighting.value_or(false));
    const auto title = there ? PairWord(lang_, words, *there, a.feminine, b.feminine) : PairWord(lang_, words, back ? *back : Bond{}, b.feminine, a.feminine);
    const float badge = fight ? std::clamp(c.Width(Say(lang_, Word::Fight), 0.46f * 48) + 14, 100.f, 190.f) : 0;
    const float room = Wide - (fight ? badge + 14 : 0), text = std::min(room, c.Width(title, 0.52f * 48));
    const float from = Middle - (text + (fight ? badge + 14 : 0)) / 2;
    c.Text(from + text / 2, Top + 26, title, {0.52f, kind.text, White}, 1, room);
    if (fight) {
        c.Box(badge_, from + text + 14, Top + 10, badge, 32, FightBack);
        c.Text(from + text + 14 + badge / 2, Top + 26, Say(lang_, Word::Fight), {0.46f, White}, 1, badge - 12);
    }
    const auto arrow = [&](float y, const Resident& from_, const Bond* tie, const Resident& to, bool left) {
        const BondLook& l = Looks[std::size_t(tie ? ShownTie(*tie) : Relation::Other)];
        const auto love = tie ? LoveOf(*tie) : Love::None;
        const bool hope = love == Love::Loves || love == Love::Mutual;
        Arrow(c, Left, y, Wide, K, left, hope ? LoveColour : l.card);
        auto said = !from_.bonds ? std::string{Say(lang_, Word::Unavailable)} : tie ? FeelingWord(words, *tie) : std::string{};
        if (said.empty()) // family who have not met: what they are
            said = TieWord(lang_, words, tie ? ShownTie(*tie) : Relation::Other, to.feminine);
        c.Text(Middle + (left ? 22 : -22), y + 74 * K, said, {0.52f, hope ? LoveArrowInk : l.label}, 1, Wide - 110);
    };
    arrow(Top + 64 - 74 * K, a, there, b, false);
    arrow(Top + 116 - 74 * K, b, back, a, true);
    who(PairFaceLeft, a, face_a, there);
    who(PairFaceRight, b, face_b, back);
    return c.Finish();
}

namespace {
constexpr float SmallestRowName = 0.36f; // of the font, as small as the words under it can be read (ours)
}

Picture GameArt::Row(const Resident& r, const Picture* portrait, bool selected, const Messages& words) const {
    // Ours: a wider row than in 0.5, for the finger (the whole column, to x 300, is its tap zone).
    Canvas c{*this, ListRowWidth, ListRowHeight};
    c.Box(corner_, 0, 4, ListRowWidth, ListRowHeight - 4, Shadow);
    c.Box(corner_, 0, 0, ListRowWidth, ListRowHeight - 4, selected ? Raw(255, 225, 101) : White);
    if (portrait)
        c.Portrait(*portrait, 38, 38, 64, 118.5f, 145, 176);
    else if (r.personality) // the colour of the resident's type, as on the sheet
        c.Box(dot_, 20, 20, 36, 36, Types[*r.personality].light);
    // [SEEN] Room on the right for the bubble of one who has something to say: another picture (thoughts.h), which
    // goes when its time is over; the name then stays as it is, until the next save.
    const bool speaks = r.trouble.value_or(0) != 0;
    const float left = portrait ? 80.f : 66.f;
    // A long name shrinks, but stays readable: then its end is cut (ours).
    const float room = (speaks ? 226.f : 264.f) - left;
    c.Text(left, r.satisfaction_level ? 26.f : 38.f, c.Cut(r.name, SmallestRowName, room), {0.6f, Ink}, 0, room);
    if (r.satisfaction_level)
        c.Text(left, 56, LevelText(lang_, words, *r.satisfaction_level), {0.42f, Grey});
    return c.Finish();
}

namespace {
// The money as the game writes it ("106,00 €"). Only where it has been seen writing it: in euros and in French.
// Elsewhere nothing, rather than a number in a unit we would have guessed (docs/LOCALIZATION.md).
std::optional<std::string> MoneyText(Lang lang, const Island& island) {
    if (!island.money_raw || !island.in_euros || lang != Lang::EUfr || island.language != CodeOf(lang))
        return std::nullopt;
    char money[40];
    std::snprintf(money, sizeof money, "%u,%02u \u20ac", *island.money_raw / 100, *island.money_raw % 100);
    return money;
}
} // namespace

Picture GameArt::Heading(const Island& island) const {
    Canvas c{*this, 276, 104};
    if (island.name)
        c.Text(8, 34, *island.name, {0.8f, Ink, White}, 0, 260);
    if (const auto money = MoneyText(lang_, island))
        c.Text(8, 80, *money, {0.55f, Ink, White}, 0, 260);
    return c.Finish();
}

Picture GameArt::IslandTitle(const Island& island, const Messages& words) const {
    // On the white of the map's frame. Sizes and margins: ours.
    Canvas c{*this, TitleWidth, TitleHeight};
    constexpr float Margin = 14, Middle = TitleHeight / 2.f, MoneyRoom = 360;
    float right = TitleWidth - Margin;
    if (const auto money = MoneyText(lang_, island)) {
        c.Text(right, Middle, *money, {0.6f, Ink}, 2, MoneyRoom);
        right -= std::min(c.Width(*money, 0.6f * 48), MoneyRoom) + 40;
    }
    if (island.name)
        c.Text(Margin, Middle, IslandTitleText(words, *island.name), {0.8f, Ink}, 0, right - Margin);
    return c.Finish();
}

Picture GameArt::MapFrame() const {
    // The card of the island's page, around its title and its map.
    Canvas c{*this, MapFrameWidth, MapFrameHeight};
    c.Box(card_corner_, 4, 10, MapFrameWidth - 8, MapFrameHeight - 14, Shadow);
    c.Box(card_corner_, 4, 4, MapFrameWidth - 8, MapFrameHeight - 14, White);
    return c.Finish();
}

Picture GameArt::Tab(std::span<const std::string> labels, std::size_t which, bool chosen, const Picture* icon) const {
    // Button_CategoryText_00 (part 230 x 132) at 0.9, the scale of the rows of categories of
    // Menu_Item_00. N_All_00 and T_Text_00 are each 2 px above their parent's centre.
    constexpr float K = 0.9f, CentreX = TabWidth / 2.f, CentreY = TabHeight / 2.f;
    Canvas c{*this, TabWidth, TabHeight};
    // W_Base_00: 230 x 128, one corner mask of 110 x 128 (the left half), mirrored on the right; its
    // colour is the white of W_Base_00LT at the end of "Select" (2 frames). At rest the game's is that of its own
    // bar: not drawn here, it would cut the pattern of ours.
    const float x0 = CentreX - 115 * K, y0 = CentreY - 2 * K - 64 * K;
    if (chosen) c.Paint(x0, y0, 230 * K, 128 * K, [&](float x, float y, Colour& out) {
        out = Raw(255, 55, 0);
        const float gx = (x - x0) / K, gy = (y - y0) / K;
        return tab_.At(std::min(gx, 230 - gx), gy);
    });
    if (icon) { // [DEBUT]
        c.Lay(*icon, 0, 0);
        return c.Finish();
    }
    // T_Text_00: 200 x 64 at 0.8 of the font; ink, its "black" white, so a white outline.
    float widest = 200 * K;
    for (const auto& label : labels)
        widest = std::max(widest, c.Width(label, 0.8f * K * 48));
    c.Text(CentreX, CentreY - 4 * K, labels[which], {0.8f * K * (200 * K / widest), Ink, White}, 1, 200 * K);
    return c.Finish();
}

Picture GameArt::Button(const std::string& text, std::optional<int> frame, bool back) const {
    // Button_Main_00 at 0.45 of its size, with room for its 1.13 stretch. Curves: "Decide".
    static constexpr std::array<Key, 4> Sx{{{0, 1.05f, 0}, {3, 1, 0}, {6, 1.13f, 0}, {12, 1.05f, 0}}};
    static constexpr std::array<Key, 3> Sy{{{0, 1.05f, 0.0043f}, {5, 1.03f, 0}, {12, 1.05f, 0}}};
    static constexpr std::array<Key, 5> Bend{
        {{-2, 0, 0.02f}, {3, 0.1f, 0}, {6, -0.05f, 0}, {9, 0.01f, 0}, {10, 0, 0}}};
    static constexpr std::array<Key, 6> Ty{
        {{0, 5, 0}, {2, -10, 0}, {6, 11, 0}, {8, 4, 0}, {10, 9, 0}, {12, 4, 0}}};
    constexpr float K = 0.45f;
    Canvas c{*this, 344, 112};
    const float t = float(frame.value_or(0));
    const float sx = frame ? Curve(Sx, t) : 1, sy = frame ? Curve(Sy, t) : 1;
    const float bend = frame ? Curve(Bend, t) * 2 : 0, text_y = frame ? Curve(Ty, t) : 4;
    const auto lay = [&](const Mask& mask, float dy, auto colour) {
        const float hw = 340 * K * sx, hh = 90 * K * sy, x0 = 172 - hw, y0 = 56 + dy * K - hh;
        c.Paint(x0, y0, 2 * hw, 2 * hh, [&](float x, float y, Colour& out) {
            const float u = (x - x0) / (2 * hw);
            const float v = (y - y0) / (2 * hh) +
                            (button_bend_.At(u * float(button_bend_.width), 4) - 0.5f) * bend;
            out = colour(x, y);
            return v < 0 || v > 1 ? 0.f : mask.At(u * float(mask.width), v * float(mask.height));
        });
    };
    lay(button_pressed_, 6, [](float, float) { return Shadow; });
    lay(button_pressed_, 0, [&](float, float) { return frame ? Raw(206, 155, 13) : Raw(200, 200, 200); });
    lay(button_, 0, [&](float x, float y) {
        if (!frame)
            return White;
        constexpr float Angle = 15 * std::numbers::pi_v<float> / 180;
        const float gx = (x - 172) / K, gy = (y - 56) / K;
        float u = (std::cos(Angle) * gx + std::sin(Angle) * gy) / float(rough_.width) + 0.5f;
        float v = (-std::sin(Angle) * gx + std::cos(Angle) * gy) / float(rough_.height) + 0.5f;
        u -= std::floor(u);
        v -= std::floor(v);
        return Mix(Raw(255, 197, 22), Raw(255, 225, 101),
                   rough_.At(u * float(rough_.width), v * float(rough_.height)));
    });
    if (!back || !back_ok_) {
        c.Text(172, 56 - text_y * K, text, {0.75f, Ink}, 1, 280);
        return c.Finish();
    }
    // The way back (IconFooterBack^s) before the word: its size and its place are ours.
    constexpr float Side = 60, Gap = 8, Most = 210;
    const float left = 172 - (std::min(c.Width(text, 0.75f * 48), Most) + Side + Gap) / 2, top = 58 - text_y * K - Side / 2;
    c.Paint(left, top, Side, Side, [&](float x, float y, Colour& out) {
        out = Ink;
        return back_.At((x - left) / Side * float(back_.width), (y - top) / Side * float(back_.height));
    });
    c.Text(left + Side + Gap, 56 - text_y * K, text, {0.75f, Ink}, 0, Most);
    return c.Finish();
}

Picture GameArt::RoundButton(const Mask& icon, bool chosen) const {
    // Button_CategoryIcon_00 in a row of categories of Menu_Item_00 (N_Food_00, scale 0.9), 120
    // apart: P_Base_00, DropBtn_00 at 0.9 in lin(255,228,155), or P_BaseSelect_00 in lin(255,55,0)
    // once chosen (end of "Decide"); P_Icon_00, 84 x 84, ink.
    constexpr float K = 0.9f, Drop = 128 * 0.9f * K, Icon = 84 * K;
    constexpr float dx = (ShelfIconWidth - Drop) / 2, dy = (ShelfIconHeight - Drop) / 2;
    constexpr float ix = (ShelfIconWidth - Icon) / 2, iy = (ShelfIconHeight - Icon) / 2;
    Canvas c{*this, ShelfIconWidth, ShelfIconHeight};
    c.Paint(dx, dy, Drop, Drop, [&](float x, float y, Colour& out) {
        out = chosen ? Raw(255, 55, 0) : Raw(255, 228, 155);
        return drop_.At((x - dx) / Drop * float(drop_.width), (y - dy) / Drop * float(drop_.height));
    });
    c.Paint(ix, iy, Icon, Icon, [&](float x, float y, Colour& out) {
        out = Ink;
        return icon.At((x - ix) / Icon * float(icon.width), (y - iy) / Icon * float(icon.height));
    });
    return c.Finish();
}

Picture GameArt::MapCorner(int which) {
    constexpr int N = MapCornerSide;
    Picture p{N, N, std::vector<std::uint8_t>(std::size_t(N) * N * 4, 255)};
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            const float dx = float(which & 1 ? x : N - 1 - x) + 0.5f, dy = float(which & 2 ? y : N - 1 - y) + 0.5f; // from its centre
            p.rgba[std::size_t(y * N + x) * 4 + 3] = std::uint8_t(std::lround(255 * std::clamp(std::hypot(dx, dy) - N + 0.5f, 0.f, 1.f)));
        }
    return p;
}

std::optional<Picture> GameArt::BackButton() const {
    return items_ok_ && back_ok_ ? std::optional{RoundButton(back_, false)} : std::nullopt;
}

std::optional<Picture> GameArt::IconButton(const Picture& icon, bool white) const {
    if (!items_ok_ || icon.width > std::uint32_t(ShelfIconWidth) || icon.height > std::uint32_t(ShelfIconHeight))
        return std::nullopt;
    const Mask none{1, 1, {0}, {}};
    auto base = RoundButton(none, false);
    for (std::size_t i = 0; white && i < base.rgba.size(); ++i)
        if (i % 4 != 3)
            base.rgba[i] = 255;
    Canvas c{*this, ShelfIconWidth, ShelfIconHeight};
    c.Lay(base, 0, 0);
    c.Lay(icon, (ShelfIconWidth - int(icon.width)) / 2, (ShelfIconHeight - int(icon.height)) / 2);
    return c.Finish();
}

std::optional<Picture> GameArt::ShelfIcon(std::size_t shelf, bool chosen) const {
    return items_ok_ ? std::optional{RoundButton(shelf_icons_[shelf], chosen)} : std::nullopt;
}

std::optional<Picture> GameArt::LocateButton() const {
    return items_ok_ && bird_view_ok_ ? std::optional{RoundButton(bird_view_, false)} : std::nullopt;
}

std::optional<Picture> GameArt::ItemsPaper(ItemsShelf shelf, const std::string& title, const std::string& message) const {
    if (!items_ok_)
        return std::nullopt;
    // The paper of Menu_Item_00's list (P_Bg_00, and its W_GaugeStomachBg_00 card): lin(255,228,155)
    // printed in lin(255,217,127) through MiiPresentBG_<category>, turned by -10 degrees, one texel a
    // pixel (probable). Category -> paper: frames of Menu_Item_00_TypeCategory. Corners: ProfCardCorner,
    // as the map's frame. Creations, which the game spreads over every category: plain paper (ours).
    static constexpr std::array<int, ItemsShelfCount> PaperOf{0, 1, 1, 2, 3, 3, 4, -1};
    const int paper = PaperOf[std::size_t(shelf)];
    Canvas c{*this, ItemsPaperWidth, ItemsPaperHeight};
    const float w = ItemsPaperWidth - 8, h = ItemsPaperHeight - 14;
    c.Box(card_corner_, 4, 10, w, h, Shadow);
    static const float Cos = std::cos(-std::numbers::pi_v<float> / 18), Sin = std::sin(-std::numbers::pi_v<float> / 18);
    c.Paint(4, 4, w, h, [&](float x, float y, Colour& out) {
        float printed = 0;
        if (paper >= 0) {
            const auto& m = papers_[std::size_t(paper)];
            float u = Cos * x - Sin * y, v = Sin * x + Cos * y;
            u -= std::floor(u / 512) * 512;
            v -= std::floor(v / 512) * 512;
            printed = m.At(u, v);
        }
        out = Mix(PaperDark, PaperLight, printed);
        return Canvas::Window(card_corner_, x - 4, y - 4, w, h);
    });
    c.Text(34, 40, title, {0.7f, Ink}, 0, ItemsPaperWidth - SortButtonWidth - 80);
    const auto lines = c.Lines(message, 0.55f, ItemsPaperWidth - 160, 3);
    for (std::size_t i = 0; i < lines.size(); ++i)
        c.Text(ItemsPaperWidth / 2.f, 340 + 44 * float(i), lines[i], {0.55f, Grey}, 1, ItemsPaperWidth - 160);
    return c.Finish();
}

std::optional<Picture> GameArt::ItemTile(const OwnedItem& item, const IconSource& icons) const {
    if (!items_ok_)
        return std::nullopt;
    // Menu_ItemListTum_00 at K: its P_Item_00 is 256 at 0.95 (N_Loop_00), bottom 100 below the part's
    // centre, so its centre 26.6 above. The marks keep the size they have in the game, their places
    // follow K: N_Have_00 at (-114, -75), L_New_00 at (100, 98), y up.
    constexpr float K = float(ItemIconSide) / (256 * 0.95f), Lift = 26.6f;
    Canvas c{*this, ItemTileWidth, ItemTileHeight};
    const float cx = ItemTileWidth / 2.f, cy = 2 + ItemIconSide / 2.f; // centre of the icon
    const auto icon = item.icon.empty() || !icons ? nullptr : icons(item.icon, ItemIconSide);
    if (icon)
        c.Lay(*icon, int(cx) - ItemIconSide / 2, 2);
    // A window of the game, side `side` at its corner (x0, y0), whose corner mask is drawn for `full` px.
    const auto disc = [&](const Mask& corner, float x0, float y0, float side, float full, const Colour& colour) {
        c.Paint(x0, y0, side, side, [&](float x, float y, Colour& out) {
            out = colour;
            const float k = full / side;
            return Canvas::Window(corner, (x - x0) * k, (y - y0) * k, full, full);
        });
    };
    // N_Have_00: W_HaveBase_01, 48 x 48, HaveNumBase corners (a disc), white; W_HaveBaseSh_01 1 px right
    // and 2 down, black at 50; T_HaveNum_00 2 above, 0.5 of the font, lin(10,19,51).
    const float hx = cx - 114 * K, hy = cy + (75 + Lift) * K;
    disc(have_, hx - 24 + 1, hy - 24 + 2, 48, 48, Shadow);
    disc(have_, hx - 24, hy - 24, 48, 48, White);
    c.Text(hx, hy - 2, std::to_string(item.count), {0.5f, Raw(10, 19, 51)}, 1, 42);
    if (item.fresh) {
        // L_New_00, Common_NewSmall_00: W_New_00, 32 x 32 at 0.92, New_00_00 corners, lin(250,30,0);
        // W_NewSh_00 (New_00_01) 1 px right and 1.3 down, black at 50.
        const float nx = cx + 100 * K, ny = cy - (98 - Lift) * K, side = 32 * 0.92f;
        disc(new_shadow_, nx - side / 2 + 1, ny - side / 2 + 1.3f, side, 32, Shadow);
        disc(new_dot_, nx - side / 2, ny - side / 2, side, 32, Raw(250, 30, 0));
    }
    // The name, ours: the game shows it in a balloon over the chosen thing only.
    const std::string name = item.name ? *item.name : Say(lang_, Word::NameUnavailable);
    if (!icon) { // without a picture, the name is what the tile shows
        const auto lines = c.Lines(name, 0.5f, ItemTileWidth - 24, 4);
        for (std::size_t i = 0; i < lines.size(); ++i)
            c.Text(cx, cy + 28 * (float(i) - float(lines.size() - 1) / 2), lines[i], {0.5f, item.name ? Ink : Grey}, 1, ItemTileWidth - 24);
        return c.Finish();
    }
    const auto lines = c.Lines(name, 0.42f, ItemTileWidth - 8, 2);
    const float top = lines.size() > 1 ? 207.f : 218.f;
    for (std::size_t i = 0; i < lines.size(); ++i)
        c.Text(cx, top + 23 * float(i), lines[i], {0.42f, item.name ? Ink : Grey}, 1, ItemTileWidth - 8);
    return c.Finish();
}

// --- D1 : fiche d'un objet ---
Picture GameArt::Veil() {
    Picture out{8, 8, std::vector<std::uint8_t>(8 * 8 * 4, 0)};
    for (std::size_t i = 3; i < out.rgba.size(); i += 4)
        out.rgba[i] = 255;
    return out;
}

namespace {
// Between the arrows of the page (PageArrow), which stand over the card's sides.
constexpr float CardWX = 56, CardWY = 110, CardWS = 340; // the window of the icon
constexpr float CardTX = 424, CardTW = 666;              // the name, the line, the text
} // namespace

Picture GameArt::CardFrame() const {
    // In the game the window and the line slide with the thing (N_Item_00), on a card as wide as the
    // screen; ours is narrower: they stay, not to slide out of it.
    Canvas c{*this, ItemCardWidth, ItemCardHeight};
    c.Box(card_corner_, 4, 10, ItemCardWidth - 8, ItemCardHeight - 14, Shadow);
    c.Box(card_corner_, 4, 4, ItemCardWidth - 8, ItemCardHeight - 14, White);
    c.Box(card_corner_, CardWX, CardWY, CardWS, CardWS, PaperDark);
    c.Paint(CardTX, 196, CardTW, 8, [&](float x, float y, Colour& out) {
        out = PaperDark;
        return line_.At(std::min({x - CardTX, CardTW - x + CardTX, float(line_.width)}), y - 196);
    });
    return c.Finish();
}

std::optional<Picture> GameArt::ItemCard(const OwnedItem& item, const IconSource& icons,
                                         const std::vector<const Picture*>& fans) const {
    if (!items_ok_)
        return std::nullopt;
    // After Menu_ItemBookInfo_00: the picture in a window on the left (W_Base_01, P_2D_00), the name
    // (T_ItemName_00) over a line (W_TitleLine_00), the text below (T_ItemText_00). Its own textures
    // (ItemBookInfoBase_00, ItemBookInfoTitleLine_00) are not read: the card, the window and the line
    // (CardFrame) are ours, in the masks and colours of the page. T_ItemNum_00, the Encyclopaedia's number, is
    // left out: it tells how big the catalogue is.
    Canvas c{*this, ItemCardWidth, ItemCardHeight};
    constexpr float WX = CardWX, WY = CardWY, WS = CardWS;
    const float cx = WX + WS / 2, cy = WY + WS / 2;
    const auto icon = item.icon.empty() || !icons ? nullptr : icons(item.icon, ItemCardIconSide);
    if (icon)
        c.Lay(*icon, int(cx) - ItemCardIconSide / 2, int(cy) - ItemCardIconSide / 2);
    else { // no picture: the words take the place of the window of CardFrame, and of its line
        c.Paint(WX - 2, WY - 2, CardTX + CardTW - WX + 4, WS + 4, [](float, float, Colour& out) {
            out = White;
            return 1.f;
        });
        c.Paint(WX, 196, CardTX + CardTW - WX, 8, [&](float x, float y, Colour& out) {
            out = PaperDark;
            return line_.At(std::min({x - WX, CardTX + CardTW - x, float(line_.width)}), y - 196);
        });
    }
    const float TX = icon ? CardTX : WX, TW = CardTX + CardTW - TX;
    // The marks of ItemTile, at the size they have in the game, on the window's corners.
    const auto disc = [&](const Mask& corner, float x0, float y0, float side, float full, const Colour& colour) {
        c.Paint(x0, y0, side, side, [&](float x, float y, Colour& out) {
            out = colour;
            const float k = full / side;
            return Canvas::Window(corner, (x - x0) * k, (y - y0) * k, full, full);
        });
    };
    const float hx = icon ? WX + 34 : TX + TW - 34, hy = icon ? WY + WS - 34 : 150;
    if (item.count > 0) { // 0: the page of a shop, when the count cannot be told
        disc(have_, hx - 24 + 1, hy - 24 + 2, 48, 48, Shadow);
        disc(have_, hx - 24, hy - 24, 48, 48, White);
        c.Text(hx, hy - 2, std::to_string(item.count), {0.5f, Raw(10, 19, 51)}, 1, 42);
    }
    if (const auto price = ShownPrice(item)) {
        // Under its window, as a shop writes it under the thing: a pill of the sheet (CharacterBg) in the
        // colour of the window. Place and size: ours.
        const auto text = PriceText(*price);
        const float w = std::min(WS, c.Width(text, 0.62f * 48) + 56);
        c.Box(pill_, cx - w / 2, WY + WS + 18, w, 54, PaperDark);
        c.Text(cx, WY + WS + 43, text, {0.62f, Ink}, 1, w - 24);
    }
    if (item.fresh) {
        const float nx = icon ? WX + WS - 24 : hx - 52, ny = icon ? WY + 24 : hy, side = 32 * 0.92f;
        disc(new_shadow_, nx - side / 2 + 1, ny - side / 2 + 1.3f, side, 32, Shadow);
        disc(new_dot_, nx - side / 2, ny - side / 2, side, 32, Raw(250, 30, 0));
    }
    c.Text(TX, 150, item.name ? *item.name : Say(lang_, Word::NameUnavailable), {0.8f, item.name ? Ink : Grey}, 0,
           icon ? TW : TW - 110);
    if (item.caption) {
        const auto lines = c.Lines(*item.caption, 0.55f, TW, 4);
        for (std::size_t i = 0; i < lines.size(); ++i)
            c.Text(TX, 250 + 48 * float(i), lines[i], {0.55f, Ink}, 0, TW);
    }
    // Faces of those who like it, 64 px, from the right of the card's foot (ours).
    constexpr float Face_ = 64, Gap = 12;
    const std::size_t room = std::size_t((TW + Gap) / (Face_ + Gap + 2 * 4));
    for (std::size_t i = 0; i < fans.size() && i < room; ++i) {
        const float fx = ItemCardWidth - 30 - Face_ / 2 - 4 - float(i) * (Face_ + Gap + 8);
        Face(c, fx, ItemCardHeight - 40 - Face_ / 2, Face_, fans[i], SIZE_MAX);
    }
    return c.Finish();
}
// --- fin D1 ---

// --- D2 : tri et flèches de la fiche d'objet ---
std::optional<Picture> GameArt::SortButton(ItemsSort sort, const Messages& words) const {
    // The game names its orders in its footer (Common_Footer_00, Sort_*); the save's own order, which
    // it does not name, takes the footer's word for sorting (ResidentList_ManualSort). The pill is
    // ours: CharacterBg's corners, as the sheet's pills, white on the paper.
    const std::string label = sort == ItemsSort::Save ? "ResidentList_ManualSort" : SortLabel(sort);
    const auto text = GameWord(words, "Common_Footer_00/" + label, "");
    if (text.empty() || text.find('\x01') != std::string::npos)
        return std::nullopt;
    Canvas c{*this, SortButtonWidth, SortButtonHeight};
    constexpr float W = SortButtonWidth - 4, H = SortButtonHeight - 6;
    c.Box(pill_, 2, 5, W, H, Shadow);
    c.Box(pill_, 2, 2, W, H, White);
    c.Text(SortButtonWidth / 2.f, 2 + H / 2, text, {0.5f, Ink}, 1, W - 40);
    return c.Finish();
}

std::optional<Picture> GameArt::PageArrow(bool right) const {
    if (!page_arrow_ok_)
        return std::nullopt;
    // P_Arrow_00: 76 x 120 at scale (1, 1.1), in its material's colour (219, 180, 75). Its loop
    // (N_Loop_00) is not played: the arrow stands still (ours).
    constexpr float AW = 76, AH = 120 * 1.1f;
    constexpr float x0 = (PageArrowWidth - AW) / 2, y0 = (PageArrowHeight - AH) / 2;
    Canvas c{*this, PageArrowWidth, PageArrowHeight};
    c.Paint(x0, y0, AW, AH, [&](float x, float y, Colour& out) {
        out = Raw(219, 180, 75);
        float u = (x - x0) / AW;
        if (!right)
            u = 1 - u;
        return page_arrow_.At(u * float(page_arrow_.width), (y - y0) / AH * float(page_arrow_.height));
    });
    return c.Finish();
}
// --- fin D2 ---

// --- E : fiche d'un bâtiment ---
Picture GameArt::PlaceCard(const std::optional<std::string>& name, const std::optional<std::string>& caption,
                           const std::string& icon, const IconSource& icons) const {
    // The layout of ItemCard (after Menu_ItemBookInfo_00), without the count nor the new mark: an
    // object on the island is not a thing in stock. The game shows no such card: ours.
    Canvas c{*this, PlaceCardWidth, PlaceCardHeight};
    c.Box(card_corner_, 4, 10, PlaceCardWidth - 8, PlaceCardHeight - 14, Shadow);
    c.Box(card_corner_, 4, 4, PlaceCardWidth - 8, PlaceCardHeight - 14, White);
    const bool words = name || caption; // an empty house has neither: its picture alone, in the middle
    constexpr float WY = 110, WS = 340; // the icon's window, as ItemCard's
    const float WX = words ? 30 : (PlaceCardWidth - WS) / 2;
    const auto picture = icon.empty() || !icons ? nullptr : icons(icon, ItemCardIconSide);
    if (picture) {
        c.Box(card_corner_, WX, WY, WS, WS, PaperDark);
        c.Lay(*picture, int(WX + WS / 2) - ItemCardIconSide / 2, int(WY + WS / 2) - ItemCardIconSide / 2);
    }
    const float TX = picture ? 400.f : 56.f, TW = 1130 - TX; // no picture: the words alone, as wide as the card
    if (!words)
        return c.Finish();
    if (name)
        c.Text(TX, 150, *name, {0.8f, Ink}, 0, TW);
    const float lx = TX, ly = 196;
    c.Paint(lx, ly, TW, 8, [&](float x, float y, Colour& out) {
        out = PaperDark;
        return line_.At(std::min({x - lx, TW - x + lx, float(line_.width)}), y - ly);
    });
    if (caption) {
        const auto lines = c.Lines(*caption, 0.55f, TW, 3);
        for (std::size_t i = 0; i < lines.size(); ++i)
            c.Text(TX, 250 + 48 * float(i), lines[i], {0.55f, Ink}, 0, TW);
    }
    return c.Finish();
}
// --- fin E ---

std::optional<std::vector<Mask>> LayoutMasks(const RomReader& read, const std::string& layout,
                                             const std::vector<std::string>& names) {
    const auto packed = read("Layout/" + layout + ".Nin_NX_NVN.blarc.zs");
    const auto archive = packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
    if (!archive)
        return std::nullopt;
    const auto textures = SarcFile(*archive, "timg/__Combined.bntx");
    std::vector<Mask> out;
    for (const auto& name : names) {
        auto mask = BntxMask(textures, name);
        if (!mask)
            return std::nullopt;
        out.push_back(std::move(*mask));
    }
    return out;
}

std::optional<std::vector<Picture>> LayoutPictures(const RomReader& read, const std::string& layout,
                                                   const std::vector<std::string>& names, const AstcDecoder& astc, int side) {
    const auto packed = read("Layout/" + layout + ".Nin_NX_NVN.blarc.zs");
    const auto archive = packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
    if (!archive)
        return std::nullopt;
    const auto textures = SarcFile(*archive, "timg/__Combined.bntx");
    const auto& encode = SrgbTable();
    std::vector<Picture> out;
    for (const auto& name : names) {
        auto image = BntxImage(textures, name, astc);
        if (image && side > 0 && std::max(image->width, image->height) > side) {
            const double k = double(side) / std::max(image->width, image->height);
            image = Downscale(*image, std::max(1, int(std::lround(image->width * k))), std::max(1, int(std::lround(image->height * k))));
        }
        if (!image)
            return std::nullopt;
        if (!image->srgb)
            for (std::size_t i = 0; i < image->pixels.size(); ++i)
                if (i % 4 != 3)
                    image->pixels[i] = encode[std::size_t(image->pixels[i] * 4096 + 127) / 255];
        out.push_back({std::uint32_t(image->width), std::uint32_t(image->height), std::move(image->pixels)});
    }
    return out;
}

} // namespace tlc
