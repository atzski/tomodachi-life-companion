// SPDX-License-Identifier: GPL-3.0-or-later
#include "raster.h"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace tlc {
namespace {

// Corners are rounded to 1/256 of a pixel and edges are tested in integers: the side of an edge a pixel
// is on is then exact, and the same for both triangles of the edge.
constexpr std::int64_t Sub = 256;
constexpr float Far = 1 << 20; // pixels; farther corners are not drawn

struct Corner {
    std::int64_t x = 0, y = 0;
    float height = 0;
    bool near = false;
};

// Turns a point of the mesh into the world.
struct Place {
    float c, s;
    Vec3 at;

    explicit Place(const Piece& p) : at{p.at} {
        // The map's quarter turns are exact, so that neighbouring pieces share their corners.
        const float quarter = p.turn / 90;
        if (quarter == std::round(quarter) && std::abs(quarter) < 1e6f) {
            const int q = int(quarter) & 3;
            c = q == 0 ? 1.f : q == 2 ? -1.f : 0.f;
            s = q == 1 ? 1.f : q == 3 ? -1.f : 0.f;
        } else {
            const float a = p.turn * std::numbers::pi_v<float> / 180;
            c = std::cos(a);
            s = std::sin(a);
        }
    }
    Vec3 Turn(Vec3 v) const { return {c * v.x + s * v.z, v.y, c * v.z - s * v.x}; }
    Vec3 Move(Vec3 v) const {
        const Vec3 t = Turn(v);
        return {t.x + at.x, t.y + at.y, t.z + at.z};
    }
};

std::array<float, 2> Project(Vec3 p, const View& v) {
    return {(p.x + v.lean_x * p.y) * v.scale, (p.z + v.lean_z * p.y) * v.scale};
}

const std::array<float, 256>& Linear() {
    static const auto table = [] {
        std::array<float, 256> t{};
        for (std::size_t i = 0; i < t.size(); ++i) { // IEC 61966-2-1
            const float v = float(i) / 255;
            t[i] = v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
        }
        return t;
    }();
    return table;
}

// A texture ready to be read: bilinear, repeated.
class Texels {
public:
    explicit Texels(const Paint& p) : paint_{p} {
        const Rgba* t = p.texture;
        if (t && t->width > 0 && t->height > 0 && t->pixels.size() == std::size_t(t->width) * std::size_t(t->height) * 4)
            image_ = t;
        for (std::size_t i = 0; i < 256; ++i)
            plain_[i] = float(i) / 255;
        light_ = image_ && image_->srgb ? Linear().data() : plain_.data();
    }
    bool Any() const { return image_ != nullptr; }

    float Alpha(float u, float v) const {
        const Spot s = At(u, v);
        float a = 0;
        for (int k = 0; k < 4; ++k)
            a += s.share[k] * float(s.texel[k][3]);
        return a / 255;
    }
    Band::Texel Color(float u, float v) const {
        Band::Texel out{paint_.color[0], paint_.color[1], paint_.color[2]};
        if (!image_)
            return out;
        const Spot s = At(u, v);
        float c[3]{};
        for (int k = 0; k < 4; ++k)
            for (int i = 0; i < 3; ++i)
                c[i] += s.share[k] * light_[s.texel[k][i]];
        return {out.r * c[0], out.g * c[1], out.b * c[2]};
    }

private:
    struct Spot {
        const std::uint8_t* texel[4];
        float share[4];
    };
    Spot At(float u, float v) const {
        const int w = image_->width, h = image_->height;
        const float x = (u - std::floor(u)) * float(w) - 0.5f, y = (v - std::floor(v)) * float(h) - 0.5f;
        const int fx = int(std::floor(x)), fy = int(std::floor(y));
        const float ax = x - float(fx), ay = y - float(fy);
        const int x0 = fx < 0 ? w - 1 : std::min(fx, w - 1), x1 = fx + 1 >= w ? 0 : fx + 1;
        const int y0 = fy < 0 ? h - 1 : std::min(fy, h - 1), y1 = fy + 1 >= h ? 0 : fy + 1;
        const std::uint8_t* p = image_->pixels.data();
        const auto at = [&](int a, int b) { return p + (std::size_t(b) * std::size_t(w) + std::size_t(a)) * 4; };
        return {{at(x0, y0), at(x1, y0), at(x0, y1), at(x1, y1)},
                {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay}};
    }

    const Paint& paint_;
    const Rgba* image_ = nullptr;
    const float* light_;
    std::array<float, 256> plain_;
};

// Calls visit(pixel, share1, share2, i0, i1, i2, height) for every pixel centre inside every triangle.
// The shares are those of the second and third corners. Nothing is drawn for a mesh that does not hold together.
template <typename Visit>
void Scan(const Piece& piece, const View& view, int width, int top, int height, bool cull, Visit&& visit) {
    if (!piece.mesh || width <= 0 || height <= 0)
        return;
    const auto& mesh = *piece.mesh;
    const Place place{piece};
    std::vector<Corner> corners(mesh.at.size());
    for (std::size_t i = 0; i < corners.size(); ++i) {
        const Vec3 p = place.Move(mesh.at[i]);
        const auto s = Project(p, view);
        const bool near = std::abs(s[0]) < Far && std::abs(s[1]) < Far && std::isfinite(p.y); // false for NaN
        corners[i] = {near ? std::llround(s[0] * float(Sub)) : 0, near ? std::llround(s[1] * float(Sub)) : 0, p.y,
                      near};
    }
    constexpr std::int64_t Half = Sub / 2;
    const std::int64_t last_x = width - 1, last_y = std::int64_t(top) + height - 1;
    for (std::size_t t = 0; t + 2 < mesh.index.size(); t += 3) {
        std::uint32_t i[3]{mesh.index[t], mesh.index[t + 1], mesh.index[t + 2]};
        if (i[0] >= corners.size() || i[1] >= corners.size() || i[2] >= corners.size())
            continue;
        const Corner *a = &corners[i[0]], *b = &corners[i[1]], *c = &corners[i[2]];
        if (!a->near || !b->near || !c->near)
            continue;
        std::int64_t area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);
        if (area == 0 || (cull && area > 0)) // the game's front faces are anticlockwise: negative, y down
            continue;
        if (area < 0) { // always clockwise below
            std::swap(b, c);
            std::swap(i[1], i[2]);
            area = -area;
        }
        // Pixels whose centre can be inside.
        const auto first = [](std::int64_t v) { return (v - Half + Sub - 1) >> 8; };
        const auto last = [](std::int64_t v) { return (v - Half) >> 8; };
        const std::int64_t x0 = std::max<std::int64_t>(first(std::min({a->x, b->x, c->x})), 0),
                           x1 = std::min(last(std::max({a->x, b->x, c->x})), last_x),
                           y0 = std::max<std::int64_t>(first(std::min({a->y, b->y, c->y})), top),
                           y1 = std::min(last(std::max({a->y, b->y, c->y})), last_y);
        if (x0 > x1 || y0 > y1)
            continue;
        // Edge opposite each corner: positive inside. A centre exactly on an edge belongs to the triangle
        // whose top or left edge it is.
        struct Edge {
            std::int64_t dx, dy, row, bias;
        } edge[3];
        const Corner* from[3]{b, c, a};
        const Corner* to[3]{c, a, b};
        const std::int64_t px = x0 * Sub + Half, py = y0 * Sub + Half;
        for (int k = 0; k < 3; ++k) {
            const std::int64_t ex = to[k]->x - from[k]->x, ey = to[k]->y - from[k]->y;
            const bool top_left = ey < 0 || (ey == 0 && ex > 0);
            edge[k] = {-ey * Sub, ex * Sub, ex * (py - from[k]->y) - ey * (px - from[k]->x), top_left ? 0 : -1};
        }
        const float unit = 1 / float(area), dh1 = b->height - a->height, dh2 = c->height - a->height;
        for (std::int64_t y = y0; y <= y1; ++y) {
            std::int64_t w0 = edge[0].row, w1 = edge[1].row, w2 = edge[2].row;
            const std::size_t line = std::size_t(y - top) * std::size_t(width);
            for (std::int64_t x = x0; x <= x1; ++x) {
                if (((w0 + edge[0].bias) | (w1 + edge[1].bias) | (w2 + edge[2].bias)) >= 0) {
                    const float s1 = float(w1) * unit, s2 = float(w2) * unit;
                    visit(line + std::size_t(x), s1, s2, i, a->height + s1 * dh1 + s2 * dh2);
                }
                w0 += edge[0].dx;
                w1 += edge[1].dx;
                w2 += edge[2].dx;
            }
            for (auto& e : edge)
                e.row += e.dy;
        }
    }
}

Vec2 Mix(const std::vector<Vec2>& v, const std::uint32_t (&i)[3], float s1, float s2) {
    const Vec2 &a = v[i[0]], &b = v[i[1]], &c = v[i[2]];
    return {a.x + s1 * (b.x - a.x) + s2 * (c.x - a.x), a.y + s1 * (b.y - a.y) + s2 * (c.y - a.y)};
}

// The texture coordinates of a piece: all of them, or none when the mesh has no such set.
const std::vector<Vec2>* Coordinates(const Piece& p, int set) {
    if (!p.mesh || set < 0 || set > 2)
        return nullptr;
    const auto& uv = p.mesh->uv[std::size_t(set)];
    return uv.size() == p.mesh->at.size() ? &uv : nullptr;
}

bool Holds(const Band& b) {
    const std::size_t n = std::size_t(std::max(b.width, 0)) * std::size_t(std::max(b.height, 0));
    return b.depth.size() == n && b.color.size() == n && b.normal.size() == n && b.id.size() == n;
}

} // namespace

void Band::Reset(int w, int from, int h, float floor, bool own_light) {
    width = std::max(w, 0);
    top = from;
    height = std::max(h, 0);
    const std::size_t n = std::size_t(width) * std::size_t(height);
    depth.assign(n, floor);
    color.assign(n, {});
    normal.assign(n, {0, 127, 0, 0});
    id.assign(n, 0);
    glow.assign(own_light ? n : 0, {});
    through.assign(own_light ? n : 0, {});
}

void ShadowMap::Reset(int w, int h) {
    width = std::max(w, 0);
    height = std::max(h, 0);
    top.assign(std::size_t(width) * std::size_t(height), 0);
}

std::uint16_t ShadowMap::Pack(float y) {
    return std::uint16_t(std::clamp((y - Lowest) / Step, 0.f, 65535.f));
}

float ShadowMap::At(int x, int y) const {
    if (x < 0 || y < 0 || x >= width || y >= height)
        return Lowest;
    return Lowest + Step * float(top[std::size_t(y) * std::size_t(width) + std::size_t(x)]);
}

std::pair<int, int> Raster::Lines(const Piece& piece, const View& view) {
    if (!piece.mesh || piece.mesh->at.empty())
        return {0, 0};
    const Place place{piece};
    float low = Far, high = -Far;
    for (const auto& p : piece.mesh->at) {
        const float y = Project(place.Move(p), view)[1];
        low = std::min(low, y);
        high = std::max(high, y);
    }
    if (!(low <= high))
        return {0, 0};
    return {int(std::floor(std::max(low, -Far))) - 1, int(std::ceil(std::min(high, Far))) + 1};
}

std::size_t Raster::Solid(const Piece& piece, const View& view, Band& band) {
    if (!Holds(band) || !piece.mesh || piece.mesh->normal.size() != piece.mesh->at.size())
        return 0;
    const Texels texels{piece.paint};
    const auto* uv = texels.Any() ? Coordinates(piece, piece.uv) : nullptr;
    const auto& normals = piece.mesh->normal;
    const Place place{piece};
    const bool cut = piece.paint.cut_out && texels.Any();
    const bool own_light = band.glow.size() == band.color.size() && band.through.size() == band.color.size();
    Paint glow;
    glow.texture = piece.paint.glow;
    glow.color = piece.paint.glow_color;
    const Texels lamp{glow};
    const auto* lamp_uv = own_light && lamp.Any() ? Coordinates(piece, piece.paint.glow_uv) : nullptr;
    const Band::Texel through{piece.paint.through[0], piece.paint.through[1], piece.paint.through[2]};
    std::size_t drawn = 0;
    Scan(piece, view, band.width, band.top, band.height, !piece.paint.both,
         [&](std::size_t at, float s1, float s2, const std::uint32_t (&i)[3], float height) {
             if (!(height > band.depth[at]))
                 return;
             const Vec2 t = uv ? Mix(*uv, i, s1, s2) : Vec2{};
             if (cut && texels.Alpha(t.x, t.y) < CutOut)
                 return;
             band.depth[at] = height;
             band.color[at] = texels.Color(t.x, t.y);
             const Vec3 &a = normals[i[0]], &b = normals[i[1]], &c = normals[i[2]];
             const float s0 = 1 - s1 - s2;
             const Vec3 n = place.Turn({s0 * a.x + s1 * b.x + s2 * c.x, s0 * a.y + s1 * b.y + s2 * c.y,
                                        s0 * a.z + s1 * b.z + s2 * c.z});
             const float length = std::sqrt(n.x * n.x + n.y * n.y + n.z * n.z);
             const auto pack = [&](float v) { return std::int8_t(std::lround(std::clamp(v / length, -1.f, 1.f) * 127)); };
             band.normal[at] = length > 1e-6f ? std::array<std::int8_t, 4>{pack(n.x), pack(n.y), pack(n.z), 0}
                                              : std::array<std::int8_t, 4>{0, 127, 0, 0};
             band.id[at] = piece.id;
             if (own_light) {
                 const Vec2 g = lamp_uv ? Mix(*lamp_uv, i, s1, s2) : Vec2{};
                 band.glow[at] = lamp_uv ? lamp.Color(g.x, g.y) : Band::Texel{};
                 band.through[at] = through;
             }
             ++drawn;
         });
    return drawn;
}

std::size_t Raster::Blend(const Piece& piece, const View& view, Band& band) {
    if (!Holds(band))
        return 0;
    const Texels texels{piece.paint};
    const auto* uv = texels.Any() ? Coordinates(piece, piece.uv) : nullptr;
    std::size_t drawn = 0;
    Scan(piece, view, band.width, band.top, band.height, !piece.paint.both,
         [&](std::size_t at, float s1, float s2, const std::uint32_t (&i)[3], float height) {
             if (!(height > band.depth[at]))
                 return;
             const Vec2 t = uv ? Mix(*uv, i, s1, s2) : Vec2{};
             const float a = texels.Any() ? texels.Alpha(t.x, t.y) : 1;
             if (piece.paint.cut_out && a < CutOut)
                 return;
             auto over = texels.Color(t.x, t.y);
             if (piece.paint.light) {
                 const auto lit = piece.paint.light->Flat({over.r, over.g, over.b});
                 over = {lit[0], lit[1], lit[2]};
             }
             auto& c = band.color[at];
             c = {c.r + (over.r - c.r) * a, c.g + (over.g - c.g) * a, c.b + (over.b - c.b) * a};
             ++drawn;
         });
    return drawn;
}

std::size_t Raster::Shadow(const Piece& piece, const View& view, ShadowMap& map) {
    if (map.top.size() != std::size_t(map.width) * std::size_t(map.height))
        return 0;
    const Texels texels{piece.paint};
    const auto* uv = texels.Any() ? Coordinates(piece, piece.uv) : nullptr;
    const bool cut = piece.paint.cut_out && texels.Any();
    std::size_t drawn = 0;
    Scan(piece, view, map.width, 0, map.height, false,
         [&](std::size_t at, float s1, float s2, const std::uint32_t (&i)[3], float height) {
             const std::uint16_t packed = ShadowMap::Pack(height);
             if (packed <= map.top[at])
                 return;
             if (cut) {
                 const Vec2 t = uv ? Mix(*uv, i, s1, s2) : Vec2{};
                 if (texels.Alpha(t.x, t.y) < CutOut)
                     return;
             }
             map.top[at] = packed;
             ++drawn;
         });
    return drawn;
}

} // namespace tlc
