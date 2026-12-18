// SPDX-License-Identifier: GPL-3.0-or-later
#include "profile.h"

#include <algorithm>
#include <cmath>

#include "zstd_decode.h"

namespace tlc {
namespace {

constexpr std::size_t MaxFile = 64 * 1024 * 1024;

// The main piece first: an outfit is all there is; a one-piece covers the top (ours: the order a
// player reads an outfit in).
constexpr std::array<ClothPart, ClothPartCount> PieceOrder{
    ClothPart::Coordinate, ClothPart::All,      ClothPart::Tops,     ClothPart::Topslong, ClothPart::BottomsA,
    ClothPart::BottomsB,   ClothPart::Shoes,    ClothPart::Headwear, ClothPart::Accessory};

FoodLine LineOf(const std::optional<std::uint32_t>& hash, const std::optional<std::vector<bool>>& given,
                const ItemFinder& find) {
    FoodLine out;
    if (!hash)
        return out; // Unavailable
    if (*hash == 0) {
        out.state = FoodLine::State::Empty;
        return out;
    }
    const auto* item = find ? find(Shelf::Food, *hash) : nullptr;
    if (!item)
        return out; // a food the game's table does not have: nothing can be checked
    // fiche_complements.md §2 (checked again): bit n of GivenFlag is the food of TemporaryId n.
    // Unknown bits, or no TemporaryId, keep the food hidden: spoilers are off by default.
    const bool given_once = given && item->save_index && *item->save_index < given->size() &&
                            (*given)[*item->save_index];
    if (!given_once) {
        out.state = FoodLine::State::Hidden;
        return out;
    }
    out.state = FoodLine::State::Shown;
    if (item->name)
        out.name = ShownName(*item->name);
    out.icon = IconPath(*item).value_or("");
    return out;
}

std::uint8_t SrgbByte(std::uint8_t linear) {
    const double v = linear / 255.0;
    const double s = v <= 0.0031308 ? v * 12.92 : 1.055 * std::pow(v, 1 / 2.4) - 0.055;
    return std::uint8_t(std::lround(std::clamp(s, 0.0, 1.0) * 255));
}

} // namespace

std::string PlainWord(const std::string& text) {
    std::string out;
    for (const char c : text)
        if (c != '\x01')
            out += c;
    const auto first = out.find_first_not_of(' ');
    if (first == std::string::npos)
        return {};
    return out.substr(first, out.find_last_not_of(' ') - first + 1);
}

std::string UpperFirst(std::string s) {
    if (!s.empty() && s[0] >= 'a' && s[0] <= 'z')
        s[0] = char(s[0] - 'a' + 'A');
    else if (s.size() >= 2 && std::uint8_t(s[0]) == 0xC3 && std::uint8_t(s[1]) >= 0xA0 &&
             std::uint8_t(s[1]) <= 0xBE && std::uint8_t(s[1]) != 0xB7) // U+00E0..U+00FE, not the sign ÷
        s[1] = char(std::uint8_t(s[1]) - 0x20);
    else if (s.starts_with("\xC5\x93")) // U+0153 œ, to U+0152
        s[1] = '\x92';
    return s;
}

std::optional<std::string> ShownName(const std::string& raw) {
    if (raw.find('\x01') != std::string::npos)
        return std::nullopt;
    auto word = UpperFirst(PlainWord(raw));
    return word.empty() ? std::nullopt : std::optional{std::move(word)};
}

std::optional<std::int32_t> AgeOn(const Birthday& birthday, std::int32_t birth_year, const GameDate& today) {
    if (birthday.month < 1 || birthday.month > 12 || birthday.day < 1 || birthday.day > 31 || today.month < 1 ||
        today.month > 12 || today.day < 1 || today.day > 31) {
        return std::nullopt;
    }
    const bool before = today.month < birthday.month || (today.month == birthday.month && today.day < birthday.day);
    const auto age = std::int64_t{today.year} - birth_year - before;
    return age >= 0 && age <= 200 ? std::optional{std::int32_t(age)} : std::nullopt;
}

SheetFacts FactsOf(const Resident& r, const std::optional<GameDate>& today, const ItemFinder& find) {
    SheetFacts out;
    const auto& f = r.food;
    out.favourite = {LineOf(f.ultra_best, r.given_food, find), LineOf(f.best, r.given_food, find)};
    for (std::size_t i = 0; i < out.liked.size(); ++i)
        out.liked[i] = LineOf(f.ranked ? std::optional{(*f.ranked)[i]} : std::nullopt, r.given_food, find);
    out.disliked = {LineOf(f.worst, r.given_food, find), LineOf(f.ultra_worst, r.given_food, find)};
    out.fullness = r.fullness;
    if (r.birthday && r.birth_year && today)
        out.age = AgeOn(*r.birthday, *r.birth_year, *today);
    if (r.outfit) {
        std::vector<OutfitLine> pieces;
        for (const auto part : PieceOrder) {
            for (const auto& g : *r.outfit) {
                if (g.part != part)
                    continue;
                OutfitLine line{part, std::nullopt, {}};
                const auto shelf = part == ClothPart::Coordinate ? Shelf::Coordinate : Shelf::Cloth;
                if (const auto* item = find ? find(shelf, g.key) : nullptr) {
                    if (item->name)
                        line.name = ShownName(*item->name);
                    const bool colour = g.color && *g.color >= 0 && *g.color <= 99;
                    const auto type = TypeColorOf(g.key, r.personality);
                    line.icon = IconPath(*item, type     ? std::optional{type->icon}
                                                : colour ? std::optional{std::uint8_t(*g.color)}
                                                         : std::nullopt)
                                    .value_or("");
                }
                pieces.push_back(std::move(line));
            }
        }
        out.outfit = std::move(pieces);
    }
    return out;
}

std::optional<Picture> IconPicture(const CatalogReader& read, const std::string& path, const AstcDecoder& astc,
                                   int side) {
    if (side <= 0 || side > 1024 || path.empty())
        return std::nullopt;
    const auto packed = read(path);
    const auto file = packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
    const auto image = file ? BntxImage(*file, "", astc) : std::nullopt;
    if (!image || image->width <= 0 || image->height <= 0)
        return std::nullopt;
    const double scale = double(side) / std::max(image->width, image->height);
    const int w = std::max(1, int(std::lround(image->width * scale)));
    const int h = std::max(1, int(std::lround(image->height * scale)));
    const auto small = Downscale(*image, w, h);
    if (!small)
        return std::nullopt;
    Picture out{std::uint32_t(side), std::uint32_t(side), std::vector<std::uint8_t>(std::size_t(side) * side * 4)};
    const int x0 = (side - w) / 2, y0 = (side - h) / 2;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const auto* s = &small->pixels[(std::size_t(y) * std::size_t(w) + std::size_t(x)) * 4];
            auto* d = &out.rgba[(std::size_t(y + y0) * std::size_t(side) + std::size_t(x + x0)) * 4];
            for (int c = 0; c < 3; ++c)
                d[c] = small->srgb ? s[c] : SrgbByte(s[c]);
            d[3] = s[3];
        }
    }
    return out;
}

} // namespace tlc
