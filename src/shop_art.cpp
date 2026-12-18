// SPDX-License-Identifier: GPL-3.0-or-later
#include "shop_art.h"

#include <charconv>
#include <cmath>
#include <numbers>
#include <string_view>

#include "canvas.h"
#include "inventory.h"
#include "profile.h"

namespace tlc::shop {
namespace {

using draw::Colour;
using draw::Ink;
using draw::Mix;
using draw::Raw;
using draw::White;

// One shop, as its layout draws it. Every value is a material's or a pane's of `layout`, unless said.
struct Look {
    const char* layout;
    // P_Bg: black and white of its material, the pattern, its size on the game's screen, its turn (degrees).
    Colour paper_dark, paper_light;
    const char* pattern;
    float pattern_scale, pattern_turn;
    // Menu_ShopTop_00 in that shop: P_Top_00 behind, P_Top_01 printed with MiiPresentBG_*.
    Colour wave_back, wave_dark, wave_light;
    const char* print;
    // The logo: coloured, or a mask in `logo_colour`; its width in the head (ours, near 0.75 of the game's).
    const char* logo;
    bool logo_mask;
    Colour logo_colour;
    int logo_width;
    // The buttons of the categories: their drop, chosen or not, and their icons' ink.
    Colour button, chosen, ink;
    std::array<const char*, MostCategories> icons;
    // The dotted line between two groups: P_Line_00, else the wave's colour (ours).
    Colour rule;
};
constexpr Colour Amber = Raw(255, 228, 155), Red = Raw(255, 55, 0); // Button_CategoryIcon_00
constexpr std::array<Look, StoreCount> Looks{{
    {"Menu_ShopFood_00", Raw(255, 199, 124), Raw(250, 186, 102), "ShopPattern_Food^r", 1.4f, 0,
     Raw(254, 67, 0), Raw(255, 100, 0), Raw(255, 112, 4), "MiiPresentBG_Food^r",
     "LogoFoodShop_L^w", false, White, 206,
     Amber, Red, Raw(63, 7, 0), {"IconCatFood^s", "IconCatDessert^s", "IconCatDrink^s"}, Raw(254, 67, 0)},
    {"Menu_ShopClothes_00", Raw(214, 229, 233), Raw(203, 222, 229), "ShopPattern_Clothes^r", 1.2f, 45,
     Raw(80, 122, 229), Raw(104, 140, 238), Raw(123, 155, 244), "MiiPresentBG_Clothes^r",
     "LogoClothShop_01^s", true, Raw(255, 9, 132), 330,
     Raw(226, 231, 255), Raw(57, 105, 252), Ink,
     {"IconCatCoordinate^s", "IconCatTops^s", "IconCatOnePiece^s", "IconCatBottoms^s", "IconCatHat^s",
      "IconCatAccessory^s", "IconCatSocks^s", "IconCatShoes^s", "IconCatJumpsuit^s"}, Raw(80, 122, 229)},
    {"Menu_ShopHouse_00", Raw(224, 206, 192), Raw(219, 194, 175), "ShopPattern_House^r", 1, 0,
     Raw(158, 140, 119), Raw(193, 179, 163), Raw(209, 191, 172), "MiiPresentBG_House^r",
     "LogoInteriorShop_00^s", true, Raw(17, 14, 15), 420,
     White, Raw(255, 204, 112), Raw(17, 14, 15), {"IconInteriorSet^s"}, Raw(158, 140, 119)},
    {"Menu_ShopGoods_00", Raw(250, 216, 185), Raw(242, 205, 171), "ShopPattern_Goods^r", 1.2f, 0,
     Raw(255, 40, 40), Raw(255, 75, 75), Raw(255, 88, 88), "MiiPresentBG_Goods^r",
     "LogoMyGoodsShop_01^w", false, White, 320,
     Amber, Red, Ink, {}, Raw(255, 40, 40)},
    {"Menu_ShopBuilding_00", Raw(217, 200, 158), Raw(212, 189, 142), "ShopPattern_Building^r", 1.2f, 0,
     Raw(60, 130, 0), Raw(98, 151, 0), Raw(105, 160, 5), "MiiPresentBG_Building^r",
     "LogoBuildingShop_M^w", false, White, 124,
     Amber, Raw(14, 90, 15), Ink, {"IconCatObj^s", "IconCatFence^s", "IconCatPlant^s", "IconCatFacility^s"}, Raw(60, 130, 0)},
    {"Menu_ShopTreasure_00", Raw(215, 210, 175), Raw(204, 194, 155), "ShopPattern_Treature^r", .8f, 0,
     Raw(28, 41, 10), Raw(36, 57, 15), Raw(46, 69, 23), "MiiPresentBG_Goods^r",
     "LogoPawnShop_01^w", false, White, 360,
     Amber, Red, Ink, {}, Raw(46, 69, 23)},
}};

// The game's screen brought to the page: ours, between the two ways to fit it (1240 / 1920, 1).
constexpr float K = .75f;

// A mask that tiles, read at (u, v) of its texels.
float Tiled(const Mask& m, float u, float v) {
    const float w = float(m.width), h = float(m.height);
    return m.At(u - std::floor(u / w) * w, v - std::floor(v / h) * h);
}
// The print of the waves: MiiPresentBG_*, turned by -10 degrees.
float Print(const Mask& m, float x, float y) {
    static const float C = std::cos(-std::numbers::pi_v<float> / 18), S = std::sin(-std::numbers::pi_v<float> / 18);
    return Tiled(m, (C * x - S * y) / K, (S * x + C * y) / K);
}
// LoopWave_00^s: filled below a wavy edge, of period 1000 texels. How much of it covers a point `down`
// px under the line where the edge is highest, `along` px from a crest (Menu_ShopTop_00: 2200 texels over
// 1920 px, 154 rows over 240 px).
float Wave(const Mask& m, float along, float down) {
    const float u = along / K * 2200 / 1920, v = 24 + down / K * 154 / 240;
    return m.At(u - std::floor(u / float(m.width)) * float(m.width), std::clamp(v, .5f, float(m.height) - .5f));
}

Colour Lit(const Picture& p, std::size_t at) { // a pixel as linear light
    const auto& t = draw::LinearTable();
    return {t[p.rgba[at]], t[p.rgba[at + 1]], t[p.rgba[at + 2]], float(p.rgba[at + 3]) / 255};
}
// A picture read between its pixels, premultiplied to keep its edges clean; the result is not.
Colour At(const Picture& p, float x, float y) {
    x -= .5f, y -= .5f;
    const int x0 = int(std::floor(x)), y0 = int(std::floor(y));
    const float fx = x - float(x0), fy = y - float(y0);
    Colour sum{0, 0, 0, 0};
    for (int j = 0; j < 2; ++j)
        for (int i = 0; i < 2; ++i) {
            const int a = std::clamp(x0 + i, 0, int(p.width) - 1), b = std::clamp(y0 + j, 0, int(p.height) - 1);
            const auto c = Lit(p, (std::size_t(b) * p.width + std::size_t(a)) * 4);
            const float k = (i ? fx : 1 - fx) * (j ? fy : 1 - fy) * c.a;
            sum.r += c.r * k, sum.g += c.g * k, sum.b += c.b * k, sum.a += k;
        }
    if (sum.a > 0)
        sum.r /= sum.a, sum.g /= sum.a, sum.b /= sum.a;
    return sum;
}
// A material of the game: the texture says where between its black and its white.
struct Material {
    Colour black, white;
    Colour operator()(const Colour& t) const {
        return {black.r + (white.r - black.r) * t.r, black.g + (white.g - black.g) * t.g, black.b + (white.b - black.b) * t.b, t.a};
    }
};

// f(u, v) -> a colour not premultiplied, u and v from 0 to 1, laid at w x h around (cx, cy) and turned by
// `turn` degrees, clockwise; each pixel is the mean of n x n points.
template <class F>
void Spread(GameArt::Canvas& c, float cx, float cy, float w, float h, float turn, int n, F f) {
    const float a = turn * std::numbers::pi_v<float> / 180, C = std::cos(a), S = std::sin(a);
    const float rw = std::abs(w * C) + std::abs(h * S), rh = std::abs(w * S) + std::abs(h * C);
    c.Paint(cx - rw / 2, cy - rh / 2, rw, rh, [&](float x, float y, Colour& out) {
        Colour sum{0, 0, 0, 0};
        for (int j = 0; j < n; ++j)
            for (int i = 0; i < n; ++i) {
                const float px = x - cx + (float(i) + .5f) / float(n) - .5f, py = y - cy + (float(j) + .5f) / float(n) - .5f;
                const float u = (C * px + S * py) / w + .5f, v = (-S * px + C * py) / h + .5f;
                if (u < 0 || v < 0 || u > 1 || v > 1)
                    continue;
                const Colour t = f(u, v);
                sum.r += t.r * t.a, sum.g += t.g * t.a, sum.b += t.b * t.a, sum.a += t.a;
            }
        if (sum.a <= 0)
            return 0.f;
        out = {sum.r / sum.a, sum.g / sum.a, sum.b / sum.a, 1};
        return std::min(1.f, sum.a / float(n * n));
    });
}
int Samples(float texels, float px) { // enough for the texels that shrink into one pixel
    return std::clamp(int(std::lround(texels / px)), 1, 6);
}
void Place(GameArt::Canvas& c, const Picture& p, float cx, float cy, float w, float h, float turn = 0,
           const Material* material = nullptr) {
    Spread(c, cx, cy, w, h, turn, turn != 0 ? std::max(2, Samples(float(p.width), w)) : Samples(float(p.width), w),
           [&](float u, float v) {
               const auto t = At(p, u * float(p.width), v * float(p.height));
               return material ? (*material)(t) : t;
           });
}
void Place(GameArt::Canvas& c, const Mask& m, float cx, float cy, float w, float h, const Colour& colour) {
    Spread(c, cx, cy, w, h, 0, Samples(float(m.width), w), [&](float u, float v) {
        auto t = colour;
        t.a *= m.At(u * float(m.width), v * float(m.height));
        return t;
    });
}

// The words of a game's layout, when they can be shown as they are.
std::optional<std::string> GameWord(const PageDraw& draw, const char* label) {
    const auto words = draw.Words();
    if (!words)
        return std::nullopt;
    const auto it = words->find(label);
    if (it == words->end() || it->second.empty() || it->second.find('\x01') != std::string::npos)
        return std::nullopt;
    return it->second;
}

std::vector<std::string_view> Split(std::string_view text, char by) {
    std::vector<std::string_view> out;
    for (std::size_t at = 0;;) {
        const auto to = text.find(by, at);
        out.push_back(text.substr(at, to == text.npos ? to : to - at));
        if (to == text.npos)
            return out;
        at = to + 1;
    }
}
std::optional<int> Number(std::string_view text) {
    int v = 0;
    const auto r = std::from_chars(text.data(), text.data() + text.size(), v);
    return r.ec == std::errc{} && r.ptr == text.data() + text.size() ? std::optional{v} : std::nullopt;
}

// What is drawn of one thing, from the game's tables.
struct Thing {
    const CatalogItem* item;
    std::optional<std::string> name, price;
    std::string icon;
};
std::optional<std::int32_t> PriceOf(const CatalogItem& item, const GoodKey& good) {
    const auto price = good.price == 'e' ? item.price : good.price == 's' ? item.resale : std::nullopt;
    return price.value_or(0) > 0 ? price : std::nullopt;
}
std::optional<Thing> ThingOf(const Catalog& tables, std::string_view key) {
    const auto good = ParseGood(key);
    const auto* item = good ? tables.Find(good->shelf, good->hash) : nullptr;
    if (!item)
        return std::nullopt;
    Thing out{item, item->name ? ShownName(*item->name) : std::nullopt, std::nullopt,
              IconPath(*item, item->by_color ? std::optional{good->color} : std::nullopt).value_or("")};
    if (const auto price = PriceOf(*item, *good))
        out.price = PriceText(*price);
    return out;
}

// The thing's picture in a square of `side` around (cx, cy); nothing when the game has none.
void Icon(const PageDraw& draw, GameArt::Canvas& c, const Thing& t, float cx, float cy, int side) {
    if (const auto icon = t.icon.empty() ? nullptr : draw.Icons()(t.icon, side))
        c.Lay(*icon, int(std::lround(cx)) - side / 2, int(std::lround(cy)) - side / 2);
}
// The same without the clear margin of its picture, as large as w x h takes it (ours): an outfit is a small
// figure in the middle of a square, a hat too.
// `headless`: an outfit from its collar down, without the grey dummy that wears it. Its head is at the same place in
// all of them: the chin on row 122 of 256, the collar on 123 (measured on the pictures of the outfits).
void Worn(const PageDraw& draw, GameArt::Canvas& c, const Thing& t, float cx, float cy, float w, float h, bool headless = false) {
    const auto icon = t.icon.empty() ? nullptr : draw.Icons()(t.icon, 256); // its own size
    if (!icon)
        return;
    int x0 = int(icon->width), y0 = int(icon->height), x1 = -1, y1 = -1;
    for (int y = headless ? int(icon->height) * 123 / 256 : 0; y < int(icon->height); ++y)
        for (int x = 0; x < int(icon->width); ++x)
            if (icon->rgba[(std::size_t(y) * icon->width + std::size_t(x)) * 4 + 3] > 24)
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
    if (x1 < x0)
        return;
    const float sw = float(x1 + 1 - x0), sh = float(y1 + 1 - y0), k = std::min({w / sw, h / sh, 1.25f}); // not blurred
    Spread(c, cx, cy, sw * k, sh * k, 0, 2, [&](float u, float v) { return At(*icon, float(x0) + u * sw, float(y0) + v * sh); });
}
// A flyer as it is shown.
std::optional<Picture> Shown(const Picture& drawn, int w, int h) {
    auto small = Downscale({int(drawn.width), int(drawn.height), true, drawn.rgba}, w, h);
    return small ? std::optional{Picture{std::uint32_t(w), std::uint32_t(h), std::move(small->pixels)}} : std::nullopt;
}

// A window made of its left texture, mirrored, or of three: the tag of a price.
void Tag(GameArt::Canvas& c, const Picture& left, const Picture* right, const Picture* middle, float x, float y, float w,
         float h, const Material* material) {
    const float k = float(left.height) / h, side = float(left.width) / k;
    Spread(c, x + w / 2, y + h / 2, w, h, 0, 2, [&](float u, float v) {
        const float a = u * w, row = v * float(left.height);
        const auto t = a < side        ? At(left, a * k, row)
                       : a > w - side  ? (right ? At(*right, (a - w + side) * k, row) : At(left, (w - a) * k, row))
                       : middle        ? At(*middle, std::fmod((a - side) * k, float(middle->width)), row)
                                       : At(left, float(left.width) - .5f, row);
        return material ? (*material)(t) : t;
    });
}

std::optional<Picture> Band(const PageDraw& draw, const Look& look, bool foot, int height = FootHeight) {
    const auto wave = LayoutMasks(draw.Rom(), "Menu_ShopTop_00", {"LoopWave_00^s"});
    const auto print = LayoutMasks(draw.Rom(), look.layout, {look.print});
    if (!wave || !print)
        return std::nullopt;
    GameArt::Canvas c{draw.Art(), PageWidth, foot ? height : HeadHeight};
    const float w = PageWidth, h = float(c.h);
    // Filled towards the screen's side, the edge at most `reach` px from it.
    const auto fill = [&](float x, float y, float shift, float reach) {
        return Wave((*wave)[0], x - w / 2 + shift, reach - (foot ? h - y : y));
    };
    const float reach = h - 16;
    c.Paint(0, 0, w, h, [&](float x, float y, Colour& out) {
        out = look.wave_back;
        return fill(x, y, foot ? 70.f : -200.f, reach + 11);
    });
    c.Paint(0, 0, w, h, [&](float x, float y, Colour& out) {
        out = Mix(look.wave_dark, look.wave_light, Print((*print)[0], x, foot ? y + float(PageHeight - height) : y));
        return fill(x, y, foot ? 327.f : 0.f, reach); // the foot has its troughs where the head has its crests
    });
    if (foot)
        return c.Finish();
    constexpr float LogoY = 74;
    if (look.logo_mask) {
        const auto logo = LayoutMasks(draw.Rom(), look.layout, {look.logo});
        if (!logo)
            return std::nullopt;
        const auto& m = logo->front();
        const float lw = float(look.logo_width);
        Place(c, m, w / 2, LogoY, lw, lw * float(m.height) / float(m.width), look.logo_colour);
        return c.Finish();
    }
    const auto logo = LayoutPictures(draw.Rom(), look.layout, {look.logo}, draw.Astc());
    if (!logo)
        return std::nullopt;
    const auto& p = logo->front();
    const float lw = float(look.logo_width), lh = lw * float(p.height) / float(p.width);
    if (&look == &Looks[std::size_t(Store::Building)]) { // black (0,40,50) in P_Logo_00's material
        const Material material{Raw(0, 40, 50), White};
        Place(c, p, w / 2, LogoY, lw, lh, 0, &material);
    } else {
        Place(c, p, w / 2, LogoY, lw, lh);
    }
    return c.Finish();
}

std::optional<Picture> Paper(const PageDraw& draw, const Look& look) {
    const auto pattern = LayoutMasks(draw.Rom(), look.layout, {look.pattern});
    if (!pattern)
        return std::nullopt;
    const auto& m = pattern->front();
    const float a = look.pattern_turn * std::numbers::pi_v<float> / 180, C = std::cos(a), S = std::sin(a);
    const float k = 1 / (K * look.pattern_scale);
    GameArt::Canvas c{draw.Art(), PageWidth, PageHeight};
    c.Paint(0, 0, PageWidth, PageHeight, [&](float x, float y, Colour& out) {
        out = Mix(look.paper_dark, look.paper_light, Tiled(m, (C * x + S * y) * k, (-S * x + C * y) * k));
        return 1.f;
    });
    return c.Finish();
}

// Button_CategoryIcon_00 in the colours of the shop.
// `category` -1: everything. The game's shops have no such button, they begin with their offers: ours, with
// the plain grid of its editor's tools.
std::optional<Picture> Button(const PageDraw& draw, const Look& look, int category, bool on) {
    if (category < -1 || category >= int(look.icons.size()) || !draw.Art().HasItems())
        return std::nullopt;
    const char* name = category < 0 ? "IconIslandToolGridBorderless^s" : look.icons[std::size_t(category)];
    if (!name)
        return std::nullopt;
    const auto icon = LayoutMasks(draw.Rom(), category < 0 ? "Island_Edit_01" : look.layout, {name});
    if (!icon)
        return std::nullopt;
    GameArt::Canvas c{draw.Art(), CategoryWidth, CategoryHeight};
    constexpr float X = CategoryWidth / 2.f, Y = CategoryHeight / 2.f, Drop = 90, Side = 64;
    Place(c, draw.Art().DropBase(), X, Y, Drop, Drop, on ? look.chosen : look.button);
    Place(c, icon->front(), X, Y, Side, Side, look.ink);
    return c.Finish();
}

// The flyer of the four foods of the day: N_Today_00 of Menu_ShopFood_00 with its Button_FoodToday_00.
std::optional<Picture> Flyer(const PageDraw& draw, const Catalog& tables, std::string_view list) {
    const auto base = LayoutPictures(draw.Rom(), "Menu_ShopFood_00", {"ShopFoodToday^w"}, draw.Astc());
    if (!base)
        return std::nullopt;
    GameArt::Canvas c{draw.Art(), FlyerDrawn, FlyerDrawnHeight};
    constexpr float U = 1188.f / (1680 * .85f), X = FlyerDrawn / 2.f, Y = FlyerDrawnHeight / 2.f; // px for one of the game's
    Place(c, base->front(), X, Y, 1680 * .85f * U, 894 * .85f * U, 1);
    if (const auto title = GameWord(draw, "Menu_ShopFood_00/T_Today_00")) // left at (-668, 274)
        c.Text(76, 120, *title, {1.2f, Raw(255, 138, 5), Raw(213, 23, 11)}, 0, 560);
    const auto foods = Split(list, ',');
    const auto shadow = Raw(255, 123, 0);
    for (std::size_t i = 0; i < foods.size() && i < 4; ++i) {
        const auto thing = ThingOf(tables, foods[i]);
        if (!thing)
            return std::nullopt;
        const float cx = FlyerFoodX + FlyerStep * float(i), cy = FlyerFoodY + FlyerDrop * float(i);
        if (const auto icon = thing->icon.empty() ? nullptr : draw.Icons()(thing->icon, 236)) {
            // P_ItemSh_00: the same picture, in orange, behind and lower on the left.
            Spread(c, cx - 22, cy + 16, 236, 236, 0, 1, [&](float u, float v) {
                return Colour{shadow.r, shadow.g, shadow.b, At(*icon, u * 236, v * 236).a * .22f};
            });
            c.Lay(*icon, int(cx) - 118, int(cy) - 118);
        }
        // T_Item_00, ink on white; T_Money_00, white on red (255,0,0).
        if (thing->name)
            c.Text(cx + 6, cy + 146, *thing->name, {.54f, Ink, White}, 1, FlyerStep - 30);
        if (thing->price)
            c.Text(cx + 6, cy + 220, *thing->price, {1.06f, White, Raw(255, 0, 0)}, 1, FlyerStep - 40);
    }
    return Shown(c.Finish(), FlyerWidth, FlyerHeight);
}

// The room style of the week: Button_HouseWeekly_00.
std::optional<Picture> Week(const PageDraw& draw, const Catalog& tables, std::string_view list) {
    const auto base = LayoutPictures(draw.Rom(), "Button_HouseWeekly_00", {"HouseWeekly_00^w"}, draw.Astc());
    const auto masks = LayoutMasks(draw.Rom(), "Button_HouseWeekly_00",
                                   {"HouseWeekly_01^s", "IconHouseWeekly_00^s", "IconHouseWeekly_01^s"});
    const auto styles = Split(list, ',');
    const auto thing = ThingOf(tables, styles.front());
    if (!base || !masks || !thing)
        return std::nullopt;
    GameArt::Canvas c{draw.Art(), FlyerDrawn, WeekDrawnHeight};
    constexpr float U = 1180.f / 1430, X = FlyerDrawn / 2.f, Y = WeekDrawnHeight / 2.f;
    const auto at = [&](float x, float y) { return std::pair{X + (x + 137) * U, Y - (y - 9) * U}; };
    const auto [sx, sy] = at(-121, 0);
    Place(c, (*masks)[0], sx, sy, 1430 * U, 715 * U, Raw(26, 13, 0, 80));
    Place(c, base->front(), X, Y, 1430 * U, 715 * U);
    if (const auto title = GameWord(draw, "Menu_ShopHouse_00/L_Weekly_00-T_TodaysItem_00")) {
        const auto [x, y] = at(-296, 297); // T_Today_00, right of the printed sign (ours)
        c.Text(x, y, *title, {.86f, Raw(234, 219, 209)}, 1, 420);
    }
    const auto [ix, iy] = at(-209, 56); // P_Item_00, a little larger: the page is seen from nearer (ours)
    Icon(draw, c, *thing, ix, iy, 416);
    if (thing->name) { // T_Item_00
        const auto [x, y] = at(-209, -232);
        c.Text(x, y, *thing->name, {.78f, Raw(18, 4, 0)}, 1, 540);
    }
    const Colour ink = Raw(101, 91, 84);
    if (thing->price) { // P_IconPrice, and T_Money_00 at (94, -81) of it
        const auto [x, y] = at(282, 94);
        Place(c, (*masks)[1], x, y, 64 * U, 64 * U, ink);
        const auto [tx, ty] = at(376, 13);
        c.Text(tx, ty, *thing->price, {.88f, Ink}, 1, 290);
    }
    // P_IconColor and its colours: here, the style itself in each of them (ours: the game has plain dots,
    // Menu_ColorSet_01, whose colours are not read).
    const auto [x, y] = at(280, -109);
    Place(c, (*masks)[2], x, y, 64 * U, 64 * U, ink);
    const auto shown = std::min<std::size_t>(styles.size(), 4);
    const float side = std::min(88.f, (270.f - 6 * float(shown - 1)) / float(shown)); // within the white column
    for (std::size_t i = 0; i < shown; ++i)
        if (const auto other = ThingOf(tables, styles[i]))
            Icon(draw, c, *other, 878 + side / 2 + (side + 6) * float(i), at(0, -205).second, int(side));
    return Shown(c.Finish(), WeekWidth, WeekHeight);
}

// One thing of the day in the clothes shop: Button_ClothesToday_00, its label under it.
Picture Offer(const PageDraw& draw, const Picture& label, const Thing& thing) {
    GameArt::Canvas c{draw.Art(), OfferGrid.width, OfferGrid.height};
    const float w = float(OfferGrid.width), cx = w / 2;
    Worn(draw, c, thing, cx, OfferTop + float(OfferGrid.icon) / 2, w - 24, float(OfferGrid.icon) - 8);
    const Material paper{Raw(75, 75, 75), Raw(240, 229, 217)};
    constexpr float LabelY = OfferTop + 256, LabelHeight = 66;
    Place(c, label, cx, LabelY, w - 4, LabelHeight, 0, &paper);
    const auto lines = c.Lines(thing.name.value_or(""), .42f, w - 34, 2);
    for (std::size_t i = 0; i < lines.size(); ++i)
        c.Text(cx, LabelY + (lines.size() > 1 ? -12 + 24 * float(i) : 0.f), lines[i], {.42f, Ink}, 1, w - 34);
    if (thing.price)
        c.Text(cx, OfferTop + 308, *thing.price, {.6f, Ink}, 1, w - 20);
    return c.Finish();
}

// --- The help to choose ---

Thing ThingAt(const Catalog& tables, Shelf shelf, std::uint32_t hash, std::uint8_t color) {
    const auto* item = tables.Find(shelf, hash);
    return {item, std::nullopt, std::nullopt, item ? IconPath(*item, item->by_color ? std::optional{color} : std::nullopt).value_or("") : ""};
}

// ItemMiiGoodsBtn_Bg^s, the white tile of the things a Mii holds (Button_ItemMiiGoods_00): its wobbly corners
// `corner` px, its sides stretched between them. The texture's corners are two fifths of it.
void WhiteTile(GameArt::Canvas& c, const Mask& m, float x, float y, float w, float h, float corner, const Colour& colour) {
    const auto along = [&](float at, float length, float texels) {
        const float edge = texels * .4f;
        return at < corner ? at / corner * edge
               : at > length - corner ? texels - (length - at) / corner * edge
                                      : edge + (at - corner) / std::max(1.f, length - 2 * corner) * (texels - 2 * edge);
    };
    c.Paint(x, y, w, h, [&](float px, float py, Colour& out) {
        out = colour;
        float sum = 0; // the texture is larger than most tiles: four points a pixel
        for (int k = 0; k < 4; ++k)
            sum += m.At(along(std::clamp(px - x + (k & 1 ? .25f : -.25f), 0.f, w), w, float(m.width)),
                        along(std::clamp(py - y + (k & 2 ? .25f : -.25f), 0.f, h), h, float(m.height)));
        return sum / 4;
    });
}
constexpr Colour ChosenPaper = Raw(255, 197, 22); // #FFE453 as seen: the yellow of the game's chosen rows
constexpr float WareCorner = 40, SeatCorner = 56;

std::optional<Picture> White_(const PageDraw& draw, int size, bool chosen) {
    const auto mask = LayoutMasks(draw.Rom(), "Button_ItemMiiGoods_00", {"ItemMiiGoodsBtn_Bg^s"});
    if (!mask || size < 0 || size > 5)
        return std::nullopt;
    const bool ware = size >= 4;
    const int w = ware ? size == 4 ? WareSide : WareWide : Seats[std::size_t(size)].width;
    const int h = ware ? WareSide : Seats[std::size_t(size)].height;
    GameArt::Canvas c{draw.Art(), w, h + SeatDrop};
    const float corner = std::min({ware ? WareCorner : SeatCorner, float(w) * .4f, float(h) * .4f});
    WhiteTile(c, mask->front(), 0, SeatDrop - 1, float(w), float(h), corner, ware ? Raw(0, 0, 0, 46) : Raw(0, 0, 0, 26));
    WhiteTile(c, mask->front(), 0, 0, float(w), float(h), corner, chosen ? ChosenPaper : White);
    return c.Finish();
}

void Disc(GameArt::Canvas& c, float x, float y, float radius, const Colour& colour) {
    c.Paint(x - radius - 1, y - radius - 1, 2 * radius + 2, 2 * radius + 2, [&](float px, float py, Colour& out) {
        out = colour;
        return std::clamp(radius + .5f - std::hypot(px - x, py - y), 0.f, 1.f);
    });
}
// LoveHeart^t is a coloured picture: its light part is the heart, its dark one the rim.
std::optional<Mask> Heart(const PageDraw& draw, bool rim) {
    const auto p = LayoutPictures(draw.Rom(), "Common_MiiStatus_00", {"LoveHeart^t"}, draw.Astc());
    if (!p)
        return std::nullopt;
    const auto& s = p->front();
    Mask out{int(s.width), int(s.height), ByteVector(std::size_t(s.width) * s.height), {}};
    for (std::size_t i = 0; i < out.r.size(); ++i)
        out.r[i] = rim ? s.rgba[4 * i + 3] : std::min(s.rgba[4 * i + 3], s.rgba[4 * i]);
    return out;
}
// The same with its clear margin cut: `side` px for the longer side of its ink.
void Sign(GameArt::Canvas& c, const Mask& m, float cx, float cy, float side, const Colour& colour) {
    int x0 = m.width, y0 = m.height, x1 = -1, y1 = -1;
    for (int y = 0; y < m.height; ++y)
        for (int x = 0; x < m.width; ++x)
            if (m.r[std::size_t(y) * std::size_t(m.width) + std::size_t(x)] > 40)
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
    if (x1 < x0)
        return;
    const float w = float(x1 + 1 - x0), h = float(y1 + 1 - y0), k = side / std::max(w, h);
    Spread(c, cx, cy, w * k, h * k, 0, Samples(w, w * k), [&](float u, float v) {
        auto out = colour;
        out.a *= m.At(float(x0) + u * w, float(y0) + v * h);
        return out;
    });
}
void LittleHeart(const PageDraw& draw, GameArt::Canvas& c, float x, float y, float side) {
    const auto rim = Heart(draw, true), heart = Heart(draw, false);
    if (!rim || !heart)
        return;
    Sign(c, *rim, x, y, side + 8, White);
    Sign(c, *heart, x, y, side, Raw(255, 41, 69)); // the heart of the page of relations
}

// The marks: the game's own signs, on a disc in the colour it gives them.
std::optional<Picture> MarkArt(const PageDraw& draw, int side, Mark mark) {
    struct Kind { const char *layout, *name; Colour disc, sign; };
    constexpr Kind Kinds[]{{"", "", Raw(255, 60, 120), White},
                           {"Button_MEEasyComplete_00", "IconHatenaL^s", White, Ink},
                           {"Button_PictQuiz_00", "Good_01^s", Raw(0, 147, 48), White}, // #00C878 as seen
                           {"Button_Talk_00", "Bad_00^s", Raw(148, 33, 79), White}};
    if (mark == Mark::None || int(mark) > 4 || side < 16 || side > 64)
        return std::nullopt;
    const auto& k = Kinds[std::size_t(mark) - 1];
    std::optional<Mask> sign;
    if (mark == Mark::Like) {
        sign = Heart(draw, false);
    } else if (auto masks = LayoutMasks(draw.Rom(), k.layout, {k.name})) {
        sign = std::move(masks->front());
    }
    if (!sign)
        return std::nullopt;
    GameArt::Canvas c{draw.Art(), side, side};
    const float x = float(side) / 2, y = x - 1.5f, r = x - 2.5f;
    Disc(c, x, y + 2.5f, r, Raw(0, 0, 0, 60));
    Disc(c, x, y, r, White);
    Disc(c, x, y, r - 3, k.disc);
    Sign(c, *sign, x, y + (mark == Mark::Like ? 1.f : 0.f), 2 * r * .58f, k.sign);
    return c.Finish();
}

// A name in `w`, at `size` px, smaller down to 26 (ours: 1.2 mm on the Thor); then on two lines, cut at a space or a
// hyphen where the longer one is the shortest; squeezed only if a single word is still too wide.
void NameOn(GameArt::Canvas& c, const std::string& name, float cx, float cy, float w, float size, int most_lines) {
    const float wide = c.Width(name, size);
    if (wide > w && most_lines > 1 && size * w / wide < 26) {
        const float two = std::min(size, 25.f);
        if (name.find(' ') == name.npos) // no space: Japanese and Chinese are cut between letters
            if (const auto lines = c.Lines(name, two / 48, w, 2); lines.size() == 2) {
                c.Text(cx, cy - 12.5f, lines[0], {two / 48, Ink}, 1, w);
                c.Text(cx, cy + 12.5f, lines[1], {two / 48, Ink}, 1, w);
                return;
            }
        std::size_t cut = 0;
        float best = wide;
        for (std::size_t i = 1; i + 1 < name.size(); ++i)
            if (name[i] == ' ' || name[i] == '-')
                if (const float longer = std::max(c.Width(name.substr(0, i + 1), two), c.Width(name.substr(i + 1), two)); longer < best)
                    cut = i, best = longer;
        if (cut) {
            c.Text(cx, cy - 12.5f, name.substr(0, name[cut] == ' ' ? cut : cut + 1), {two / 48, Ink}, 1, w);
            c.Text(cx, cy + 12.5f, name.substr(cut + 1), {two / 48, Ink}, 1, w);
            return;
        }
    }
    c.Text(cx, cy, name, {size / 48, Ink}, 1, w);
}
void FaceOn(const PageDraw& draw, GameArt::Canvas& c, std::uint32_t slot, float x, float y, float d) {
    if (const auto* p = draw.Face(slot)) {
        Disc(c, x, y, d / 2 + std::max(3.f, d * .04f), White); // seen when the card is yellow
        c.Portrait(*p, x, y, d, 118.5f, 138, 177);             // nearer than the list's own disc, 236 wide (ours)
        return;
    }
    const auto unseen = draw.Art().FacePicture(nullptr, GameArt::RingWhite, d);
    c.Lay(unseen, int(std::lround(x - float(unseen.width) / 2)), int(std::lround(y - float(unseen.height) / 2)));
}
// A room in a frame of its own shape, w x h, cut to fill it: its picture has a clear margin of ten pixels.
void RoomOn(const PageDraw& draw, GameArt::Canvas& c, const Thing& t, float cx, float cy, float w, float h, float round) {
    const auto icon = t.icon.empty() ? nullptr : draw.Icons()(t.icon, 300);
    if (!icon)
        return;
    int x0 = int(icon->width), y0 = int(icon->height), x1 = -1, y1 = -1;
    for (int y = 0; y < int(icon->height); ++y)
        for (int x = 0; x < int(icon->width); ++x)
            if (icon->rgba[(std::size_t(y) * icon->width + std::size_t(x)) * 4 + 3] > 200)
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
    if (x1 - x0 < 40 || y1 - y0 < 40)
        return;
    const float sw = float(x1 - x0) - 6, sh = float(y1 - y0) - 6, k = std::min(sw / w, sh / h); // 3 px: its soft edge
    const float ox = float(x0) + 3 + (sw - w * k) / 2, oy = float(y0) + 3 + (sh - h * k) / 2;
    Spread(c, cx, cy, w, h, 0, 2, [&](float u, float v) {
        const float dx = std::max(0.f, std::abs(u - .5f) * w - w / 2 + round), dy = std::max(0.f, std::abs(v - .5f) * h - h / 2 + round);
        auto out = At(*icon, ox + u * w * k, oy + v * h * k);
        out.a *= std::clamp(round + .5f - std::hypot(dx, dy), 0.f, 1.f);
        return out;
    });
}
constexpr std::array<const char*, 16> TypeLabels{ // Resident::personality, as build_draw.cpp
    "Fuwafuwa", "Nikoniko", "Honwaka",  "Mattari", "Kirakira", "Gangan",   "Waiwai",   "Meramera",
    "Mojimoji", "Kicchiri", "Sin",      "Jikkuri", "Tekipaki", "Baribari", "Sabasaba", "Bassari"};

// Where things stand on each card: ours, all of it. A face, a name, and the box of what helps.
struct Place_ {
    float face_x, face_y, face, name_x, name_y, name_w, name;
    int name_lines;
    float x, y, w, h; // of what helps
};
constexpr std::array<Place_, 4> Places{{{190, 100, 160, 190, 204, 340, 34, 2, 30, 236, 320, 152},
                                        {99, 97, 158, 99, 218, 178, 30, 2, 196, 16, 176, 222},
                                        {58, 58, 92, 116, 139, 216, 26, 1, 112, 8, 112, 110}, // the name under both: long ones stay readable
                                        {50, 54, 84, 82, 129, 150, 26, 2, 106, 12, 54, 100}}};
// Alone on its card: nothing is known that helps.
constexpr std::array<Place_, 4> Alone{{{190, 170, 220, 190, 330, 340, 36, 2, 0, 0, 0, 0},
                                       {193, 106, 168, 193, 222, 350, 30, 1, 0, 0, 0, 0},
                                       {116, 62, 104, 116, 139, 216, 26, 1, 0, 0, 0, 0},
                                       {82, 56, 88, 82, 129, 150, 26, 2, 0, 0, 0, 0}}};
// A room is wide: the face smaller, the name under both.
constexpr std::array<Place_, 4> Rooms{{{190, 92, 150, 190, 192, 340, 32, 1, 30, 218, 320, 168},
                                       {76, 92, 112, 193, 218, 350, 30, 1, 146, 18, 224, 148},
                                       {46, 58, 68, 116, 139, 216, 26, 1, 92, 12, 130, 92},
                                       {46, 58, 68, 82, 142, 150, 26, 1, 92, 12, 60, 92}}};

std::optional<Picture> WhoArt(const PageDraw& draw, const Catalog& tables, Store store, Seat seat, const Card& card) {
    const auto& size = Seats[std::size_t(seat)];
    const auto at = std::size_t(seat);
    GameArt::Canvas c{draw.Art(), size.width, size.height};
    const auto& p = (card.alone ? Alone : store == Store::Interior ? Rooms : Places)[at];
    FaceOn(draw, c, card.slot, p.face_x, p.face_y, p.face);
    NameOn(c, card.name, p.name_x, p.name_y, p.name_w, p.name, p.name_lines);
    if (card.alone)
        return c.Finish();
    const float cx = p.x + p.w / 2, cy = p.y + p.h / 2;
    if (store == Store::Food) {
        // The stomach over the dishes they like. Without it, the dishes keep their place.
        constexpr std::array<std::size_t, 4> Most{3, 3, 2, 0};
        constexpr std::array<float, 4> Dish{74, 84, 50, 0}, Full{80, 118, 64, 58}, Only{150, 148, 104, 58}, Little{24, 24, 20, 0};
        const auto n = std::min(card.foods.size(), Most[at]);
        const bool both = n > 0;
        if (card.fullness) {
            const float d = both ? Full[at] : Only[at];
            const float y = seat == Seat::Tiny ? p.y + 30 : seat == Seat::Large && both ? p.y + 40 : both ? p.y + d / 2 + 2 : cy;
            draw.Art().Stomach(c, cx, y, *card.fullness, d / 94);
        }
        if (both) {
            const float q = std::min(Dish[at], (p.w + 8 - 4 * float(n - 1)) / float(n)), step = q + 4, y = p.y + p.h - q / 2 - 2;
            const float left = cx - step * float(n - 1) / 2;
            for (std::size_t i = 0; i < n; ++i)
                Worn(draw, c, ThingAt(tables, Shelf::Food, card.foods[i], 0), left + step * float(i), y, q, q);
            // On the side of the dish that the stomach does not reach.
            LittleHeart(draw, c, left - q / 2 + 5, seat == Seat::Medium ? y - q / 2 + 3 : y + q / 2 - 7, Little[at]);
        }
    } else if (store == Store::Clothes) {
        const auto most = std::min<std::size_t>(card.pieces.size(), seat == Seat::Tiny ? 1 : seat == Seat::Small ? 2 : 4);
        const auto lay = [&](std::size_t i, float x, float y, float w, float h) {
            const auto& g = card.pieces[i];
            Worn(draw, c, ThingAt(tables, g.shelf, g.hash, g.color), x, y, w, h, g.shelf == Shelf::Coordinate);
        };
        if (most == 1) {
            lay(0, cx, seat == Seat::Tiny ? p.face_y : cy, p.w, seat == Seat::Tiny ? 60 : p.h);
        } else if (seat == Seat::Large) { // side by side
            const float body = p.w * (most == 2 ? .56f : .44f), w = (p.w - body) / float(most - 1);
            lay(0, p.x + body / 2, cy, body - 10, p.h);
            for (std::size_t i = 1; i < most; ++i)
                lay(i, p.x + body + w * (float(i) - .5f), cy + p.h * .06f, w - 12, p.h * .8f);
        } else if (seat == Seat::Small) { // side by side: the legs are tall
            lay(0, p.x + 33, cy, 66, p.h);
            lay(1, p.x + p.w - 21, cy, 42, p.h * .9f);
        } else if (most == 2) {
            const bool beside = card.pieces[0].category == 0 && card.pieces[1].category == 0; // two outfits: tall
            for (std::size_t i = 0; i < most; ++i)
                beside ? lay(i, p.x + p.w * (.25f + .5f * float(i)), cy, p.w / 2 - 6, p.h)
                       : lay(i, cx, p.y + p.h * (.25f + .5f * float(i)), p.w, p.h / 2 - 8);
        } else { // the body large, over what goes with it
            lay(0, cx, p.y + p.h * .29f, p.w, p.h * .58f - 6);
            const float w = p.w / float(most - 1);
            for (std::size_t i = 1; i < most; ++i)
                lay(i, p.x + w * (float(i) - .5f), p.y + p.h * .8f, w - 8, p.h * .4f - 4);
        }
    } else if (card.room) {
        RoomOn(draw, c, ThingAt(tables, Shelf::RoomStyle, *card.room, 0), cx, cy, p.w, p.h, seat == Seat::Small ? 14.f : 20.f);
    } else if (card.facade && *card.facade < TypeLabels.size()) {
        Thing house{nullptr, std::nullopt, std::nullopt, std::string("Icon/HouseOneRoom_") + TypeLabels[*card.facade] + ".bntx.zs"};
        Worn(draw, c, house, cx, cy, p.w, p.h);
    }
    return c.Finish();
}

} // namespace

const std::vector<Picture>* Artist::Kept(const PageDraw& draw, const std::string& layout, const std::vector<std::string>& names) {
    const std::string key = layout + "/" + names.front();
    auto it = kept_.find(key);
    if (it == kept_.end()) {
        auto read = LayoutPictures(draw.Rom(), layout, names, draw.Astc());
        if (!read)
            return nullptr;
        it = kept_.emplace(key, std::move(*read)).first;
    }
    return &it->second;
}

// Menu_ItemListTum_00 in a shop: the thing and, under it, its price on the shop's own tag (frames of
// Variation: 0 food, 2 treasures, 3 room styles, 4 clothes, 5 building).
std::optional<Picture> Artist::Tile(const PageDraw& draw, Store store, const GoodKey& good) {
    const auto tables = draw.Tables();
    const auto* item = tables ? tables->Find(good.shelf, good.hash) : nullptr;
    if (!item)
        return std::nullopt;
    const auto& grid = Grids[GridOf(store)];
    GameArt::Canvas c{draw.Art(), grid.width, grid.height};
    const float cx = float(grid.width) / 2;
    const float body = float(grid.height) - (store == Store::Interior ? 0.f : float(TileName));
    if (store != Store::Interior && item->name) { // under the thing and its price: which one it is (ours)
        const auto lines = c.Lines(ShownName(*item->name).value_or(""), .42f, float(grid.width) - 16, 2);
        for (std::size_t i = 0; i < lines.size(); ++i)
            c.Text(cx, body + (lines.size() > 1 ? 9 + 22 * float(i) : 16.f), lines[i], {.42f, Ink}, 1, float(grid.width) - 16);
    }
    const Thing thing{item, std::nullopt, std::nullopt, IconPath(*item, item->by_color ? std::optional{good.color} : std::nullopt).value_or("")};
    const auto price = PriceOf(*item, good);
    if (store == Store::Clothes) // an outfit has no price: the whole cell
        Worn(draw, c, thing, cx, price ? float(grid.icon) / 2 : body / 2, float(grid.width) - 28,
             price ? float(grid.icon) : body - 10);
    else
        Icon(draw, c, thing, cx, float(grid.icon) / 2, grid.icon);
    if (!price)
        return c.Finish();
    const bool food = store == Store::Food, building = store == Store::Building;
    const char* name = store == Store::Interior   ? "ShopTag_House00^w"
                       : store == Store::Treasure ? "ShopTag_Treasure00^w"
                       : building                 ? "ShopTag_Building00^w"
                                                  : "ShopTag_Clothes00^w";
    const auto* tag = Kept(draw, "Menu_ItemListTum_00",
                           food ? std::vector<std::string>{"ShopTag_Wht00^w", "ShopTag_Wht01^w", "ShopTag_Wht02^w"}
                                : std::vector<std::string>{name});
    const bool tall = food || building;
    const float w = food ? 200.f : 168.f, h = tall ? 64.f : 46.f, y = float(grid.icon) + (tall ? 36.f : 30.f);
    const Material paper{building ? Raw(25, 25, 25) : Raw(75, 75, 75), building ? Raw(239, 234, 229) : Raw(240, 229, 217)};
    if (tag)
        Tag(c, (*tag)[0], food ? &(*tag)[1] : nullptr, food ? &(*tag)[2] : nullptr, cx - w / 2, y - h / 2, w, h,
            food ? nullptr : &paper);
    c.Text(cx, y + (building ? 4.f : food ? -6.f : -4.f), PriceText(*price), {food ? .72f : .62f, Raw(10, 10, 10)}, 1, w - 28); // T_Price_00
    return c.Finish();
}

std::optional<Picture> Artist::Who(const PageDraw& draw, Store store, Seat seat, const Card& card) {
    const auto tables = draw.Tables();
    return tables ? WhoArt(draw, *tables, store, seat, card) : std::nullopt;
}

std::optional<Picture> Artist::Tip(const PageDraw& draw, const std::string& good, int& width) {
    const auto tables = draw.Tables();
    const auto thing = tables ? ThingOf(*tables, good) : std::nullopt;
    if (!thing || !thing->name)
        return std::nullopt;
    GameArt::Canvas c{draw.Art(), TipWidth, TipHeight};
    constexpr float Size = 32, Round = 29;
    const float w = std::min(c.Width(*thing->name, Size) + 56, float(TipWidth - 8)), x0 = (TipWidth - w) / 2;
    const auto pill = [&](float down, const Colour& colour) {
        c.Paint(x0 - 1, down, w + 2, 2 * Round + 2, [&](float x, float y, Colour& out) {
            out = colour;
            const float dx = std::max(0.f, std::abs(x - TipWidth / 2.f) - w / 2 + Round);
            return std::clamp(Round + .5f - std::hypot(dx, y - down - Round - 1), 0.f, 1.f);
        });
    };
    pill(5, Raw(0, 0, 0, 50));
    pill(0, White);
    c.Text(TipWidth / 2.f, Round + 1, *thing->name, {Size / 48, Ink}, 1, w - 40);
    width = int(std::ceil(w));
    return c.Finish();
}

std::optional<Picture> Artist::Draw(const PageDraw& draw, const std::string& rest) {
    const auto parts = Split(rest, ':');
    const std::string_view word = parts[0];
    const auto from = [&](std::size_t part) { // the text from its part-th word on
        std::size_t at = 0;
        for (std::size_t i = 0; i < part && i < parts.size(); ++i)
            at += parts[i].size() + 1;
        return std::string_view{rest}.substr(std::min(rest.size(), at));
    };
    const auto store = parts.size() > 1 ? Number(parts[1]) : std::nullopt;
    const Look* look = store && *store >= 0 && std::size_t(*store) < StoreCount ? &Looks[std::size_t(*store)] : nullptr;
    const auto& art = draw.Art();

    if (word == "paper" && look)
        return Paper(draw, *look);
    if ((word == "head" || word == "foot") && look)
        return Band(draw, *look, word == "foot");
    if (word == "rise" && look)
        return Band(draw, *look, true, RiseHeight);
    if (word == "seat" && store && parts.size() == 3)
        return White_(draw, *store, parts[2] == "1");
    if (word == "mark" && store && parts.size() == 3) {
        const auto mark = Number(parts[2]);
        return mark && *mark > 0 && *mark <= int(Mark::Bad) ? MarkArt(draw, *store, Mark(*mark)) : std::nullopt;
    }
    if (word == "tail") { // BtnBalloon_CS^s, the point of the bubble
        const auto tail = LayoutMasks(draw.Rom(), "Button_PhotoMii_00", {"BtnBalloon_CS^s"});
        if (!tail)
            return std::nullopt;
        GameArt::Canvas c{art, TailWidth, TailHeight};
        Place(c, tail->front(), TailWidth / 2.f, TailHeight / 2.f, TailWidth, TailHeight, White);
        return c.Finish();
    }
    if (word == "save") { // XmenuIconSave^w of the menu of the island: what is shown is of the last save
        const auto icon = LayoutPictures(draw.Rom(), "Island_Menu_00", {"XmenuIconSave^w"}, draw.Astc());
        if (!icon)
            return std::nullopt;
        GameArt::Canvas c{art, SaveSide, SaveSide};
        Place(c, icon->front(), SaveSide / 2.f, SaveSide / 2.f, SaveSide, SaveSide);
        return c.Finish();
    }
    if (word == "cat" && look && parts.size() == 4) {
        const auto category = Number(parts[2]);
        return category ? Button(draw, *look, *category, parts[3] == "on") : std::nullopt;
    }
    if (word == "build") { // the way to the building page, with the sign the map has for it
        const auto icon = LayoutPictures(draw.Rom(), "Button_IEBbuild_00", {"IconBuild^w"}, draw.Astc(), 80);
        return icon ? art.IconButton(icon->front()) : std::nullopt;
    }
    if (word == "rule" && look) {
        const auto line = LayoutMasks(draw.Rom(), "Menu_ShopClothes_00", {"DottedLineRough^s"});
        if (!line)
            return std::nullopt;
        GameArt::Canvas c{art, RuleWidth, RuleHeight};
        const auto& m = line->front();
        const float k = float(m.height) / 10;
        c.Paint(0, float(RuleHeight) / 2 - 5, RuleWidth, 10, [&](float x, float y, Colour& out) {
            out = look->rule;
            return Tiled(m, x * k, (y - float(RuleHeight) / 2 + 5) * k);
        });
        return c.Finish();
    }
    if (word == "have" && store && *store > 0) { // N_ShopHave_00: 48 x 48, its shadow 1 px right and 2 down
        const auto base = LayoutMasks(draw.Rom(), "Menu_ItemListTum_00", {"HaveNumBase^s"});
        if (!base)
            return std::nullopt;
        GameArt::Canvas c{art, HaveSide, HaveSide};
        c.Box(base->front(), 4 + 1, 3 + 2, 48, 48, Raw(0, 0, 0, 50));
        c.Box(base->front(), 4, 3, 48, 48, White);
        c.Text(28, 25, std::to_string(*store), {.5f, Raw(10, 19, 51)}, 1, 42);
        return c.Finish();
    }
    if (word == "new") { // Common_New_00: T_New_00 in (250,30,0), outlined in white
        auto text = GameWord(draw, "Menu_ShopFood_00/T_CommonNew_00");
        if (!text)
            text = GameWord(draw, "Menu_ShopClothes_00/T_CommonNew_00");
        if (!text)
            return std::nullopt;
        GameArt::Canvas c{art, NewWidth, NewHeight};
        c.Text(NewWidth / 2.f, NewHeight / 2.f, *text, {.54f, Raw(250, 30, 0), White}, 1, NewWidth - 16);
        return c.Finish();
    }
    if (word == "title") { // Menu_TodayItemBtn_00: the word over what the clothes shop has today
        const auto text = GameWord(draw, "Menu_ShopClothes_00/L_Today_00-T_TodaysItem_00");
        if (!text)
            return std::nullopt;
        GameArt::Canvas c{art, OfferTitleWidth, OfferTitleHeight};
        c.Text(OfferTitleWidth / 2.f, OfferTitleHeight / 2.f, *text, {.86f, Ink, White}, 1, OfferTitleWidth - 20);
        return c.Finish();
    }
    if (word == "goods") { // the shop of the player's own creations: what the game says of it
        const auto text = GameWord(draw, "Menu_ShopGoods_00/GuideAfterUnlock");
        if (!text)
            return std::nullopt;
        GameArt::Canvas c{art, GuideWidth, GuideHeight};
        const auto lines = Split(*text, '\n');
        for (std::size_t i = 0; i < lines.size() && i < 3; ++i)
            c.Text(GuideWidth / 2.f, GuideHeight / 2.f + 56 * (float(i) - float(std::min<std::size_t>(lines.size(), 3) - 1) / 2),
                   std::string{lines[i]}, {.66f, Raw(10, 19, 51)}, 1, GuideWidth - 20);
        return c.Finish();
    }

    const auto tables = draw.Tables();
    if (!tables)
        return std::nullopt;
    if (word == "flyer")
        return Flyer(draw, *tables, from(1));
    if (word == "week")
        return Week(draw, *tables, from(1));
    if (word == "tile" && look) {
        const auto good = ParseGood(from(2));
        return good ? Tile(draw, Store(*store), *good) : std::nullopt;
    }
    if (word == "ware" && store) {
        const auto good = ParseGood(from(2));
        const auto thing = ThingOf(*tables, from(2));
        if (!good || !thing)
            return std::nullopt;
        const bool room = good->shelf == Shelf::RoomStyle;
        GameArt::Canvas c{art, room ? WareWide : WareSide, WareSide};
        const float w = float(c.w), h = float(c.h);
        if (room)
            RoomOn(draw, c, *thing, w / 2, h / 2, w - 20, h - 20, 22);
        else
            Worn(draw, c, *thing, w / 2, h / 2, w - 22, h - 22);
        if (*store) // what this one hates
            for (auto& px : c.px)
                px = {px.r * .4f, px.g * .4f, px.b * .4f, px.a * .4f};
        return c.Finish();
    }
    if (word == "offer") {
        const auto thing = ThingOf(*tables, from(1));
        const auto* label = Kept(draw, "Button_ClothesToday_00", {"ShopClothesLabel^w"});
        return thing && label ? std::optional{Offer(draw, label->front(), *thing)} : std::nullopt;
    }
    if (word == "card" && store) {
        const auto good = ParseGood(from(2));
        const auto thing = ThingOf(*tables, from(2));
        if (!good || !thing)
            return std::nullopt;
        OwnedItem item;
        item.shelf = ItemsShelf(good->shelf);
        item.name = thing->name;
        if (thing->item->caption)
            item.caption = ShownCaption(*thing->item->caption);
        item.icon = thing->icon;
        item.count = std::max(0, *store); // 0: no bubble, as the shop does
        item.price = PriceOf(*thing->item, *good);
        return art.ItemCard(item, draw.Icons(), {});
    }
    return std::nullopt;
}

} // namespace tlc::shop
