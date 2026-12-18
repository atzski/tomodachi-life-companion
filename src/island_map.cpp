// SPDX-License-Identifier: GPL-3.0-or-later
#include "island_map.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <initializer_list>
#include <map>
#include <string>
#include <utility>

#include "creations.h"
#include "map_scene.h"
#include "zstd_decode.h"

namespace tlc {
namespace {

constexpr std::size_t MaxFile = 64 * 1024 * 1024;

// The 16 types, in the order of Resident::personality: labels of ReplaceMsg/Character.msbt, the
// same as game_art.cpp's Types. A house's icon is HouseOneRoom_<label> of its resident's type:
// the five houses of a real island have the colour of their resident's type on a capture of the
// game (docs/ASSETS.md).
constexpr std::array<const char*, 16> TypeLabels{
    "Fuwafuwa", "Nikoniko", "Honwaka",  "Mattari", "Kirakira", "Gangan",   "Waiwai",   "Meramera",
    "Mojimoji", "Kicchiri", "Sin",      "Jikkuri", "Tekipaki", "Baribari", "Sabasaba", "Bassari"};

// Sizes from the prototype of the research (carte.md §4 and §5.3, checked a second time): a
// building's icon is drawn span + 0.4 cells and 0.4 cells up, a decoration 1.3 cells (longer side).
constexpr float BuildingExtra = 0.4f, BuildingLift = 0.4f, DecorCells = 1.3f;
// Hidden: 114 weeds on a real island cover the map (carte.md §4); the game has them, we leave them out.
constexpr std::uint32_t Weed = Murmur3("ObjWeed");
constexpr std::uint32_t House = Murmur3("HouseOneRoom");
// An object whose icon is missing may have a "_Large" scene of 1920 x 1080 (FacilityFountainPark,
// the only one on a real island). Ours: we keep its arch and basin, (700, 87) to (1220, 720), on
// 3 cells.
constexpr int SceneWidth = 1920, SceneHeight = 1080;
constexpr int SceneX0 = 700, SceneY0 = 87, SceneX1 = 1220, SceneY1 = 720;
constexpr float SceneCells = 3;

// Island_HouseMiiFace_00, in the layout's units, y up from N_House: P_Line_00 (40 x 50, foot at
// -14), W_Balloon_01 (200 x 128 at 0.8 x 1, centre +72), P_MiiFace_00 (100 x 100, centre +75).
// Material colour (255, 246, 156, 180), linear, on BalloonFuwa^s and BalloonFuwaLine^s.
constexpr float LineFoot = -14, LineW = 40, LineH = 50, BalloonY = 72, BalloonW = 160, BalloonH = 128;
constexpr float FaceY = 75, FaceSize = 100;
constexpr float BalloonR = 1, BalloonG = 246.f / 255, BalloonB = 156.f / 255, BalloonA = 180.f / 255;
// Ours: the marker's scale on the map, in cells per unit of the layout (a balloon 2.9 cells wide).
constexpr float MarkerUnit = 1.f / 55;
// The top of a house, in cells above the middle of its cell: on the map of models (measured on its
// model), and on the quick map, where its icon ends.
constexpr float HouseTop = 3.4f, HouseIconTop = 2.1f;
// The resident's face in a portrait of the list, as on the rows (game_art.cpp Row).
constexpr float FaceU = 118.5f, FaceV = 145, FaceSpan = 176;
// The light shape behind an unseen face (#FFD05A), and the silhouette as on the sheet: 1.2 times
// the 70 x 100 mask in a disc of 236, its corner at (-42, -88) from the centre, ink at 40 / 255.
constexpr float BackR = 1, BackG = 0.6308f, BackB = 0.1022f;
constexpr float InkR = 0, InkG = 4.f / 255, InkB = 13.f / 255, SilhouetteA = 40.f / 255;

// ---- The ground (docs/DESIGN_SYSTEM.md §Carte). Every value marked "ours" is a choice of the
// companion, not a value of the game.

// What a floor is on the map. The sea and the shore are the floors Water and Seaside of FloorModel
// (IsLowland, no texture); other lowland floors (Beach) lie at the sea's level; land stands above
// it, behind a wall; Unknown is drawn hatched.
enum Role : std::uint8_t { Sea, Shore, Low, Land, Unknown };
// Floor textures: the game's 1024 px albedo kept at 160 px (twice the 80 px of a repeat on the page);
// one repeat spans 4 cells (ours), and its contrast around the icon's colour is halved (ours), so
// that the map reads like the icons.
constexpr int GroundTexels = 160;
constexpr float GroundCells = 4, GroundContrast = 0.5f;
constexpr int EdgeTexels = 128; // the game's masks are 256 px
// Colours measured on a capture of the game's top screen (thor05/top1.png, docs/ASSETS.md):
// shallow, middle and deep water, the coping and face of the walls, foam.
constexpr std::uint32_t Shallow = 0x80C1B8, Middle = 0x4F8EB9, Deep = 0x3D6EA0;
constexpr std::uint32_t Coping = 0xCED3DF, Face = 0xB1BDCF, Foam = 0xD2E3E4;
// Ours: depth in cells to the nearest cell that is not open water.
constexpr float ShallowTo = 0.5f, ShallowSpan = 2, MiddleTo = 2.5f, MiddleSpan = 7;
constexpr int SeaReach = 10;
// Ours: the shore is the level line of a smooth field (cubic B-spline over the cells: water 0, shore
// 0.45, the rest 1), never a wave of our own. Above it sand; under it a band of wet sand and a line
// of foam.
constexpr float ShoreField = 0.45f, ShoreLevel = 0.42f, SandEdge = 0.02f, WetBand = 0.06f, WetDark = 0.82f;
constexpr float WetMix = 0.6f, FoamAt = 0.07f, FoamWidth = 0.018f, FoamStrength = 0.85f;
// Ours: a mask value m covers with alpha (m - 0.08) / 0.12; the grey band of the masks (the game
// bevels it with its normal maps) is darkened by 28 %.
constexpr float MaskFloor = 0.08f, MaskRamp = 0.12f, RimTop = 0.9f, RimSpan = 0.5f, RimDark = 0.28f;
// Ours, in cells: coping on land, wall faces in the lowland cell (the south face seen from the game's
// camera), foam at their foot, and a soft shadow (light from the north-west, as on the icons).
constexpr float CopingWidth = 0.12f, SouthFace = 0.30f, SideFace = 0.07f, FoamBand = 0.08f, FoamAlpha = 0.9f;
constexpr float ShadowSouth = 0.55f, ShadowEast = 0.25f, ShadowSoft = 0.12f, ShadowDark = 0.28f;
// Ours: a soft shadow under each object, (0, 10, 30) at 16 %: 1.45 cells wide under a building,
// 0.42 under a decoration, 0.35 as tall, 1 and 0.3 cells below its centre.
constexpr float ObjectShadow = 0.16f, ShadowInkG = 0.0030f, ShadowInkB = 0.0129f;

const std::array<float, 256>& Linear() {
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
std::uint8_t Encode(float v) {
    static const auto table = [] {
        std::array<std::uint8_t, 4097> t{};
        for (std::size_t i = 0; i < t.size(); ++i) {
            const double l = double(i) / 4096;
            const double s = l <= 0.0031308 ? l * 12.92 : 1.055 * std::pow(l, 1 / 2.4) - 0.055;
            t[i] = std::uint8_t(std::lround(255 * s));
        }
        return t;
    }();
    return table[std::size_t(std::clamp(v, 0.f, 1.f) * 4096 + 0.5f)];
}

struct Colour {
    float r, g, b;
};
Colour LinearOf(std::uint32_t rgb) {
    const auto& lin = Linear();
    return {lin[rgb >> 16 & 0xFF], lin[rgb >> 8 & 0xFF], lin[rgb & 0xFF]};
}
Colour Mix(Colour a, Colour b, float t) {
    return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}
Colour Scale(Colour a, float s) {
    return {a.r * s, a.g * s, a.b * s};
}
float Clamp01(float v) {
    return std::clamp(v, 0.f, 1.f);
}

// An opaque sRGB picture; everything is laid over it in linear light.
struct Canvas {
    int w, h;
    std::vector<std::uint8_t> px;
    Canvas(int width, int height) : w{width}, h{height}, px(std::size_t(width) * std::size_t(height) * 4, 255) {}

    // Linear colour, straight alpha.
    void Put(int x, int y, float r, float g, float b, float a) {
        if (a <= 0 || x < 0 || y < 0 || x >= w || y >= h)
            return;
        a = std::min(a, 1.f);
        auto* p = px.data() + (std::size_t(y) * std::size_t(w) + std::size_t(x)) * 4;
        const auto& lin = Linear();
        p[0] = Encode(r * a + lin[p[0]] * (1 - a));
        p[1] = Encode(g * a + lin[p[1]] * (1 - a));
        p[2] = Encode(b * a + lin[p[2]] * (1 - a));
    }
    void Image(const Rgba& image, int left, int top) {
        const auto& lin = Linear();
        for (int y = 0; y < image.height; ++y) {
            for (int x = 0; x < image.width; ++x) {
                const auto* s = image.pixels.data() + (std::size_t(y) * std::size_t(image.width) + std::size_t(x)) * 4;
                if (s[3] == 0)
                    continue;
                if (image.srgb)
                    Put(left + x, top + y, lin[s[0]], lin[s[1]], lin[s[2]], float(s[3]) / 255);
                else
                    Put(left + x, top + y, float(s[0]) / 255, float(s[1]) / 255, float(s[2]) / 255, float(s[3]) / 255);
            }
        }
    }
    Picture Finish() && {
        return {std::uint32_t(w), std::uint32_t(h), std::move(px)};
    }
};

std::optional<ByteVector> Unpacked(const CatalogReader& read, const std::string& path) {
    const auto packed = read(path);
    return packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
}

// The method of carte.md §3.3, checked a second time: on the 300 x 300 icon, the top face of the
// floor starts at the first row where column 150 is opaque (alpha > 200); the colour is the median,
// channel by channel, of x 120-179 and 30 to 59 rows below that.
std::optional<std::uint32_t> MeasureFloor(const Rgba& icon) {
    if (icon.width != 300 || icon.height != 300 || !icon.srgb)
        return std::nullopt;
    const auto at = [&](int x, int y) { return icon.pixels.data() + (std::size_t(y) * 300 + std::size_t(x)) * 4; };
    int top = 0;
    while (top < 300 && at(150, top)[3] <= 200)
        ++top;
    if (top + 60 > 300)
        return std::nullopt;
    std::uint32_t rgb = 0;
    std::vector<std::uint8_t> v;
    for (int c = 0; c < 3; ++c) {
        v.clear();
        for (int y = top + 30; y < top + 60; ++y)
            for (int x = 120; x < 180; ++x)
                v.push_back(at(x, y)[c]);
        std::ranges::sort(v);
        const std::size_t m = v.size() / 2; // even: the mean of the two middle values
        rgb = rgb << 8 | std::uint32_t((v[m - 1] + v[m] + 1) / 2);
    }
    return rgb;
}

// A floor's texture for the map: the albedo at GroundTexels, each channel brought, in linear light,
// to `target` (the icon's colour) with half its contrast: out = target * (1 + 0.5 (t / median - 1)).
// Without a target the texture keeps its own median.
std::optional<Rgba> GroundOf(const Rgba& albedo, std::optional<std::uint32_t> target) {
    auto small = Downscale(albedo, GroundTexels, GroundTexels);
    if (!small)
        return std::nullopt;
    const auto& lin = Linear();
    const auto value = [&](std::uint8_t b) { return small->srgb ? lin[b] : float(b) / 255; };
    const std::size_t n = std::size_t(GroundTexels) * GroundTexels;
    std::array<float, 3> median{}, goal{};
    std::vector<float> v(n);
    for (int c = 0; c < 3; ++c) {
        for (std::size_t i = 0; i < n; ++i)
            v[i] = value(small->pixels[i * 4 + std::size_t(c)]);
        std::ranges::nth_element(v, v.begin() + std::ptrdiff_t(n / 2));
        median[std::size_t(c)] = std::max(v[n / 2], 1e-4f);
        goal[std::size_t(c)] = target ? lin[*target >> (16 - 8 * c) & 0xFF] : median[std::size_t(c)];
    }
    for (std::size_t i = 0; i < n; ++i) {
        for (std::size_t c = 0; c < 3; ++c) {
            const float t = value(small->pixels[i * 4 + c]);
            small->pixels[i * 4 + c] = Encode(goal[c] * (1 + GroundContrast * (t / median[c] - 1)));
        }
        small->pixels[i * 4 + 3] = 255;
    }
    small->srgb = true;
    return small;
}

// The visible part of an icon.
std::optional<Rgba> Trim(const Rgba& image) {
    int x0 = image.width, y0 = image.height, x1 = -1, y1 = -1;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            if (image.pixels[(std::size_t(y) * std::size_t(image.width) + std::size_t(x)) * 4 + 3] >= 8) {
                x0 = std::min(x0, x), y0 = std::min(y0, y), x1 = std::max(x1, x), y1 = std::max(y1, y);
            }
        }
    }
    if (x1 < x0)
        return std::nullopt;
    Rgba out{x1 - x0 + 1, y1 - y0 + 1, image.srgb, {}};
    out.pixels.resize(std::size_t(out.width) * std::size_t(out.height) * 4);
    for (int y = 0; y < out.height; ++y) {
        const auto* from = image.pixels.data() + (std::size_t(y0 + y) * std::size_t(image.width) + std::size_t(x0)) * 4;
        std::copy_n(from, std::size_t(out.width) * 4, out.pixels.data() + std::size_t(y) * std::size_t(out.width) * 4);
    }
    return out;
}

// Part of a picture, (x0, y0) included to (x1, y1) excluded.
Rgba Crop(const Rgba& image, int x0, int y0, int x1, int y1) {
    Rgba out{x1 - x0, y1 - y0, image.srgb, ByteVector(std::size_t(x1 - x0) * std::size_t(y1 - y0) * 4)};
    for (int y = 0; y < out.height; ++y) {
        const auto* from = image.pixels.data() + (std::size_t(y0 + y) * std::size_t(image.width) + std::size_t(x0)) * 4;
        std::copy_n(from, std::size_t(out.width) * 4, out.pixels.data() + std::size_t(y) * std::size_t(out.width) * 4);
    }
    return out;
}

// Three columns of footprint: a building, drawn wider than its cells.
bool Wide(std::optional<std::uint16_t> footprint) {
    if (!footprint)
        return false;
    int columns = 0;
    for (int dx = 0; dx < 3; ++dx) {
        bool any = false;
        for (int dy = 0; dy < 3; ++dy)
            any = any || ((*footprint >> (dy * 3 + dx)) & 1) != 0;
        columns += any;
    }
    return columns == 3;
}

// Residents living in the house at `cell`, in the order of island.residents.
std::vector<std::size_t> Living(const Island& island, const Position& cell) {
    std::vector<std::size_t> out;
    for (std::size_t i = 0; island.residents && i < island.residents->size(); ++i) {
        const auto& h = (*island.residents)[i].house;
        if (h && h->x == cell.x && h->y == cell.y)
            out.push_back(i);
    }
    return out;
}

// Where a marker's N_House sits: on top of its house's icon, in cells.
struct Anchor {
    float x, y;
};

// The share of [lo, hi] seen through a Gaussian of `sigma` centred on x.
float Soft(float x, float lo, float hi, float sigma) {
    const float k = 1 / (sigma * 1.41421356f);
    return 0.5f * (std::erf((x - lo) * k) - std::erf((x - hi) * k));
}

// Cubic B-spline weights at t in [0, 1), for the samples at -1, 0, 1, 2.
std::array<float, 4> Spline(float t) {
    const float t2 = t * t, t3 = t2 * t;
    return {(1 - t) * (1 - t) * (1 - t) / 6, (3 * t3 - 6 * t2 + 4) / 6, (-3 * t3 + 3 * t2 + 3 * t + 1) / 6, t3 / 6};
}

// The part of the island's page seen by `view`, averaged in linear light.
void Cut(const Picture& page, const MapView& view, std::uint8_t* rgba) {
    const auto& lin = Linear();
    const float step = MapCellPx / view.cell_px;
    // Texels under a pixel, and the share of each.
    struct Reach {
        int from = 0;
        std::vector<float> share;
    };
    const auto reach = [&](int count, float origin, int limit) {
        std::vector<Reach> out(static_cast<std::size_t>(count));
        for (int p = 0; p < count; ++p) {
            const float a = std::clamp(origin * MapCellPx + float(p) * step, 0.f, float(limit) - step),
                        b = std::min(a + step, float(limit));
            Reach& r = out[std::size_t(p)];
            r.from = std::clamp(int(a), 0, limit - 1);
            for (int i = r.from; i < limit && float(i) < b; ++i)
                r.share.push_back((std::min(b, float(i + 1)) - std::max(a, float(i))) / step);
        }
        return out;
    };
    const auto columns = reach(view.width, view.x0, int(page.width)), rows = reach(view.height, view.y0, int(page.height));
    for (const auto& row : rows)
        for (const auto& column : columns) {
            float sum[3]{};
            for (std::size_t j = 0; j < row.share.size(); ++j)
                for (std::size_t i = 0; i < column.share.size(); ++i) {
                    const auto* p = page.rgba.data() + ((std::size_t(row.from) + j) * page.width + std::size_t(column.from) + i) * 4;
                    for (int c = 0; c < 3; ++c)
                        sum[c] += lin[p[c]] * row.share[j] * column.share[i];
                }
            for (const float v : sum)
                *rgba++ = Encode(v);
            *rgba++ = 255;
        }
}

// The rows of `flat`, whose top is the cell `from`, as `view` shows them; beyond them, the nearest one.
void Squash(const std::vector<std::uint8_t>& flat, float from, const MapView& view, std::uint8_t* rgba) {
    const auto& lin = Linear();
    const std::size_t wide = std::size_t(view.width);
    const int rows = int(flat.size() / 4 / wide);
    const float step = 1 / view.squash;
    std::vector<float> sum(wide * 3);
    for (int y = 0; y < view.height; ++y, rgba += wide * 4) {
        const float a = std::clamp((view.y0 - from) * view.cell_px + float(y) * step, 0.f, float(rows) - 1), b = std::min(a + step, float(rows));
        std::ranges::fill(sum, 0.f);
        for (int j = int(a); j < rows && float(j) < b; ++j) {
            const float share = (std::min(b, float(j + 1)) - std::max(a, float(j))) / (b - a);
            const auto* p = flat.data() + std::size_t(j) * wide * 4;
            for (std::size_t x = 0; x < wide; ++x)
                for (std::size_t c = 0; c < 3; ++c)
                    sum[x * 3 + c] += lin[p[x * 4 + c]] * share;
        }
        for (std::size_t x = 0; x < wide; ++x) {
            for (std::size_t c = 0; c < 3; ++c)
                rgba[x * 4 + c] = Encode(sum[x * 3 + c]);
            rgba[x * 4 + 3] = 255;
        }
    }
}

int FloorDiv(float v) {
    return int(std::floor(v));
}

} // namespace

bool Hatched(int x, int y) {
    return ((x + y) & 7) < 2; // two pixels in eight, at 45 degrees
}

Mask Shrink(const Mask& m, int size) {
    if (m.r.empty() || m.width <= 0 || m.height <= 0 || size <= 0)
        return {};
    Mask out{size, size, ByteVector(std::size_t(size) * std::size_t(size)), {}};
    for (int y = 0; y < size; ++y) {
        const int y0 = y * m.height / size, y1 = std::max(y0 + 1, (y + 1) * m.height / size);
        for (int x = 0; x < size; ++x) {
            const int x0 = x * m.width / size, x1 = std::max(x0 + 1, (x + 1) * m.width / size);
            std::uint32_t sum = 0;
            for (int j = y0; j < y1; ++j)
                for (int i = x0; i < x1; ++i)
                    sum += m.r[std::size_t(j) * std::size_t(m.width) + std::size_t(i)];
            const std::uint32_t count = std::uint32_t((y1 - y0) * (x1 - x0));
            out.r[std::size_t(y) * std::size_t(size) + std::size_t(x)] = std::uint8_t((sum + count / 2) / count);
        }
    }
    return out;
}

float EdgeCover(const EdgeMasks& m, int bits, float fx, float fy) {
    if (m.line.r.empty() || m.corner.r.empty() || m.lshape.r.empty()) { // the cells' own edges
        const int quarter = (fx < 0.5f ? 0 : 1) + (fy < 0.5f ? 0 : 2);
        return float((bits >> quarter) & 1);
    }
    const auto at = [](const Mask& k, float x, float y) { return k.At(x * float(k.width), y * float(k.height)); };
    const float gx = 1 - fx, gy = 1 - fy;
    switch (bits & 15) {
    case 0: return 0;
    case EdgeTopLeft: return at(m.corner, fx, fy);
    case EdgeTopRight: return at(m.corner, gx, fy);
    case EdgeBottomLeft: return at(m.corner, fx, gy);
    case EdgeBottomRight: return at(m.corner, gx, gy);
    case EdgeTopLeft | EdgeBottomLeft: return at(m.line, fx, fy);
    case EdgeTopRight | EdgeBottomRight: return at(m.line, gx, fy);
    case EdgeTopLeft | EdgeTopRight: return at(m.line, fy, fx);
    case EdgeBottomLeft | EdgeBottomRight: return at(m.line, gy, fx);
    case EdgeTopLeft | EdgeBottomRight: return std::max(at(m.corner, fx, fy), at(m.corner, gx, gy));
    case EdgeTopRight | EdgeBottomLeft: return std::max(at(m.corner, gx, fy), at(m.corner, fx, gy));
    case 15 - EdgeBottomRight: return at(m.lshape, fx, fy);
    case 15 - EdgeBottomLeft: return at(m.lshape, gx, fy);
    case 15 - EdgeTopRight: return at(m.lshape, fx, gy);
    case 15 - EdgeTopLeft: return at(m.lshape, gx, gy);
    default: return 1;
    }
}

MapView HouseView(const Position& house, int width, int height, float cell_px) {
    const float wc = float(width) / cell_px, hc = float(height) / (cell_px * MapSquash);
    MapView v;
    v.cell_px = cell_px, v.width = width, v.height = height, v.squash = MapSquash;
    v.x0 = std::clamp(float(house.x) + 0.5f - wc / 2, 0.f, std::max(0.f, float(MapWidth) - wc));
    v.y0 = std::clamp(float(house.y) + 0.5f - hc / 2, 0.f, std::max(0.f, float(MapHeight) - hc));
    return v;
}

std::optional<CellBox> HousesArea(const Island& island) {
    CellBox b{int(MapWidth), int(MapHeight), -1, -1};
    for (const auto& r : island.residents.value_or(std::vector<Resident>{})) {
        if (!r.house || r.house->x < 0 || r.house->y < 0 || r.house->x >= int(MapWidth) || r.house->y >= int(MapHeight))
            continue;
        b.x0 = std::min(b.x0, int(r.house->x)), b.y0 = std::min(b.y0, int(r.house->y));
        b.x1 = std::max(b.x1, int(r.house->x)), b.y1 = std::max(b.y1, int(r.house->y));
    }
    return b.x1 < 0 ? std::nullopt : std::optional{b};
}

std::optional<std::size_t> ResidentAt(const Island& island, float x, float y, bool models,
                                      const std::vector<bool>& away) {
    if (!island.residents)
        return std::nullopt;
    for (std::size_t i = 0; i < island.residents->size(); ++i) {
        const auto& h = (*island.residents)[i].house;
        if (!h)
            continue;
        const float cx = float(h->x) + 0.5f, cy = float(h->y) + 0.5f;
        // Its three cells (MapEditSetting "All", centred: carte.md §2.3), then the marker above.
        const bool on_house = std::fabs(x - cx) <= 1.5f && std::fabs(y - cy) <= 1.5f;
        const float top = cy - (models ? HouseTop : HouseIconTop) - (BalloonY + BalloonH / 2) * MarkerUnit / MapSquash;
        const bool on_marker = std::fabs(x - cx) <= BalloonW / 2 * MarkerUnit && y >= top && y < cy;
        if (on_house || (on_marker && !(i < away.size() && away[i])))
            return i;
    }
    return std::nullopt;
}

std::vector<std::optional<MarkerSpot>> MarkerSpots(const Island& island, const MapGround* ground, const std::vector<bool>& away) {
    std::vector<std::optional<MarkerSpot>> out;
    if (!island.residents)
        return out;
    out.resize(island.residents->size());
    for (std::size_t i = 0; i < out.size(); ++i) {
        const auto& h = (*island.residents)[i].house;
        if (!h || (i < away.size() && away[i]))
            continue;
        const float cy = float(h->y) + 0.5f;
        float top = cy - (ground ? HouseTop : HouseIconTop);
        for (std::size_t k = 0; ground && island.placed && k < island.placed->size() && k < ground->placed.size(); ++k)
            if (const auto& o = (*island.placed)[k];
                o.actor == House && o.cell.x == h->x && o.cell.y == h->y && ground->placed[k].drawn)
                top = ground->placed[k].top;
        out[i] = MarkerSpot{float(h->x) + 0.5f, top - BalloonY * MarkerUnit / MapSquash, BalloonW * MarkerUnit,
                            BalloonH * MarkerUnit / MapSquash};
    }
    return out;
}

std::size_t MapArt::Bytes() const {
    const auto mask = [](const Mask& m) { return m.r.size() + m.g.size(); };
    std::size_t out = mask(balloon_) + mask(line_) + mask(silhouette_);
    for (const auto& e : edges_)
        out += mask(e.line) + mask(e.corner) + mask(e.lshape);
    for (const auto& [floor, f] : floors_)
        out += f.ground ? f.ground->pixels.size() : 0;
    for (const auto& [actor, a] : actors_)
        out += a.sprite ? a.sprite->image.pixels.size() : 0;
    for (const auto& [type, sprite] : houses_)
        out += sprite ? sprite->image.pixels.size() : 0;
    return out;
}

std::shared_ptr<const MapArt> MapArt::Load(const CatalogReader& read, const Catalog& catalog, const AstcDecoder& astc,
                                           const Island& island) {
    if (!catalog.Has(Shelf::MapFloor) && !catalog.Has(Shelf::MapObject))
        return nullptr;
    auto out = std::make_shared<MapArt>();
    const auto texture = [&](const std::string& path) -> std::optional<Rgba> {
        const auto file = Unpacked(read, path);
        return file ? BntxImage(*file, "", astc) : std::nullopt;
    };
    const auto icon = [&](const std::string& stem) { return texture("Icon/" + stem + ".bntx.zs"); };
    // Each set of edge masks once; a set missing one of its three masks is left empty.
    std::map<std::string, int> edge_sets;
    const auto edges = [&](const std::string& prefix) {
        if (const auto it = edge_sets.find(prefix); it != edge_sets.end())
            return it->second;
        EdgeMasks set;
        bool all = true;
        for (const auto& [shape, into] : {std::pair{"_Line_Msk", &set.line}, std::pair{"_Corner_Msk", &set.corner},
                                          std::pair{"_LShape_Msk", &set.lshape}}) {
            const auto image = texture("Tex/" + prefix + shape + ".bntx.zs");
            if (!image) {
                all = false;
                continue;
            }
            Mask m{image->width, image->height, ByteVector(std::size_t(image->width) * std::size_t(image->height)), {}};
            for (std::size_t i = 0; i < m.r.size(); ++i)
                m.r[i] = image->pixels[i * 4];
            *into = Shrink(m, EdgeTexels);
        }
        if (!all)
            set = {};
        out->counts_.edges += all;
        out->edges_.push_back(std::move(set));
        return edge_sets[prefix] = int(out->edges_.size()) - 1;
    };
    if (island.floor) {
        for (const auto hash : *island.floor) {
            if (out->floors_.contains(hash))
                continue;
            Floor f;
            f.role = Unknown;
            if (const auto* made = island.creations ? island.creations->Find(hash) : nullptr) {
                // The player's own floor: one drawing for each cell (map_scene.cpp, Read), so GroundCells
                // a side in a texture. Not levelled on an icon: it has none, and these are its colours.
                constexpr int Side = GroundTexels / int(GroundCells);
                if (const auto cover = CreationCover(*made, Side)) {
                    Rgba tile{GroundTexels, GroundTexels, true, ByteVector(std::size_t(GroundTexels) * GroundTexels * 4, 255)};
                    for (int y = 0; y < GroundTexels; ++y)
                        for (int x = 0; x < GroundTexels; ++x)
                            for (int c = 0; c < 3; ++c)
                                tile.pixels[std::size_t((y * GroundTexels + x) * 4 + c)] =
                                    Encode(float(cover->pixels[std::size_t((y % Side * Side + x % Side) * 4 + c)]) / 255);
                    f.ground = std::move(tile);
                    f.role = Land;
                    f.priority = 50000; // FloorModel "UGC"
                    ++out->counts_.textures;
                }
            } else if (const auto* item = catalog.Find(Shelf::MapFloor, hash)) {
                const auto image = icon(item->icon);
                f.colour = image ? MeasureFloor(*image) : std::nullopt;
                f.priority = item->priority.value_or(0);
                if (!item->albedo.empty()) {
                    const auto albedo = texture("Tex/" + item->albedo + ".bntx.zs");
                    f.ground = albedo ? GroundOf(*albedo, f.colour) : std::nullopt;
                    out->counts_.textures += f.ground.has_value();
                }
                const bool seen = f.ground || f.colour;
                if (item->key == "Water")
                    f.role = Sea;
                else if (item->lowland == true)
                    f.role = item->albedo.empty() ? Shore : seen ? Low : Unknown;
                else if (seen)
                    f.role = Land;
                if (f.role == Land && !item->edge.empty())
                    f.edges = edges(item->edge);
            }
            out->floors_.emplace(hash, std::move(f));
            ++out->counts_.floors;
            out->counts_.floors_measured += out->floors_[hash].colour.has_value();
        }
    }
    const auto sprite = [&](const std::string& stem, bool wide) -> std::optional<Sprite> {
        auto image = icon(stem);
        float cells = wide ? 3 + BuildingExtra : DecorCells;
        if (!image) { // the scene of a building, cut (ours)
            image = icon(stem + "_Large");
            if (!image || image->width != SceneWidth || image->height != SceneHeight)
                return std::nullopt;
            image = Crop(*image, SceneX0, SceneY0, SceneX1, SceneY1);
            cells = SceneCells;
        }
        auto trimmed = Trim(*image);
        if (!trimmed)
            return std::nullopt;
        return Sprite{std::move(*trimmed), cells, wide ? BuildingLift : 0.f};
    };
    for (const auto& o : island.placed.value_or(std::vector<PlacedObject>{})) {
        if (out->actors_.contains(o.actor))
            continue;
        Actor a;
        a.hidden = o.actor == Weed;
        const auto* item = catalog.Find(Shelf::MapObject, o.actor);
        if (item && !a.hidden && o.actor != House)
            a.sprite = sprite(item->icon, Wide(item->footprint));
        out->counts_.sprites += a.sprite.has_value();
        out->actors_.emplace(o.actor, std::move(a));
        ++out->counts_.actors;
    }
    const auto* house = catalog.Find(Shelf::MapObject, House);
    for (const auto& r : island.residents.value_or(std::vector<Resident>{})) {
        if (r.personality && *r.personality < TypeLabels.size() && !out->houses_.contains(*r.personality)) {
            out->houses_.emplace(*r.personality, sprite(std::string("HouseOneRoom_") + TypeLabels[*r.personality],
                                                        !house || Wide(house->footprint)));
        }
    }
    const auto masks = [&](const char* layout, std::initializer_list<std::pair<const char*, Mask*>> list) {
        const auto archive = Unpacked(read, std::string("Layout/") + layout + ".Nin_NX_NVN.blarc.zs");
        const auto textures = archive ? SarcFile(*archive, "timg/__Combined.bntx") : ByteView{};
        bool all = true;
        for (const auto& [name, into] : list) {
            auto m = BntxMask(textures, name);
            all = all && m.has_value();
            if (m)
                *into = std::move(*m);
        }
        return all;
    };
    out->counts_.markers =
        masks("Island_HouseMiiFace_00", {{"BalloonFuwa^s", &out->balloon_}, {"BalloonFuwaLine^s", &out->line_}}) &&
        masks("MiiTouch_MiiProfile_00", {{"MiiSilhouette_00^s", &out->silhouette_}});
    return out;
}

bool MapArt::Covers(const Island& island) const {
    if (island.floor && std::ranges::any_of(*island.floor, [&](std::uint32_t f) { return !floors_.contains(f); }))
        return false;
    if (island.placed &&
        std::ranges::any_of(*island.placed, [&](const PlacedObject& o) { return !actors_.contains(o.actor); }))
        return false;
    for (const auto& r : island.residents.value_or(std::vector<Resident>{})) {
        if (r.personality && *r.personality < TypeLabels.size() && !houses_.contains(*r.personality))
            return false;
    }
    return true;
}

std::optional<std::uint32_t> MapArt::FloorColour(std::uint32_t floor) const {
    const auto it = floors_.find(floor);
    return it == floors_.end() ? std::nullopt : it->second.colour;
}

bool MapArt::HasGaps(const Island& island) const {
    return island.floor && std::ranges::any_of(*island.floor, [&](std::uint32_t f) {
               const auto it = floors_.find(f);
               return it == floors_.end() || it->second.role == Unknown;
           });
}

const MapArt::Sprite* MapArt::SpriteOf(const Island& island, const PlacedObject& o) const {
    if (o.actor == House) {
        // A shared house of residents of two types: which facade the game shows is unknown.
        std::optional<std::uint8_t> type;
        for (const auto i : Living(island, o.cell)) {
            const auto p = (*island.residents)[i].personality;
            if (!p || (type && *type != *p))
                return nullptr;
            type = p;
        }
        const auto it = type ? houses_.find(*type) : houses_.end();
        return it == houses_.end() || !it->second ? nullptr : &*it->second;
    }
    const auto it = actors_.find(o.actor);
    return it == actors_.end() || it->second.hidden || !it->second.sprite ? nullptr : &*it->second.sprite;
}

void MapArt::DrawGround(const Island& island, const MapView& view, std::uint8_t* rgba) const {
    constexpr int W = int(MapWidth), H = int(MapHeight);
    const float k = view.cell_px;

    // The floors of the island, as drawn at this scale.
    struct Look {
        const Floor* floor;
        std::vector<Colour> texels; // n x n; empty: one colour
        Colour solid{};
    };
    const int n = std::max(1, int(std::lround(GroundCells * k)));
    std::vector<Look> looks;
    std::unordered_map<std::uint32_t, int> look_of;
    struct Cell {
        std::uint8_t role = Sea;
        std::int16_t look = -1;
        std::int32_t priority = 0;
    };
    std::vector<Cell> cells(std::size_t(W) * H);
    for (int x = 0; x < W; ++x) {
        for (int y = 0; y < H; ++y) {
            Cell& c = cells[std::size_t(y) * W + std::size_t(x)];
            const auto it = island.floor ? floors_.find((*island.floor)[std::size_t(x) * MapHeight + std::size_t(y)])
                                         : floors_.end();
            if (it == floors_.end()) {
                c.role = Unknown;
                continue;
            }
            c.role = it->second.role, c.priority = it->second.priority;
            if (c.role != Land && c.role != Low)
                continue;
            auto [at, added] = look_of.emplace(it->first, int(looks.size()));
            if (added) {
                Look l{&it->second, {}, {}};
                const auto& lin = Linear();
                const auto scaled = it->second.ground ? Downscale(*it->second.ground, n, n) : std::nullopt;
                if (scaled) {
                    l.texels.resize(std::size_t(n) * std::size_t(n));
                    for (std::size_t i = 0; i < l.texels.size(); ++i)
                        l.texels[i] = {lin[scaled->pixels[i * 4]], lin[scaled->pixels[i * 4 + 1]],
                                       lin[scaled->pixels[i * 4 + 2]]};
                } else {
                    l.solid = LinearOf(it->second.colour.value_or(0));
                }
                looks.push_back(std::move(l));
            }
            c.look = std::int16_t(at->second);
        }
    }
    // The edge masks at one texel per pixel.
    std::vector<EdgeMasks> edges;
    const int e = std::max(1, int(std::lround(k)));
    for (const auto& set : edges_)
        edges.push_back({Shrink(set.line, e), Shrink(set.corner, e), Shrink(set.lshape, e)});
    // Beyond the grid: open water (the border of a real island is water).
    const auto cell = [&](int x, int y) -> Cell {
        return x < 0 || y < 0 || x >= W || y >= H ? Cell{} : cells[std::size_t(y) * W + std::size_t(x)];
    };
    const auto raised = [&](int x, int y) {
        const auto r = cell(x, y).role;
        return r == Land || r == Unknown;
    };
    // The sand of the shore: the island's lowland floor with a texture (Beach), else its colour.
    const Look* sand = nullptr;
    for (const auto& l : looks)
        if (l.floor->role == Low && (!sand || (sand->texels.empty() && !l.texels.empty())))
            sand = &l;
    const auto colour = [&](const Look& l, int tx, int ty) {
        return l.texels.empty() ? l.solid : l.texels[std::size_t(ty) * std::size_t(n) + std::size_t(tx)];
    };

    // Depth of the sea, and the shore's field, by cell.
    std::vector<float> depth(cells.size()), field(cells.size());
    for (int y = 0; y < H; ++y) {
        for (int x = 0; x < W; ++x) {
            const auto r = cell(x, y).role;
            field[std::size_t(y) * W + std::size_t(x)] = r == Sea ? 0 : r == Shore ? ShoreField : 1;
            float d = float(SeaReach);
            if (r != Sea)
                d = 0;
            for (int j = std::max(0, y - SeaReach); d > 0 && j <= std::min(H - 1, y + SeaReach); ++j)
                for (int i = std::max(0, x - SeaReach); i <= std::min(W - 1, x + SeaReach); ++i)
                    if (cells[std::size_t(j) * W + std::size_t(i)].role != Sea)
                        d = std::min(d, std::hypot(float(i - x), float(j - y)));
            depth[std::size_t(y) * W + std::size_t(x)] = d;
        }
    }
    const auto depth_at = [&](int x, int y) {
        return x < 0 || y < 0 || x >= W || y >= H ? float(SeaReach) : depth[std::size_t(y) * W + std::size_t(x)];
    };
    const auto field_at = [&](int x, int y) {
        return x < 0 || y < 0 || x >= W || y >= H ? 0.f : field[std::size_t(y) * W + std::size_t(x)];
    };

    // Per column, then per row: the cell, the tile of the shifted grid, the samples around.
    struct Axis {
        int cell, tile, sample, texel;
        float in_cell, in_tile, between;
        std::array<float, 4> spline;
    };
    const auto axis = [&](int count, float origin) {
        std::vector<Axis> a(static_cast<std::size_t>(count));
        for (int p = 0; p < count; ++p) {
            const float w = origin + (float(p) + 0.5f) / k;
            Axis& e = a[std::size_t(p)];
            e.cell = FloorDiv(w), e.in_cell = w - float(e.cell);
            e.tile = FloorDiv(w + 0.5f), e.in_tile = w + 0.5f - float(e.tile);
            e.sample = FloorDiv(w - 0.5f), e.between = w - 0.5f - float(e.sample);
            e.spline = Spline(e.between);
            e.texel = ((FloorDiv(w * k) % n) + n) % n;
        }
        return a;
    };
    const auto columns = axis(view.width, view.x0), rows = axis(view.height, view.y0);

    const Colour shallow = LinearOf(Shallow), middle = LinearOf(Middle), deep = LinearOf(Deep);
    const Colour coping = LinearOf(Coping), face = LinearOf(Face), foam = LinearOf(Foam);
    for (int py = 0; py < view.height; ++py) {
        const Axis& ry = rows[std::size_t(py)];
        std::uint8_t* out = rgba + std::size_t(py) * std::size_t(view.width) * 4;
        for (int px = 0; px < view.width; ++px, out += 4) {
            const Axis& rx = columns[std::size_t(px)];
            const int cx = rx.cell, cy = ry.cell;
            const float fx = rx.in_cell, fy = ry.in_cell;
            const Cell here = cell(cx, cy);
            if (here.role == Unknown) {
                const auto* c = Hatched(px, py) ? HatchLine : HatchBack;
                out[0] = c[0], out[1] = c[1], out[2] = c[2], out[3] = 255;
                continue;
            }
            Colour c{};
            if (here.role == Land) {
                // Floors of the four cells around the tile, lowest priority first.
                const int tx = rx.tile, ty = ry.tile;
                const Cell around[4]{cell(tx - 1, ty - 1), cell(tx, ty - 1), cell(tx - 1, ty), cell(tx, ty)};
                int order[4], count = 0;
                for (int i = 0; i < 4; ++i) {
                    if (around[i].role != Land || around[i].look < 0)
                        continue;
                    bool seen = false;
                    for (int j = 0; j < count; ++j)
                        seen = seen || around[order[j]].look == around[i].look;
                    if (!seen)
                        order[count++] = i;
                }
                std::sort(order, order + count, [&](int a, int b) {
                    return std::pair{around[a].priority, around[a].look} < std::pair{around[b].priority, around[b].look};
                });
                for (int j = 0; j < count; ++j) {
                    const Cell& g = around[order[j]];
                    const Look& l = looks[std::size_t(g.look)];
                    float m = 1;
                    if (j > 0) {
                        int bits = 0;
                        for (int i = 0; i < 4; ++i)
                            if (around[i].role == Land && around[i].priority >= g.priority)
                                bits |= 1 << i;
                        static const EdgeMasks none;
                        m = EdgeCover(l.floor->edges >= 0 ? edges[std::size_t(l.floor->edges)] : none, bits,
                                      rx.in_tile, ry.in_tile);
                    }
                    const float alpha = Clamp01((m - MaskFloor) / MaskRamp);
                    if (alpha <= 0)
                        continue;
                    const float rim = Clamp01((RimTop - m) / RimSpan) * alpha;
                    c = Mix(c, Scale(colour(l, rx.texel, ry.texel), 1 - RimDark * rim), alpha);
                }
                const auto low = [&](int dx, int dy) { return !raised(cx + dx, cy + dy); };
                const bool to_w = fx < CopingWidth, to_e = fx >= 1 - CopingWidth, to_n = fy < CopingWidth,
                           to_s = fy >= 1 - CopingWidth;
                if ((to_n && low(0, -1)) || (to_s && low(0, 1)) || (to_w && low(-1, 0)) || (to_e && low(1, 0)) ||
                    (to_n && to_w && low(-1, -1)) || (to_n && to_e && low(1, -1)) || (to_s && to_w && low(-1, 1)) ||
                    (to_s && to_e && low(1, 1)))
                    c = coping;
            } else {
                // The sea, by depth.
                const float d0 = depth_at(rx.sample, ry.sample), d1 = depth_at(rx.sample + 1, ry.sample);
                const float d2 = depth_at(rx.sample, ry.sample + 1), d3 = depth_at(rx.sample + 1, ry.sample + 1);
                const float d = (d0 + (d1 - d0) * rx.between) * (1 - ry.between) + (d2 + (d3 - d2) * rx.between) * ry.between;
                c = Mix(Mix(shallow, middle, Clamp01((d - ShallowTo) / ShallowSpan)), deep, Clamp01((d - MiddleTo) / MiddleSpan));
                // The shore.
                if (sand && depth_at(cx, cy) <= 3) {
                    float f = 0;
                    for (int j = 0; j < 4; ++j) {
                        float row = 0;
                        for (int i = 0; i < 4; ++i)
                            row += rx.spline[std::size_t(i)] * field_at(rx.sample - 1 + i, ry.sample - 1 + j);
                        f += ry.spline[std::size_t(j)] * row;
                    }
                    const float shore = f - ShoreLevel;
                    if (shore > -FoamAt - 4 * FoamWidth) {
                        const Colour s = colour(*sand, rx.texel, ry.texel);
                        const float on_sand = Clamp01(shore / SandEdge);
                        const float wet = Clamp01((shore + WetBand) / SandEdge) * (1 - on_sand);
                        c = Mix(c, Mix(c, Scale(s, WetDark), WetMix), wet);
                        c = Mix(c, s, on_sand);
                        const float z = (shore + FoamAt) / FoamWidth;
                        c = Mix(c, foam, std::exp(-z * z) * FoamStrength);
                    }
                }
                // The walls of the land around.
                bool near = false;
                for (int j = -1; j <= 1; ++j)
                    for (int i = -1; i <= 1; ++i)
                        near = near || raised(cx + i, cy + j);
                if (near) {
                    const float u = float(cx) + fx, v = float(cy) + fy;
                    float shadow = 0;
                    for (int b = cy - 1; b <= cy + 1; ++b) {
                        for (int a = cx - 1; a <= cx + 1; ++a) {
                            if (!raised(a, b))
                                continue;
                            if (!raised(a, b + 1))
                                shadow += Soft(u, float(a), float(a + 1), ShadowSoft) *
                                          Soft(v, float(b + 1), float(b + 1) + ShadowSouth, ShadowSoft);
                            if (!raised(a + 1, b))
                                shadow += Soft(u, float(a + 1), float(a + 1) + ShadowEast, ShadowSoft) *
                                          Soft(v, float(b), float(b + 1), ShadowSoft);
                        }
                    }
                    c = Scale(c, 1 - ShadowDark * Clamp01(shadow));
                    const bool north = raised(cx, cy - 1), west = raised(cx - 1, cy), east = raised(cx + 1, cy);
                    if (here.role == Sea || here.role == Shore) {
                        const bool at_foot = (north && fy >= SouthFace && fy < SouthFace + FoamBand) ||
                                             (west && fx >= SideFace && fx < SideFace + FoamBand) ||
                                             (east && fx < 1 - SideFace && fx >= 1 - SideFace - FoamBand);
                        if (at_foot)
                            c = Mix(c, foam, FoamAlpha);
                    }
                    const bool wall = (north && fy < SouthFace) || (west && fx < SideFace) || (east && fx >= 1 - SideFace) ||
                                      (!north && !west && raised(cx - 1, cy - 1) && fx < SideFace && fy < SouthFace) ||
                                      (!north && !east && raised(cx + 1, cy - 1) && fx >= 1 - SideFace && fy < SouthFace);
                    if (wall)
                        c = face;
                }
            }
            out[0] = Encode(c.r), out[1] = Encode(c.g), out[2] = Encode(c.b), out[3] = 255;
        }
    }
}

Picture MapArt::Draw(const Island& island, const std::vector<const Picture*>& faces, const MapView& view,
                     const MapGround* ground, const std::vector<bool>& away) const {
    Canvas c{view.width, view.height};
    const float k = view.cell_px, down = k * view.squash; // pixels per cell, across and down
    const auto px = [&](float cell, float origin) { return (cell - origin) * k; };
    const auto py = [&](float cell) { return (cell - view.y0) * down; };
    const auto modelled = [&](std::size_t i) { return ground && i < ground->placed.size() && ground->placed[i].drawn; };
    const auto lay = [&](const MapView& v, std::vector<std::uint8_t>& out) {
        if (!ground)
            DrawGround(island, v, out.data());
        else if (v.cell_px == MapCellPx && v.x0 == 0 && v.y0 == 0 && v.width == MapPictureWidth && v.height == MapPictureHeight)
            out = ground->picture.rgba;
        else
            Cut(ground->picture, v, out.data());
    };
    if (view.squash == 1) {
        lay(view, c.px);
    } else { // over square cells, then seen from its angle
        MapView flat{view.x0, std::max(0.f, view.y0), k, view.width, 0};
        const float end = std::min(float(MapHeight), view.y0 + float(view.height) / down);
        flat.height = std::max(1, int(std::lround((end - flat.y0) * k)));
        std::vector<std::uint8_t> square(std::size_t(flat.width) * std::size_t(flat.height) * 4);
        lay(flat, square);
        Squash(square, flat.y0, view, c.px.data());
    }

    // Objects from north to south, so that a nearer one covers a farther one.
    struct Drawn {
        const PlacedObject* o;
        const Sprite* s;
    };
    std::vector<Drawn> drawn;
    for (std::size_t i = 0; island.placed && i < island.placed->size(); ++i) { // pointers into island.placed
        if (const auto* s = modelled(i) ? nullptr : SpriteOf(island, (*island.placed)[i]))
            drawn.push_back({&(*island.placed)[i], s});
    }
    std::ranges::stable_sort(drawn, [](const Drawn& a, const Drawn& b) {
        return std::pair{a.o->cell.y, a.o->cell.x} < std::pair{b.o->cell.y, b.o->cell.x};
    });
    // Their shadows first (ours), under every icon.
    for (const auto& d : drawn) {
        const bool big = d.s->lift > 0;
        const float rx = (big ? 1.45f : 0.42f) * k, ry = rx * 0.35f;
        const float sx = px(float(d.o->cell.x) + 0.5f, view.x0);
        const float sy = py(float(d.o->cell.y) + 0.5f + (big ? 1.f : 0.3f));
        for (int y = int(std::floor(sy - ry * 1.5f)); y <= int(std::ceil(sy + ry * 1.5f)); ++y) {
            for (int x = int(std::floor(sx - rx * 1.5f)); x <= int(std::ceil(sx + rx * 1.5f)); ++x) {
                const float ex = (float(x) + 0.5f - sx) / rx, ey = (float(y) + 0.5f - sy) / ry;
                const float r = std::sqrt(ex * ex + ey * ey);
                const float a = Clamp01((1.3f - r) / 0.6f);
                c.Put(x, y, 0, ShadowInkG, ShadowInkB, ObjectShadow * a * a * (3 - 2 * a));
            }
        }
    }
    std::map<std::pair<const Sprite*, int>, Rgba> scaled;
    std::map<std::pair<int, int>, Anchor> anchors; // house cell -> its top
    for (const auto& d : drawn) {
        const float side = d.s->cells * k / float(std::max(d.s->image.width, d.s->image.height));
        const int w = std::max(1, int(std::lround(float(d.s->image.width) * side)));
        const int h = std::max(1, int(std::lround(float(d.s->image.height) * side)));
        auto it = scaled.find({d.s, w});
        if (it == scaled.end()) {
            auto small = Downscale(d.s->image, w, h);
            if (!small)
                continue;
            it = scaled.emplace(std::pair{d.s, w}, std::move(*small)).first;
        }
        const float cx = float(d.o->cell.x) + 0.5f, cy = float(d.o->cell.y) + 0.5f - d.s->lift;
        const float top = cy - float(h) / 2 / down;
        c.Image(it->second, int(std::lround(px(cx, view.x0) - float(w) / 2)), int(std::lround(py(top))));
        if (d.o->actor == House)
            anchors[{d.o->cell.x, d.o->cell.y}] = {cx, top};
    }

    for (std::size_t i = 0; island.placed && i < island.placed->size(); ++i)
        if (const auto& o = (*island.placed)[i]; o.actor == House && modelled(i))
            anchors[{o.cell.x, o.cell.y}] = {float(o.cell.x) + 0.5f, ground->placed[i].top};

    // The residents' houses, marked as the game marks them; markers last, above every icon.
    if (!counts_.markers || !island.residents)
        return std::move(c).Finish();
    std::vector<std::pair<Position, std::size_t>> homes; // house cell, first resident
    for (std::size_t i = 0; i < island.residents->size(); ++i) {
        const auto& h = (*island.residents)[i].house;
        if (i < away.size() && away[i])
            continue;
        if (h && std::ranges::none_of(homes, [&](const auto& e) { return e.first.x == h->x && e.first.y == h->y; }))
            homes.emplace_back(*h, i);
    }
    std::ranges::stable_sort(homes, [](const auto& a, const auto& b) { return a.first.y < b.first.y; });
    const float u = MarkerUnit * k; // pixels per unit of the layout
    for (const auto& [cell, who] : homes) {
        const auto found = anchors.find({cell.x, cell.y});
        const Anchor a = found != anchors.end() ? found->second
                                                 : Anchor{float(cell.x) + 0.5f, float(cell.y) + 0.5f - 1.5f};
        const float ax = px(a.x, view.x0), ay = py(a.y); // y down from here
        const auto layer = [&](const Mask& m, float left, float top, float width, float height, bool mirror_right) {
            const int x0 = int(std::floor(left)), y0 = int(std::floor(top));
            const int x1 = int(std::ceil(left + width)), y1 = int(std::ceil(top + height));
            for (int y = y0; y < y1; ++y) {
                for (int x = x0; x < x1; ++x) {
                    float fx = (float(x) + 0.5f - left) / width, fy = (float(y) + 0.5f - top) / height;
                    if (fx < 0 || fy < 0 || fx >= 1 || fy >= 1)
                        continue;
                    if (mirror_right) // the window repeats its one frame, mirrored, on the right
                        fx = fx < 0.5f ? fx * 2 : (1 - fx) * 2;
                    const float cover = m.At(fx * float(m.width), fy * float(m.height));
                    c.Put(x, y, BalloonR, BalloonG, BalloonB, BalloonA * cover);
                }
            }
        };
        layer(line_, ax - LineW / 2 * u, ay - (LineFoot + LineH) * u, LineW * u, LineH * u, false);
        layer(balloon_, ax - BalloonW / 2 * u, ay - (BalloonY + BalloonH / 2) * u, BalloonW * u, BalloonH * u, true);
        // The face: the portrait from the game's list, else the game's silhouette on its light shape.
        const float d = FaceSize * u, fx = ax, fy = ay - FaceY * u, r = d / 2;
        const Picture* face = who < faces.size() ? faces[who] : nullptr;
        const auto& lin = Linear();
        const float step = FaceSpan / d;
        const int n = std::max(1, int(std::ceil(step)));
        for (int y = int(std::floor(fy - r)); y < int(std::ceil(fy + r)); ++y) {
            for (int x = int(std::floor(fx - r)); x < int(std::ceil(fx + r)); ++x) {
                const float qx = float(x) + 0.5f, qy = float(y) + 0.5f;
                const float cover = std::clamp(r + 0.5f - std::hypot(qx - fx, qy - fy), 0.f, 1.f);
                if (cover <= 0)
                    continue;
                if (!face || face->width == 0 || face->height == 0) {
                    c.Put(x, y, BackR, BackG, BackB, cover);
                    const float sx = (qx - (fx - 42.f / 236 * d)) / (1.2f * d / 236);
                    const float sy = (qy - (fy - 88.f / 236 * d)) / (1.2f * d / 236);
                    if (sx >= 0 && sy >= 0 && sx < float(silhouette_.width) && sy < float(silhouette_.height))
                        c.Put(x, y, InkR, InkG, InkB, SilhouetteA * cover * silhouette_.At(sx, sy));
                    continue;
                }
                float sr = 0, sg = 0, sb = 0;
                for (int j = 0; j < n; ++j) {
                    for (int i = 0; i < n; ++i) {
                        const float su = FaceU + (qx - fx + (float(i) + 0.5f) / float(n) - 0.5f) * step;
                        const float sv = FaceV + (qy - fy + (float(j) + 0.5f) / float(n) - 0.5f) * step;
                        const auto col = std::size_t(std::clamp(int(su), 0, int(face->width) - 1));
                        const auto row = std::size_t(std::clamp(int(sv), 0, int(face->height) - 1));
                        const auto* p = face->rgba.data() + (row * face->width + col) * 4;
                        sr += lin[p[0]], sg += lin[p[1]], sb += lin[p[2]];
                    }
                }
                const float m = 1 / float(n * n);
                c.Put(x, y, sr * m, sg * m, sb * m, cover);
            }
        }
    }
    return std::move(c).Finish();
}

} // namespace tlc
