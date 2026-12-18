// SPDX-License-Identifier: GPL-3.0-or-later
#include "screen_context.h"

#include "draw_sight.h" // [DESSIN]
#include "mii_sight.h"  // [MII]

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <optional>

namespace tlc {
namespace {

struct Rgb {
    int r, g, b;
};
constexpr Rgb Hex(unsigned v) {
    return {int(v >> 16 & 255), int(v >> 8 & 255), int(v & 255)};
}

// ---- THE TABLE: every colour, place and tolerance ----------------------------------------------------
// sRGB, as the host gives the game's picture. A screenshot taken by adb is NOT: it carries the panel's
// Display P3 profile (#FFC100 is written 245,195,67 there) and must be converted before it is compared.
// "Captures": measured on real screens. "Files": read in the layouts, never seen on a screen.

constexpr int Paper = 4;   // per channel, around the line between a paper's two tones (captures: 3). No more:
                           // two papers of shops are 4.2 apart
constexpr int Flat = 6;    // plain yellow, white (captures)
constexpr int Overlay = 10; // what stands over the 3D scene (files)

constexpr Rgb Yellow = Hex(0xFFC100), TileDisc = Hex(0xFFD05A);       // captures
constexpr Rgb WaveDark = Hex(0xFFDA78), WaveLight = Hex(0xFFD15A);    // captures
constexpr Rgb CreamDark = Hex(0xFFF3CD), CreamLight = Hex(0xFFEEBB);  // captures
constexpr Rgb White{255, 255, 255};

// Files: Menu_ShopFade_00_TypeShop. Captures: food and building.
constexpr std::array<std::array<Rgb, 2>, 8> Splashes{{{Hex(0xFFA800), Hex(0xFFB122)},
                                                      {Hex(0xABC4F7), Hex(0xB9CDFA)},
                                                      {Hex(0xA7CA00), Hex(0xACD026)},
                                                      {Hex(0xE2DAD1), Hex(0xEAE0D6)},
                                                      {Hex(0x698245), Hex(0x768E55)},
                                                      {Hex(0xFF9494), Hex(0xFF9F9F)},
                                                      {Hex(0x00E8D6), Hex(0x00F4DD)},
                                                      {Hex(0xFF794B), Hex(0xFF835C)}}};
// A shop is three things at once: the band of its categories (Menu_ShopTop_00, in the tones of its splash),
// its paper (Menu_Shop*_00 / P_BG_00, black and white of the material) and its wallet. Captures: food,
// clothes, interior, building. Files: goods, treasure.
struct ShopSign {
    Screen screen;
    Splash band;
    Rgb dark, light;
    bool high; // the buy-back shop has its wallet at the top
};
constexpr std::array<ShopSign, 6> Shops{{
    {Screen::ShopFood, Splash::Food, Hex(0xFFE5B9), Hex(0xFDDEAA), false},
    {Screen::ShopClothes, Splash::Clothes, Hex(0xECF3F5), Hex(0xE7F0F3), false},
    {Screen::ShopInterior, Splash::Interior, Hex(0xF1E8E1), Hex(0xEEE2D8), false},
    {Screen::ShopGoods, Splash::Goods, Hex(0xFDEDDD), Hex(0xF9E8D6), false},
    {Screen::ShopBuilding, Splash::Building, Hex(0xEEE5CE), Hex(0xEBDFC5), false},
    {Screen::ShopTreasure, Splash::Treasure, Hex(0xEDEAD8), Hex(0xE7E2CD), true},
}};
// Captures. The band above its buttons and the shopkeeper's bubble (from y 24); the paper in the right
// margin, beside the shopkeeper, the goods, the bubble and the buy-back shop's slider (x 1888 to 1896).
constexpr int BandTop = 4, BandBottom = 14;
constexpr int MarginLeft = 1900, MarginRight = 1914, MarginTop = 240, MarginBottom = 600;
// Captures: Common_Money_00, 370 x 68 at (1704, 1014); files: at (1704, 66) in the buy-back shop. Black at 200 of 255
// over anything: never lighter than sRGB 128 (linear blend over white). Its icon, 40 x 40, is white.
constexpr int WalletDark = 136, WalletLight = 240;
constexpr int WalletLow = 1014, WalletHigh = 66;

// Captures: Button_IEFix_00 in Island_Edit_01, 412 x 115 at (235, 62); no other layout has it. At rest
// #FF8000; files: towards red while it is pressed.
constexpr Rgb EndRest = Hex(0xFF8000), EndPressed = Hex(0xFF2E00);
// Files: Island_Edit_01 / W_NameBase_*, 128 high with its clear edge, by the frames of _VariationType, which
// also move it (N_TypeName_00, ty 465 or 440); then the mode's bar. Captures: the cream one, seen from y 48 to 150.
struct NameSign {
    Rgb colour;
    int y; // its centre
};
constexpr std::array<NameSign, 5> NameBars{{{Hex(0x32B822), 75}, {Hex(0xFFF3CD), 100}, {Hex(0xF9D00D), 100},
                                            {Hex(0xFA5A95), 75}, {Hex(0x009BEA), 75}}};
// Captures: Island_Edit_01 / N_KeyGrp_00 / L_ButtonCameraChange, white on a dark band: the one key of building
// that every frame of _VariationKey keeps, object in hand or not; no other layout has it (Button_IEKeyIcon_00).
// The band: black at 150 of 255, so never lighter than sRGB 171 (captures: 123).
constexpr int KeyWhite = 235, KeyDark = 176;
// Captures: the drawer of elements (Menu_Item_00, N_Build_00), over the island without any of the signs above.
// Its L and R stand on each side of eight categories, where no other drawer of that layout has them (food,
// clothes, goods, house: other widths). Opaque navy, letters in cream. "Show all" makes it a page: the same L and
// R, 628 higher, on cream all over.
constexpr Rgb KeyNavy = Hex(0x002240);
constexpr int PageRise = 628;
// Captures: the scrolls in the four corners of the encyclopedia, on a cream of its own.
constexpr Rgb Scroll = Hex(0xF5E2A5);

// [NEWS] The studio (Event_News_00): its desk and floor, where neither the presenter, the banner of the bottom nor the
// title of the news ever stand. Its three pictures, read in the files; the closer one is 2120 wide and is seen at two
// places (P_BGBack_02, tx 100 then -50). Captures: the one from the front, the closer one at 100.
struct Dab {
    int x, y;
    Rgb colour;
};
constexpr int Studio = 10, StudioEnough = 10; // per channel; so many of the 16 (captures: 16 and 12; elsewhere 3 at most)
constexpr std::array<std::array<Dab, 16>, 4> Studios{{
    // NewsBGBack_01, from the front
    {{{16, 698, {0, 65, 186}}, {1554, 722, {208, 229, 244}}, {1900, 1032, {0, 42, 96}}, {152, 714, {145, 183, 211}},
     {1764, 840, {52, 174, 214}}, {152, 1058, {0, 28, 96}}, {1892, 704, {0, 69, 189}}, {1876, 672, {139, 171, 211}},
     {24, 1058, {0, 44, 153}}, {1250, 738, {175, 221, 255}}, {32, 906, {0, 44, 222}}, {1626, 706, {165, 201, 225}},
     {80, 722, {0, 79, 225}}, {152, 906, {0, 31, 126}}, {16, 954, {0, 44, 186}}, {1796, 856, {0, 28, 76}}}},
    // NewsBGBack_02, at 100, then at -50
    {{{1000, 700, {200, 233, 252}}, {1900, 1056, {0, 38, 84}}, {1900, 568, {49, 212, 231}}, {1852, 672, {5, 70, 228}},
     {1632, 756, {137, 178, 206}}, {1772, 560, {33, 138, 236}}, {1860, 688, {82, 110, 165}}, {1764, 832, {0, 71, 178}},
     {1852, 888, {51, 174, 214}}, {1344, 756, {173, 203, 222}}, {1744, 756, {90, 166, 208}}, {1152, 756, {173, 216, 247}},
     {1712, 676, {109, 134, 181}}, {1688, 660, {13, 94, 236}}, {1312, 668, {203, 228, 244}}, {1900, 736, {0, 86, 198}}}},
    {{{1000, 708, {194, 229, 249}}, {1900, 1056, {0, 83, 142}}, {1788, 568, {43, 231, 231}}, {1536, 660, {13, 94, 236}},
     {1520, 756, {126, 174, 206}}, {1868, 704, {76, 104, 162}}, {1764, 864, {51, 174, 214}}, {1852, 736, {0, 82, 189}},
     {1764, 896, {0, 38, 87}}, {1876, 568, {13, 128, 230}}, {1464, 692, {175, 202, 228}}, {1900, 608, {8, 78, 228}},
     {1560, 676, {112, 135, 181}}, {1860, 848, {0, 58, 117}}, {1192, 732, {172, 213, 244}}, {1592, 756, {93, 165, 209}}}},
    // NewsBGBack_00, from the side
    {{{16, 560, {54, 97, 145}}, {1884, 648, {192, 213, 231}}, {1764, 832, {10, 17, 51}}, {1892, 1032, {18, 70, 162}},
     {876, 790, {38, 57, 98}}, {104, 760, {137, 171, 222}}, {56, 744, {24, 32, 183}}, {1764, 624, {24, 40, 107}},
     {444, 790, {33, 65, 140}}, {152, 944, {82, 128, 181}}, {16, 752, {24, 40, 132}}, {1892, 680, {152, 182, 214}},
     {152, 1008, {51, 91, 148}}, {136, 600, {74, 113, 173}}, {1820, 776, {29, 86, 173}}, {56, 848, {109, 152, 206}}}},
}};
// Captures: the strip over a report (Event_NewsTelop_00 / N_ContentTelop_00): white, around the logo that turns, then
// its blue shadow under it. Its right end follows the title: only its left is looked at.
constexpr Rgb StripTop = Hex(0x0058FC), StripLow = Hex(0x0046F0);

// ------------------------------------------------------------------------------------------------------

struct Point {
    int x, y;
};

class Eye {
public:
    explicit Eye(const ScreenView& v) : rgba_{v.rgba}, step_{v.step}, row_{ScreenWidth / v.step} {}
    Rgb At(int x, int y) const { // the even pixel at or before it
        const auto* p = rgba_ + (std::size_t((y & ~1) / step_) * std::size_t(row_) + std::size_t((x & ~1) / step_)) * 4;
        return {p[0], p[1], p[2]};
    }
    // Points of a grid, both ends in, whose colour passes.
    template <class F>
    int Count(int x0, int x1, int nx, int y0, int y1, int ny, F pass) const {
        int n = 0;
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i)
                n += pass(At(x0 + (x1 - x0) * i / std::max(1, nx - 1), y0 + (y1 - y0) * j / std::max(1, ny - 1)));
        return n;
    }

private:
    const std::uint8_t* rgba_;
    int step_, row_;
};

template <std::size_t N, class F>
int CountAt(const Eye& eye, const std::array<Point, N>& points, F pass, int rise = 0) {
    int n = 0;
    for (const auto& p : points)
        n += pass(eye.At(p.x, p.y - rise));
    return n;
}

// On the line between two tones: a printed paper and the smooth edges of its print.
auto Between(Rgb a, Rgb b, int tolerance) {
    return [=](Rgb c) {
        const double d[3]{double(b.r - a.r), double(b.g - a.g), double(b.b - a.b)};
        const double n = d[0] * d[0] + d[1] * d[1] + d[2] * d[2];
        double k = n > 0 ? ((c.r - a.r) * d[0] + (c.g - a.g) * d[1] + (c.b - a.b) * d[2]) / n : 0;
        k = std::clamp(k, 0.0, 1.0);
        return std::abs(c.r - a.r - k * d[0]) <= tolerance && std::abs(c.g - a.g - k * d[1]) <= tolerance &&
               std::abs(c.b - a.b - k * d[2]) <= tolerance;
    };
}
auto Near(Rgb a, int tolerance) {
    return [=](Rgb c) {
        return std::abs(c.r - a.r) <= tolerance && std::abs(c.g - a.g) <= tolerance && std::abs(c.b - a.b) <= tolerance;
    };
}

bool Wallet(const Eye& eye, bool high) {
    const int y = high ? WalletHigh : WalletLow;
    const auto dark = [](Rgb c) { return std::max({c.r, c.g, c.b}) <= WalletDark; };
    const auto light = [](Rgb c) { return std::min({c.r, c.g, c.b}) >= WalletLight; };
    // Above and below its number, then its icon.
    return eye.Count(1556, 1850, 8, y - 30, y + 28, 2, dark) >= 14 && eye.Count(1540, 1572, 9, y - 16, y + 16, 9, light) >= 6;
}

bool CameraKey(const Eye& eye) {
    static constexpr std::array<Point, 6> Icon{{{1848, 42}, {1854, 48}, {1812, 78}, {1824, 78}, {1812, 84}, {1824, 84}}};
    static constexpr std::array<Point, 12> Band{{{1752, 36}, {1752, 54}, {1752, 72}, {1752, 90}, {1806, 48}, {1806, 60},
                                                 {1836, 64}, {1806, 90}, {1866, 54}, {1866, 72}, {1866, 84}, {1854, 90}}};
    return CountAt(eye, Icon, [](Rgb c) { return std::min({c.r, c.g, c.b}) >= KeyWhite; }) == 6 &&
           CountAt(eye, Band, [](Rgb c) { return std::max({c.r, c.g, c.b}) <= KeyDark; }) >= 11;
}
// [NEWS]
bool NewsStudio(const Eye& eye) {
    return std::ranges::any_of(Studios, [&](const auto& dabs) {
        return std::ranges::count_if(dabs, [&](const Dab& d) { return Near(d.colour, Studio)(eye.At(d.x, d.y)); }) >= StudioEnough;
    });
}
bool NewsStrip(const Eye& eye) {
    const auto white = Near(White, Flat);
    return eye.Count(64, 230, 8, 138, 142, 2, white) >= 15 && eye.Count(38, 80, 4, 36, 38, 2, white) >= 7 &&
           eye.Count(90, 230, 8, 150, 156, 2, Between(StripTop, StripLow, Overlay)) >= 15;
}
// The bottom of a cream drawer, under what it offers.
bool CreamFoot(const Eye& eye) {
    return eye.Count(10, 1910, 8, 1058, 1076, 2, Between(CreamDark, CreamLight, Paper)) >= 14;
}
bool ElementsDrawer(const Eye& eye, int rise = 0) {
    static constexpr std::array<Point, 11> Plates{{{474, 716}, {474, 704}, {496, 704}, {504, 712}, {504, 722}, {490, 700},
                                                   {1416, 708}, {1416, 722}, {1430, 700}, {1444, 710}, {1444, 722}}};
    static constexpr std::array<Point, 3> Letters{{{484, 722}, {490, 722}, {1426, 716}}};
    return CreamFoot(eye) && CountAt(eye, Plates, Near(KeyNavy, Overlay), rise) >= 10 &&
           CountAt(eye, Letters, [](Rgb c) { return std::min({c.r, c.g, c.b}) >= 170; }, rise) == 3;
}
bool Encyclopedia(const Eye& eye) {
    static constexpr std::array<Point, 12> Scrolls{{{30, 26}, {138, 18}, {40, 182}, {1776, 16}, {1886, 116}, {1864, 184},
                                                    {30, 894}, {48, 1024}, {138, 1056}, {1862, 910}, {1876, 980}, {1746, 1054}}};
    return CountAt(eye, Scrolls, Near(Scroll, Paper)) >= 11;
}
// Captures: the two discs facing a resident (Y, the card; X, a gift), each with its drawing. The same pixels in every
// room, outside and during speech. Some px inside their edge: what is around them may have any colour, cream too.
bool TouchDiscs(const Eye& eye) {
    static constexpr std::array<Point, 20> Discs{{{1592, 902}, {1572, 906}, {1540, 938}, {1530, 970}, {1530, 990},
                                                  {1660, 960}, {1660, 990}, {1648, 1014}, {1580, 1036}, {1604, 1038},
                                                  {1800, 890}, {1750, 904}, {1732, 936}, {1726, 970}, {1730, 994},
                                                  {1870, 936}, {1870, 970}, {1856, 1008}, {1780, 1036}, {1818, 1034}}};
    static constexpr std::array<Point, 8> Drawings{{{1544, 1012}, {1562, 1012}, {1598, 950}, {1598, 974},
                                                    {1746, 1008}, {1766, 1008}, {1756, 1020}, {1770, 942}}};
    return CountAt(eye, Discs, Between(CreamDark, CreamLight, Paper)) >= 18 &&
           CountAt(eye, Drawings, Near(KeyNavy, Overlay)) >= 7;
}

bool EndButton(const Eye& eye) {
    const auto orange = Between(EndRest, EndPressed, Overlay);
    static constexpr std::array<Point, 5> Around{{{60, 4}, {236, 4}, {400, 4}, {470, 62}, {490, 40}}};
    return eye.Count(110, 400, 8, 38, 86, 2, orange) >= 14 && CountAt(eye, Around, Between(EndRest, EndPressed, 14)) <= 1;
}
bool HasNameBar(const Eye& eye) {
    return std::ranges::any_of(NameBars, [&](const NameSign& s) {
        const auto tone = Near(s.colour, Overlay);
        return eye.Count(60, 420, 8, s.y - 45, s.y + 41, 2, tone) >= 13 && eye.Count(60, 250, 2, s.y - 73, s.y + 91, 2, tone) == 0;
    });
}

// The menus on the game's yellow.
std::optional<Screen> YellowScreen(const Eye& eye) {
    const auto yellow = Near(Yellow, Flat);
    static constexpr std::array<Point, 6> Ground{{{60, 700}, {1860, 700}, {960, 600}, {20, 20}, {1900, 20}, {960, 30}}};
    static constexpr std::array<Point, 4> Corners{{{20, 20}, {1900, 20}, {20, 1060}, {1900, 1060}}};
    const auto all = [&] { return eye.Count(30, 1890, 9, 20, 1060, 7, yellow); };
    if (CountAt(eye, Ground, yellow) == 6) {
        if (eye.Count(700, 1880, 10, 925, 965, 2, Between(WaveDark, WaveLight, Flat)) >= 16) {
            // The light disc around the first resident, not chosen by the hand, and no second row (captures).
            static constexpr std::array<Point, 5> Disc{{{145, 301}, {145, 280}, {145, 320}, {145, 260}, {145, 340}}};
            const bool list = CountAt(eye, Disc, Near(TileDisc, Flat)) == 5 && eye.Count(230, 1690, 2, 540, 540, 1, yellow) == 2;
            return list ? Screen::Residents : Screen::YellowMenu;
        }
        return all() >= 60 ? Screen::Wipe : Screen::YellowMenu;
    }
    if (CountAt(eye, Corners, yellow) == 4 && all() >= 40)
        return Screen::Wipe;
    if (eye.Count(1400, 1905, 3, 4, 1075, 2, yellow) >= 5 && eye.Count(1340, 1340, 1, 480, 1000, 5, yellow) >= 4 &&
        !yellow(eye.At(700, 540)))
        return Screen::XMenu;
    return std::nullopt;
}

} // namespace

Seen ScreenOf(const ScreenView& view) {
    const Eye eye{view};
    bool paper = false;
    for (const auto& s : Shops) {
        const auto& band = Splashes[std::size_t(s.band)];
        if (eye.Count(10, 1910, 16, BandTop, BandBottom, 2, Between(band[0], band[1], Paper)) < 28 ||
            eye.Count(MarginLeft, MarginRight, 3, MarginTop, MarginBottom, 7, Between(s.dark, s.light, Paper)) < 18)
            continue;
        if (Wallet(eye, s.high))
            return {s.screen};
        paper = true;
    }
    if (brush::SightOf(view, false).mode != brush::Mode::None) // [DESSIN]
        return {Screen::Drawing};
    if (mii::SightOf(view).mode != mii::Mode::None) // [MII] before the workshop, whose paper it has
        return {Screen::MiiEditor};
    for (std::size_t i = 0; i < Splashes.size(); ++i) {
        const auto tone = Between(Splashes[i][0], Splashes[i][1], Paper);
        if (eye.Count(40, 1880, 12, 60, 200, 3, tone) >= 30 && eye.Count(40, 1880, 12, 880, 1020, 3, tone) >= 30)
            return {Screen::Splash, Splash(i)};
    }
    if (paper)
        return {Screen::ShopPaper};
    if (const auto yellow = YellowScreen(eye))
        return {*yellow};
    const auto cream = Between(CreamDark, CreamLight, Paper);
    if (Encyclopedia(eye))
        return {Screen::Encyclopedia};
    if (ElementsDrawer(eye, PageRise))
        return {Screen::Building};
    if (eye.Count(130, 1900, 8, 12, 1070, 2, cream) >= 13)
        return {Screen::Workshop};
    // Over the 3D scene. The discs first: the card's heading beside them has many colours.
    if (TouchDiscs(eye))
        return {Screen::MiiTouch};
    if (NewsStudio(eye) || NewsStrip(eye)) // [NEWS] before building: a report may show anything
        return {Screen::News};
    // Nothing else has building's keys, its button nor its drawer.
    if (CameraKey(eye) || EndButton(eye) || ElementsDrawer(eye))
        return {Screen::Building};
    if (HasNameBar(eye))
        return {Screen::NameBar};
    // The white icon of the Miis and the bars of the menu's, with what is dark between them (captures).
    static constexpr std::array<Point, 10> Icons{{{1680, 950}, {1660, 975}, {1700, 985}, {1665, 958}, {1680, 1008},
                                                  {1800, 960}, {1830, 960}, {1800, 983}, {1830, 983}, {1820, 1006}}};
    static constexpr std::array<Point, 4> Holes{{{1800, 971}, {1830, 971}, {1815, 995}, {1830, 995}}};
    if (CountAt(eye, Icons, Near(White, Flat)) >= 9 && CountAt(eye, Holes, Near(White, 12)) == 0)
        return {Screen::Island};
    if (CreamFoot(eye) && !cream(eye.At(960, 300)))
        return {Screen::Drawer};
    return {};
}

bool InHouse(const ScreenView& view) {
    // Capture: the icon after the key B, a white house whose door is a hole, with an arrow going out. One capture has it,
    // none of 664 others nor 2,400 pictures of films.
    static constexpr std::array<Point, 9> House{{{136, 992}, {128, 1000}, {144, 1000}, {124, 1012}, {124, 1020}, {146, 1012}, {146, 1020},
                                                 {136, 1028}, {136, 1036}}};
    static constexpr std::array<Point, 8> Around{{{136, 1012}, {134, 1014}, {110, 1014}, {156, 1016}, {122, 1032}, {150, 1032}, {112, 994}, {152, 992}}};
    // With nothing in hand, the arrow that goes back; other screens have it too, none of them the icons of the island.
    static constexpr std::array<Point, 16> Back{{{62, 1010}, {62, 1016}, {72, 998}, {84, 998}, {80, 994}, {96, 1012}, {72, 1030}, {84, 1030},
                                                 {116, 1006}, {130, 1006}, {140, 1008}, {124, 1000}, {126, 998}, {150, 1016}, {152, 1018}, {142, 1030}}};
    static constexpr std::array<Point, 9> Beside{{{74, 1012}, {84, 1012}, {136, 1016}, {136, 1020}, {116, 1022}, {114, 994}, {142, 996}, {158, 1002}, {120, 1030}}};
    const Eye eye{view};
    const auto least = [](Rgb c) { return std::min({c.r, c.g, c.b}); };
    if (CountAt(eye, Back, [&](Rgb c) { return least(c) >= 232; }) >= 15 && CountAt(eye, Beside, [&](Rgb c) { return least(c) <= 226; }) >= 7)
        return true;
    return CountAt(eye, House, [&](Rgb c) { return least(c) >= 236; }) >= 8 && CountAt(eye, Around, [&](Rgb c) { return least(c) <= 226; }) == 8;
}

const char* ScreenName(Screen s) {
    static constexpr std::array<const char*, std::size_t(Screen::Count)> Names{
        "unknown",   "wipe",         "island",    "x-menu",     "residents", "yellow-menu",   "building",
        "name-bar",  "shop-food",    "shop-clothes", "shop-interior", "shop-goods", "shop-building", "shop-treasure",
        "shop-paper", "splash",      "workshop",  "mii",        "drawer",     "encyclopedia",  "news",          "mii-list", "drawing",
        "on-mii",    "carrying",     "menu-line", "gift-disc", "draw-aimed", "mii-editor"};
    return std::size_t(s) < Names.size() ? Names[std::size_t(s)] : "?";
}

} // namespace tlc
