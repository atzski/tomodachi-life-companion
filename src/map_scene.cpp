// SPDX-License-Identifier: GPL-3.0-or-later
#include "map_scene.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <numbers>
#include <unordered_map>

#include "creations.h"
#include "island_map.h"
#include "profile.h"
#include "save_container.h"
#include "zstd_decode.h"

namespace tlc {
namespace {

constexpr std::size_t MaxModel = 64 * 1024 * 1024;
constexpr float Glow = 0.3f; // part of an "_e0" light texture shown as a colour: our choice
constexpr float Through = 0.4f; // sun that comes through a leaf, for a transmission of 1: fitted (daylight.cpp)

// sRGB transfer functions of IEC 61966-2-1.
float ToLinear(std::uint8_t v, bool srgb) {
    const float f = float(v) / 255;
    return !srgb ? f : f <= 0.04045f ? f / 12.92f : std::pow((f + 0.055f) / 1.055f, 2.4f);
}
std::uint8_t ToSrgb(float v) {
    v = std::clamp(v, 0.f, 1.f);
    v = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f;
    return std::uint8_t(std::lround(v * 255));
}

// The colours of a house: the red of `mask` is the place along one line of a gradient, whose 16 lines
// are the 16 personalities. Without a line: the same shades in grey (our choice), never another's colour.
Rgba Gradient(const Rgba& mask, const Rgba& gradient, std::optional<std::uint8_t> row) {
    Rgba out{mask.width, mask.height, true, mask.pixels};
    std::array<std::array<std::uint8_t, 3>, 256> shade{};
    const int line = int((float(row.value_or(0)) + 0.5f) * float(gradient.height) / 16);
    for (std::size_t v = 0; v < 256; ++v) {
        const float x = float(v) / 255 * float(gradient.width - 1);
        const int a = int(x), b = std::min(a + 1, gradient.width - 1);
        for (std::size_t k = 0; k < 3; ++k) {
            const auto at = [&](int c) {
                return ToLinear(gradient.pixels[(std::size_t(line) * std::size_t(gradient.width) + std::size_t(c)) * 4 + k],
                                gradient.srgb);
            };
            shade[v][k] = row ? ToSrgb(at(a) + (at(b) - at(a)) * (x - float(a))) : std::uint8_t(96 + v / 2);
        }
    }
    for (std::size_t p = 0; p < out.pixels.size(); p += 4) {
        std::copy_n(shade[mask.pixels[p]].data(), 3, out.pixels.data() + p);
        out.pixels[p + 3] = 255;
    }
    return out;
}

// `color` (white without one) with the red of `alpha` as its alpha, read at the same place.
Rgba WithAlpha(const Rgba* color, const Rgba& alpha) {
    Rgba out = color ? *color : Rgba{alpha.width, alpha.height, false, ByteVector(alpha.pixels.size(), 255)};
    for (int y = 0; y < out.height; ++y)
        for (int x = 0; x < out.width; ++x) {
            const int ax = int((2 * std::int64_t(x) + 1) * alpha.width / (2 * std::int64_t(out.width))),
                      ay = int((2 * std::int64_t(y) + 1) * alpha.height / (2 * std::int64_t(out.height)));
            out.pixels[(std::size_t(y) * std::size_t(out.width) + std::size_t(x)) * 4 + 3] =
                alpha.pixels[(std::size_t(ay) * std::size_t(alpha.width) + std::size_t(ax)) * 4];
        }
    return out;
}

} // namespace

ModelStore::ModelStore(CatalogReader read, AstcDecoder astc, int side, const Light& light)
    : read_{std::move(read)}, astc_{astc}, side_{side}, light_{light} {}

const ByteVector* ModelStore::File(const std::string& file) {
    if (file_name_ != file) {
        file_name_ = file;
        file_.reset();
        if (const auto packed = read_(ModelRef{file, {}}.Path()))
            file_ = ZstdDecode(*packed, MaxModel);
    }
    return file_ ? &*file_ : nullptr;
}

std::vector<std::string> ModelStore::Names(const std::string& file) {
    const auto* bytes = File(file);
    return bytes ? ModelNames(*bytes) : std::vector<std::string>{};
}

const Model* ModelStore::Shape(const ModelRef& ref, int lod) {
    const auto [slot, added] = models_.try_emplace({ref.file, ref.fmdl, lod});
    if (added)
        if (const auto* bytes = File(ref.file))
            if (auto model = ReadModel(*bytes, ref.fmdl, lod))
                slot->second = std::make_unique<Model>(std::move(*model));
    return slot->second.get();
}

const Rgba* ModelStore::Painted(const std::string& key, std::optional<Rgba> image) {
    auto& slot = textures_[key];
    if (!slot && image)
        slot = std::make_unique<Rgba>(std::move(*image));
    return slot.get();
}

const Rgba* ModelStore::Texture(std::string_view name, int variation) {
    if (name.empty())
        return nullptr;
    std::string exact{name};
    // "Cliff00_Alb.00" names the first of several files; a name without a number may also have them.
    const auto dot = exact.rfind('.');
    const std::string stem = exact.substr(0, dot);
    if (variation > 0 && variation < 100 && dot != exact.npos)
        exact = stem + '.' + char('0' + variation / 10) + char('0' + variation % 10);
    if (const auto found = textures_.find(exact); found != textures_.end())
        return found->second.get();
    for (const auto& file : {exact, exact + ".00", stem + ".00", stem}) {
        const auto packed = read_("Tex/" + file + ".bntx.zs");
        const auto plain = packed ? ZstdDecode(*packed, MaxModel) : std::nullopt;
        if (auto image = plain ? BntxImage(*plain, "", astc_, side_) : std::nullopt)
            return Painted(exact, std::move(image));
    }
    return Painted(exact, std::nullopt);
}

// Whether a material shows the light it gives. Not the windows of the houses: in the game they tell who is home.
bool ModelStore::Lit(const ModelMaterial& m, const std::array<float, 3>& gives) const {
    return light_.graded && (gives[0] > 0 || gives[1] > 0 || gives[2] > 0) &&
           m.name.find("WindowLight") == std::string::npos;
}

// What each material shows, as measured on the models of the map. nullopt: a texture is missing.
std::optional<ScenePart> ModelStore::Dress(const ModelMesh& mesh, const ModelMaterial& m, const ModelLook& look) {
    using Mode = ModelMaterial::Mode;
    ScenePart out;
    out.mesh = &mesh;
    out.seen = !m.shadow_only;
    out.blend = m.mode == Mode::Translucent || m.mode == Mode::Custom;
    out.casts = (m.casts && !out.blend) || m.shadow_only;
    out.paint.both = m.both;
    out.paint.color = m.color;
    if (light_.graded && m.own.shaded && out.blend)
        out.paint.light = &light_;
    const auto albedo = m.Texture("_a0"), light = m.Texture("_e0"), cut = m.Texture("_alp0"),
               gradient = m.Texture("user1"), along = m.Texture("user0");
    std::string key;
    const Rgba* image = nullptr;
    if (gradient.ends_with("_Cgr")) {
        key = std::string(along) + "|" + std::string(gradient) + "|" +
              (look.color_row ? std::to_string(*look.color_row) : "grey");
        if (const auto found = textures_.find(key); found != textures_.end()) {
            image = found->second.get();
        } else {
            const Rgba *mask = Texture(along, 0), *lines = Texture(gradient, 0);
            if (mask && lines && look.color_row.value_or(0) < 16)
                image = Painted(key, Gradient(*mask, *lines, look.color_row));
        }
        if (!image)
            return std::nullopt;
    } else if (!albedo.empty()) {
        key = std::string(albedo) + "." + std::to_string(look.variation);
        image = Texture(albedo, look.variation);
        if (!image)
            return std::nullopt;
    } else if (const auto& gives = light_.night ? m.own.night_emission : m.own.emission;
               !light.empty() && Lit(m, gives)) {
        key = "lamp"; // nothing but its own light, below, over the plain colour of the material
    } else if (!light.empty()) {
        key = light;
        image = Texture(light, 0);
        if (!image)
            return std::nullopt;
        out.paint.color = {Glow, Glow, Glow};
        out.uv = mesh.uv[1].empty() ? 0 : 1;
    }
    if (light_.graded) {
        const auto& gives = light_.night ? m.own.night_emission : m.own.emission;
        if (!light.empty() && Lit(m, gives)) {
            out.paint.glow = Texture(light, 0);
            if (!out.paint.glow)
                return std::nullopt;
            out.paint.glow_uv = mesh.uv[std::size_t(m.own.emission_uv)].empty() ? 0 : m.own.emission_uv;
            for (std::size_t k = 0; k < 3; ++k)
                out.paint.glow_color[k] = gives[k] * light_.emission;
        }
        out.paint.through = m.own.through;
        for (auto& v : out.paint.through)
            v *= Through;
    }
    if (!cut.empty() && m.mode != Mode::Opaque) {
        const Rgba* alpha = Texture(cut, 0);
        if (!alpha)
            return std::nullopt;
        key += "|" + std::string(cut);
        const auto found = textures_.find(key);
        image = found != textures_.end() ? found->second.get() : Painted(key, WithAlpha(image, *alpha));
    }
    out.paint.texture = image;
    out.paint.cut_out = !out.blend && (m.mode == Mode::Mask || !cut.empty()) && m.mode != Mode::Opaque;
    return out;
}

const std::vector<ScenePart>* ModelStore::Get(const ModelRef& ref, const ModelLook& look) {
    const auto [slot, added] = dressed_.try_emplace({ref.file, ref.fmdl, look});
    if (added) {
        const Model* model = Shape(ref, look.lod);
        if (!model)
            return nullptr;
        std::vector<ScenePart> parts;
        for (const auto& mesh : model->meshes) {
            const auto& material = model->materials[mesh.material];
            // "Dummy_..." stands for a picture the game puts there as it runs (a photo, a drawing of the
            // player's): there is no such file, and nothing true to show.
            if (material.Texture("_a0").starts_with("Dummy_")) {
                if (look.creation) { // the player's own drawing: known, and laid as the model says
                    ScenePart part;
                    part.mesh = &mesh;
                    part.casts = material.casts;
                    part.paint.both = material.both;
                    part.paint.color = material.color;
                    part.paint.texture = look.creation;
                    parts.push_back(part);
                }
                continue;
            }
            auto part = Dress(mesh, material, look);
            if (part) {
                parts.push_back(*part);
            } else if (!material.shadow_only && material.mode != ModelMaterial::Mode::Translucent &&
                       material.mode != ModelMaterial::Mode::Custom) {
                return nullptr; // a glass that cannot be read is left out, a wall is not
            }
        }
        slot->second = std::move(parts);
    }
    return slot->second ? &*slot->second : nullptr;
}

std::size_t ModelStore::Bytes() const {
    std::size_t n = file_ ? file_->capacity() : 0;
    for (const auto& [key, model] : models_)
        if (model)
            for (const auto& m : model->meshes) {
                n += (m.at.capacity() + m.normal.capacity()) * sizeof(Vec3) + m.index.capacity() * 4;
                for (const auto& uv : m.uv)
                    n += uv.capacity() * sizeof(Vec2);
            }
    for (const auto& [key, image] : textures_)
        n += image ? image->pixels.capacity() : 0;
    return n;
}

// ---- The island ----------------------------------------------------------------------------------
namespace {

constexpr int W = int(MapWidth), H = int(MapHeight);
constexpr int CreationPriority = 50000; // FloorModel "UGC", Priority
constexpr int Samples = 2; // per side of a pixel: 1 is four times cheaper and shows its edges (ours)
constexpr float PxUnit = MapCellPx / 2.f, SampleUnit = PxUnit * Samples; // a cell is 2 units
constexpr int CellSamples = MapCellPx * Samples;
constexpr int BandPx = 50; // lines of the picture drawn at a time
constexpr float Tilt = 1;   // how far up a unit of height goes, in units of ground (ours)

// Heights in units, deduced from the models of the coasts and a capture of the game.
constexpr float BeachY = -1, SeaY = -1.07f, NoGround = -9;

// Shadows go a height to the north and 0.9 to the east, at every hour: the game's sun by the hour is not known.
constexpr float ShadowEast = 0.9f, ShadowNorth = 1, ShadowBias = 0.06f;

// The sea by its distance to the beaches, in cells. Near tints measured on a capture; distances are ours.
constexpr std::array<std::pair<float, std::uint32_t>, 7> SeaRamp{
    {{0.f, 0x9AE2C8}, {1.5f, 0x86D2C6}, {3.5f, 0x72C3D0}, {6.f, 0x62AFCA}, {9.f, 0x58A0C4}, {14.f, 0x4D90BB}, {24.f, 0x4583B1}}};
constexpr std::uint32_t FoamColor = 0xF1F7F2;
constexpr float SeaShade = 0.38f;         // part of the sun the water shows (ours)
constexpr int FieldCell = 4, FieldPx = 4; // samples of a distance per cell; pixels per sample of the sea

constexpr std::uint32_t Weed = Murmur3("ObjWeed"), House = Murmur3("HouseOneRoom"), Park = Murmur3("FacilityFountainPark");

using Color = Band::Texel;
Color operator*(Color a, float k) {
    return {a.r * k, a.g * k, a.b * k};
}
float Lerp(float a, float b, float t) {
    return a + (b - a) * t;
}
Color Lerp(Color a, Color b, float t) {
    return {Lerp(a.r, b.r, t), Lerp(a.g, b.g, t), Lerp(a.b, b.b, t)};
}
float Unit(float v) {
    return v > 0 ? std::min(v, 1.f) : 0.f; // 0 for NaN
}
Color LinearOf(std::uint32_t rgb) {
    return {ToLinear(std::uint8_t(rgb >> 16), true), ToLinear(std::uint8_t(rgb >> 8), true),
            ToLinear(std::uint8_t(rgb), true)};
}
// facing, lit: how much of the sun the place faces, and gets; front: how much the place faces the south.
Color Toned(const Light& l, Color albedo, float up, float facing, float lit, float front, Color glow, Color through) {
    const float sky = 0.75f + 0.25f * up;
    const auto come = [&](float paint, std::size_t k, float own, float leaf) {
        return paint * (l.sky[k] * sky + (l.sun[k] * facing * lit + l.front[k] * front)) + (leaf * l.sun[k] + own) + l.haze[k];
    };
    const auto seen = l.Seen({come(albedo.r, 0, glow.r, through.r), come(albedo.g, 1, glow.g, through.g),
                              come(albedo.b, 2, glow.b, through.b)});
    return {seen[0], seen[1], seen[2]};
}
float Facing(const std::array<std::int8_t, 4>& n) {
    static const float length = std::sqrt(1 + ShadowEast * ShadowEast + ShadowNorth * ShadowNorth);
    return std::max(0.f, (float(n[1]) - ShadowEast * float(n[0]) + ShadowNorth * float(n[2])) / 127 / length);
}
// Linear 0-1 to sRGB 0-255, not rounded.
float Encoded(float v) {
    static const auto table = [] {
        std::array<float, 4098> t{};
        for (std::size_t i = 0; i < t.size(); ++i) {
            const float l = float(i) / 4096;
            t[i] = 255 * std::min(1.f, l <= 0.0031308f ? l * 12.92f : 1.055f * std::pow(l, 1 / 2.4f) - 0.055f);
        }
        return t;
    }();
    const float x = Unit(v) * 4096;
    const auto i = std::size_t(x);
    return Lerp(table[i], table[i + 1], x - float(i));
}

std::uint32_t Hash(int x, int y, std::uint32_t seed) {
    std::uint32_t h = std::uint32_t(x) * 0x9E3779B1u ^ std::uint32_t(y) * 0x85EBCA77u ^ seed * 0xC2B2AE3Du;
    h = (h ^ h >> 15) * 0x2C1B3C6Du;
    h = (h ^ h >> 12) * 0x297A2D39u;
    return h ^ h >> 15;
}
float Random(int x, int y, std::uint32_t seed) { // in [0, 1)
    return float(Hash(x, y, seed) >> 8) / float(1 << 24);
}
// Values drawn at whole numbers, joined smoothly: no wave, no period.
float Noise(float x, float y, std::uint32_t seed) {
    const float fx = std::floor(x), fy = std::floor(y);
    const int ix = int(fx), iy = int(fy);
    const auto ease = [](float t) { return t * t * (3 - 2 * t); };
    const float tx = ease(x - fx), ty = ease(y - fy);
    return Lerp(Lerp(Random(ix, iy, seed), Random(ix + 1, iy, seed), tx),
                Lerp(Random(ix, iy + 1, seed), Random(ix + 1, iy + 1, seed), tx), ty);
}

// A value every 1 / FieldCell of a cell over the grid.
struct Field {
    static constexpr int Wide = W * FieldCell, High = H * FieldCell;
    std::vector<float> v = std::vector<float>(std::size_t(Wide) * High);

    float& Put(int x, int y) { return v[std::size_t(y) * Wide + std::size_t(x)]; }
    float Get(int x, int y) const {
        return v[std::size_t(std::clamp(y, 0, High - 1)) * Wide + std::size_t(std::clamp(x, 0, Wide - 1))];
    }
    float At(float cell_x, float cell_y) const {
        const float x = cell_x * FieldCell - 0.5f, y = cell_y * FieldCell - 0.5f;
        const float fx = std::floor(x), fy = std::floor(y);
        const int ix = int(fx), iy = int(fy);
        return Lerp(Lerp(Get(ix, iy), Get(ix + 1, iy), x - fx), Lerp(Get(ix, iy + 1), Get(ix + 1, iy + 1), x - fx), y - fy);
    }
};

// A field softened by a bell of `sigma` cells.
Field Softened(Field from, float sigma) {
    const int reach = int(std::ceil(sigma * FieldCell * 2.5f));
    std::vector<float> weight;
    float sum = 0;
    for (int i = -reach; i <= reach; ++i) {
        weight.push_back(std::exp(-float(i * i) / (2 * sigma * sigma * FieldCell * FieldCell)));
        sum += weight.back();
    }
    for (const bool across : {true, false}) {
        Field to;
        for (int y = 0; y < Field::High; ++y)
            for (int x = 0; x < Field::Wide; ++x) {
                float s = 0;
                for (int i = -reach; i <= reach; ++i)
                    s += weight[std::size_t(i + reach)] * (across ? from.Get(x + i, y) : from.Get(x, y + i));
                to.Put(x, y) = s / sum;
            }
        from = std::move(to);
    }
    return from;
}

// Distance in cells to the nearest cell where `in` holds, as far as the last tint of the sea.
template <class In>
Field DistanceTo(In in) {
    constexpr int Reach = 24 * FieldCell;
    Field down, out;
    for (int x = 0; x < Field::Wide; ++x) { // to the nearest one of the column
        float d = Reach;
        for (int y = 0; y < Field::High; ++y)
            down.Put(x, y) = d = in(x / FieldCell, y / FieldCell) ? 0 : std::min(d + 1, float(Reach));
        d = Reach;
        for (int y = Field::High - 1; y >= 0; --y)
            down.Put(x, y) = d = std::min(down.Put(x, y), d + 1);
    }
    for (int y = 0; y < Field::High; ++y) {
        const float* line = &down.Put(0, y);
        for (int x = 0; x < Field::Wide; ++x) {
            float best = float(Reach) * Reach;
            const int to = std::min(Field::Wide - 1, x + Reach);
            for (int i = std::max(0, x - Reach); i <= to; ++i)
                best = std::min(best, float((i - x) * (i - x)) + line[i] * line[i]);
            out.Put(x, y) = std::sqrt(best) / FieldCell;
        }
    }
    return out;
}

// What a floor is (FloorModel): the sea and the shore have no texture, the beach is the only lowland floor
// that has one, and what has neither texture nor lowland is unknown (UGC): hatched, as on the quick map.
enum class Role : std::uint8_t { Sea, Shore, Beach, Land, Unknown };
struct Floor {
    Role role = Role::Unknown;
    bool road = false;
    std::int32_t priority = 0;
    int edges = -1;
    std::vector<Color> texels; // one repeat, a texel per sample
};

class Scene {
public:
    Scene(const Island& island, const Catalog& catalog, const CatalogReader& read, const AstcDecoder& astc,
          const std::atomic<bool>& stop, const Light& light)
        : island_{island}, catalog_{catalog}, read_{read}, astc_{astc}, stop_{stop}, light_{light},
          models_{read, astc, 256, light} {}

    std::optional<MapGround> Draw() {
        const auto start = Clock::now();
        out_.placed.resize(island_.placed ? island_.placed->size() : 0);
        if (!Floors() || !Coasts())
            return std::nullopt;
        Curbs();
        Objects();
        if (stop_)
            return std::nullopt;
        out_.counts.load_ms = Ms(start);
        const auto shade = Clock::now();
        Shadows();
        Sea();
        if (stop_) // what the bands read may be missing
            return std::nullopt;
        out_.counts.shadow_ms = Ms(shade);
        const auto draw = Clock::now();
        if (!Paint())
            return std::nullopt;
        out_.counts.draw_ms = Ms(draw);
        out_.counts.models = models_.Models();
        out_.counts.textures = models_.Textures();
        return std::move(out_);
    }

private:
    using Clock = std::chrono::steady_clock;
    struct Tile {
        std::int16_t floor[4]{}; // lowest first
        std::uint8_t bits[4]{}, count = 0;
    };
    struct Seen {
        Piece piece;
        std::pair<int, int> lines;
    };
    static constexpr View MapLean{SampleUnit, 0, -Tilt};

    static int Ms(Clock::time_point from) {
        return int(std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - from).count());
    }

    // The grid, its border repeated beyond it.
    int Index(int x, int y) const {
        return cells_[std::size_t(std::clamp(y, 0, H - 1)) * W + std::size_t(std::clamp(x, 0, W - 1))];
    }
    const Floor& At(int x, int y) const { return floors_[std::size_t(Index(x, y))]; }
    static bool High(Role r) { return r == Role::Land || r == Role::Unknown; }
    bool Land(int x, int y) const { return High(At(x, y).role); }

    std::optional<Rgba> Texture(const std::string& name, int side) const {
        const auto packed = read_("Tex/" + name + ".bntx.zs");
        const auto plain = packed ? ZstdDecode(*packed, MaxModel) : std::nullopt;
        return plain ? BntxImage(*plain, "", astc_, side) : std::nullopt;
    }

    bool Floors() {
        if (!island_.floor || island_.floor->size() != std::size_t(W) * H)
            return false;
        style_ = LoadMapStyle(read_);
        // One floor texture covers that many cells (GridUVScale). Its turn (GridUVRotate) is not applied:
        // its direction is unknown.
        tile_ = std::clamp(int(std::lround(style_.ground_repeat.value_or(4) * CellSamples)), CellSamples, 8 * CellSamples);
        std::unordered_map<std::uint32_t, int> known;
        std::map<std::string, int> edge_sets;
        cells_.resize(std::size_t(W) * H);
        for (int x = 0; x < W; ++x)
            for (int y = 0; y < H; ++y) {
                const auto hash = (*island_.floor)[std::size_t(x) * MapHeight + std::size_t(y)];
                const auto [it, added] = known.emplace(hash, int(floors_.size()));
                if (added) {
                    if (stop_)
                        return false;
                    auto floor = Read(hash, edge_sets);
                    if (!floor)
                        return false;
                    floors_.push_back(std::move(*floor));
                }
                cells_[std::size_t(y) * W + std::size_t(x)] = std::int16_t(it->second);
            }
        // The grid shifted by half a cell: a tile joins the middles of four cells. A low cell takes the
        // floor of the land beside it: the coping hides the edge.
        tiles_.resize(std::size_t(W + 1) * (H + 1));
        for (int y = 0; y <= H; ++y)
            for (int x = 0; x <= W; ++x) {
                int look[4], use[4];
                for (int i = 0; i < 4; ++i) {
                    look[i] = Index(x - 1 + (i & 1), y - 1 + (i >> 1));
                    if (floors_[std::size_t(look[i])].role != Role::Land)
                        look[i] = -1;
                }
                for (int i = 0; i < 4; ++i) {
                    use[i] = look[i];
                    for (const int j : {i ^ 1, i ^ 2, i ^ 3})
                        use[i] = use[i] < 0 ? look[j] : use[i];
                }
                const auto rank = [&](int f) { return std::pair{floors_[std::size_t(f)].priority, f}; };
                Tile& t = tiles_[std::size_t(y) * (W + 1) + std::size_t(x)];
                for (const int f : use)
                    if (f >= 0 && std::find(t.floor, t.floor + t.count, f) == t.floor + t.count)
                        t.floor[t.count++] = std::int16_t(f);
                std::sort(t.floor, t.floor + t.count, [&](int a, int b) { return rank(a) < rank(b); });
                for (int k = 0; k < t.count; ++k)
                    for (int i = 0; i < 4; ++i)
                        if (use[i] >= 0 && rank(use[i]) >= rank(t.floor[k]))
                            t.bits[k] = std::uint8_t(t.bits[k] | 1 << i);
            }
        return true;
    }

    // nullopt: a texture that should be there cannot be read.
    std::optional<Floor> Read(std::uint32_t hash, std::map<std::string, int>& edge_sets) {
        Floor f;
        // The player's own floor (FloorModel "UGC"): one drawing for each cell, not turned, straight sides,
        // over every other floor. Without a readable drawing: hatched, as before.
        if (const auto* made = island_.creations ? island_.creations->Find(hash) : nullptr) {
            const auto cover = CreationCover(*made, CellSamples);
            if (!cover)
                return f;
            f.role = Role::Land;
            f.priority = CreationPriority;
            f.texels.resize(std::size_t(tile_) * std::size_t(tile_));
            for (std::size_t i = 0; i < f.texels.size(); ++i) {
                const std::size_t x = i % std::size_t(tile_) % CellSamples, y = i / std::size_t(tile_) % CellSamples;
                const auto* p = cover->pixels.data() + (y * CellSamples + x) * 4;
                f.texels[i] = {ToLinear(p[0], false), ToLinear(p[1], false), ToLinear(p[2], false)};
            }
            return f;
        }
        const auto* item = catalog_.Find(Shelf::MapFloor, hash);
        if (!item)
            return f;
        f.priority = item->priority.value_or(0);
        f.road = item->road.value_or(false);
        if (item->albedo.empty()) {
            f.role = item->key == "Water" ? Role::Sea : item->lowland == true ? Role::Shore : Role::Unknown;
            return f;
        }
        f.role = item->lowland == true ? Role::Beach : Role::Land;
        auto image = Texture(item->albedo, 256);
        if (image)
            image = Downscale(*image, tile_, tile_);
        if (!image)
            return std::nullopt;
        f.texels.resize(std::size_t(tile_) * std::size_t(tile_));
        for (std::size_t i = 0; i < f.texels.size(); ++i) {
            const auto* p = image->pixels.data() + i * 4;
            f.texels[i] = {ToLinear(p[0], image->srgb), ToLinear(p[1], image->srgb), ToLinear(p[2], image->srgb)};
        }
        if (f.role != Role::Land || f.road || item->edge.empty()) // a road has straight sides
            return f;
        const auto [it, added] = edge_sets.emplace(item->edge, int(edges_.size()));
        if (added) {
            EdgeMasks set;
            for (const auto& [shape, into] : {std::pair{"_Line_Msk", &set.line}, std::pair{"_Corner_Msk", &set.corner},
                                              std::pair{"_LShape_Msk", &set.lshape}}) {
                const auto mask = Texture(item->edge + shape, 128);
                if (!mask)
                    return std::nullopt;
                Mask m{mask->width, mask->height, ByteVector(mask->pixels.size() / 4), {}};
                for (std::size_t i = 0; i < m.r.size(); ++i)
                    m.r[i] = mask->pixels[i * 4];
                *into = Shrink(m, CellSamples);
            }
            edges_.push_back(std::move(set));
        }
        f.edges = it->second;
        return f;
    }

    // Puts a model in the scene; false, and nothing there, when it cannot be read.
    bool Put(const ModelRef& ref, const ModelLook& look, Vec3 at, float turn, std::uint16_t id = 0, bool casts = true) {
        const auto* parts = models_.Get(ref, look);
        if (!parts)
            return false;
        for (const auto& p : *parts) {
            const Piece piece{p.mesh, p.uv, p.paint, at, turn, id};
            if (p.seen) {
                (p.blend ? glass_ : solid_).push_back({piece, Raster::Lines(piece, MapLean)});
                out_.counts.triangles += p.mesh->index.size() / 3;
            }
            if (p.casts && casts)
                casts_.push_back(piece);
        }
        return true;
    }

    template <class In>
    static int Around(In in) { // the mask of CoastOf
        const bool n = in(0, -1), e = in(1, 0), s = in(0, 1), w = in(-1, 0);
        return int(n) | int(n && e && in(1, -1)) << 1 | int(e) << 2 | int(s && e && in(1, 1)) << 3 | int(s) << 4 |
               int(s && w && in(-1, 1)) << 5 | int(w) << 6 | int(n && w && in(-1, -1)) << 7;
    }
    static std::string Numbered(const std::string& file, int n) { // "Cliff00_007"
        const auto digits = std::to_string(1000 + n);
        return file + "_" + digits.substr(1);
    }

    bool Coasts() {
        if (style_.cliffs.empty())
            return false;
        for (int y = 0; y < H && !stop_; ++y)
            for (int x = 0; x < W; ++x) {
                const Vec3 at{2.f * float(x) + 1, 0, 2.f * float(y) + 1};
                if (Land(x, y)) {
                    const auto piece = CoastOf(Around([&](int i, int j) { return Land(x + i, y + j); }));
                    if (!piece)
                        continue;
                    // The file's weights (30 and 30) as percents, the rest to the one without: deduced.
                    const CoastModel* cliff = &style_.cliffs.front();
                    float draw = float(Hash(x, y, 1) % 100);
                    for (const auto& c : style_.cliffs)
                        if (c.ratio && (draw -= *c.ratio) < 0) {
                            cliff = &c;
                            break;
                        }
                    if (!Put({cliff->file, Numbered(cliff->file, piece->shape)}, {0, cliff->variation, {}}, at, float(piece->turn)))
                        return false;
                } else if (At(x, y).role == Role::Shore) {
                    const auto piece = CoastOf(Around([&](int i, int j) {
                        const auto r = At(x + i, y + j).role;
                        return r == Role::Sea || r == Role::Shore;
                    })).value_or(CoastPiece{127, 0}); // water all around
                    if (!Put({"Seashore", Numbered("Seashore", piece.shape)}, {}, {at.x, BeachY, at.z}, float(piece.turn)))
                        return false;
                }
            }
        return true;
    }

    void Curbs() {
        if (style_.curb_file.empty())
            return;
        for (int y = 0; y <= H && !stop_; ++y)
            for (int x = 0; x <= W; ++x) {
                const std::array<std::pair<int, int>, 4> around{{{x - 1, y - 1}, {x, y - 1}, {x, y}, {x - 1, y}}};
                std::array<bool, 4> road{}, land{};
                for (std::size_t i = 0; i < 4; ++i) {
                    road[i] = At(around[i].first, around[i].second).road;
                    land[i] = Land(around[i].first, around[i].second);
                }
                for (const auto& c : CurbsOf(road, land, Hash(x, y, 2) & 1)) // one that is missing is only left out
                    Put({style_.curb_file, style_.curb_file + "_" + c.name}, {}, {2.f * float(x), 0, 2.f * float(y)},
                        float(c.turn), 0, false);
            }
    }

    // The line of the 16 house colours: that of the type of those who live there. Nobody, or two types: none.
    std::optional<std::uint8_t> HouseRow(Position cell, const ActorParts& more) const {
        std::optional<std::uint8_t> type;
        for (std::size_t i = 0; island_.residents && i < island_.residents->size(); ++i) {
            const auto& r = (*island_.residents)[i];
            if (!r.house || r.house->x != cell.x || r.house->y != cell.y)
                continue;
            if (!r.personality || *r.personality >= more.color_row.size() || (type && *type != *r.personality))
                return std::nullopt;
            type = r.personality;
        }
        return type ? more.color_row[*type] : std::nullopt;
    }

    void Objects() {
        std::unordered_map<std::uint32_t, std::optional<ActorParts>> kinds;
        for (std::size_t i = 0; i < out_.placed.size() && i < 0xFFFF && !stop_; ++i) {
            const auto& o = (*island_.placed)[i];
            const auto* item = catalog_.Find(Shelf::MapObject, o.actor);
            if (!item || o.cell.x < 0 || o.cell.y < 0 || o.cell.x >= W || o.cell.y >= H)
                continue;
            auto kind = kinds.find(o.actor);
            if (kind == kinds.end())
                kind = kinds.emplace(o.actor, PartsOf(read_, catalog_, *item)).first;
            const auto* more = kind->second ? &*kind->second : nullptr;
            // Even sides (6 x 10 cells): its middle is a corner of the cell, the south-east one by its roads.
            const float shift = o.actor == Park ? 1.f : 0.f;
            const Vec3 at{2.f * float(o.cell.x) + 1 + shift, Land(o.cell.x, o.cell.y) ? 0 : BeachY,
                          2.f * float(o.cell.y) + 1 + shift};
            const float turn = float(o.rot_y.value_or(0));
            ModelLook look;
            look.lod = o.actor == Weed ? 1 : 0;
            if (o.actor == House && more)
                look.color_row = HouseRow(o.cell, *more);
            if (const auto* made = island_.creations ? island_.creations->Find(o.creation) : nullptr) {
                auto& cover = covers_[o.creation];
                if (!cover)
                    if (auto image = CreationCover(*made, 128))
                        cover = std::make_unique<Rgba>(std::move(*image));
                look.creation = cover.get();
            }
            const auto solids = solid_.size(), glasses = glass_.size(), shadows = casts_.size();
            const auto id = std::uint16_t(i + 1);
            bool drawn = !item->model || Put(*item->model, look, at, turn, id);
            for (std::size_t k = 0; drawn && more && k < more->parts.size(); ++k) {
                const auto& p = more->parts[k];
                const auto* part = p.fixed && !p.hidden ? catalog_.Find(Shelf::MapObject, p.actor) : nullptr;
                if (!part || !part->model)
                    continue;
                const float a = turn * std::numbers::pi_v<float> / 180, c = std::cos(a), s = std::sin(a);
                const Vec3 there{at.x + c * p.x + s * p.z, at.y + p.y, at.z + c * p.z - s * p.x};
                drawn = Put(*part->model, look, there, turn + p.turn, id);
                if (drawn && o.actor == Park && part->model->file == "Fountain")
                    Water(there, id);
            }
            if (!drawn || solid_.size() == solids) { // its icon, whole
                solid_.erase(solid_.begin() + std::ptrdiff_t(solids), solid_.end());
                glass_.erase(glass_.begin() + std::ptrdiff_t(glasses), glass_.end());
                casts_.erase(casts_.begin() + std::ptrdiff_t(shadows), casts_.end());
                continue;
            }
            int top = INT_MAX;
            for (auto k = solids; k < solid_.size(); ++k)
                top = std::min(top, solid_[k].lines.first + 1);
            out_.placed[i] = {true, float(top) / CellSamples};
        }
    }

    // The fountain's water, which the game draws with an effect: three flat discs at the height of its basin.
    // Sizes and colours are ours, chosen by a capture of the game.
    void Water(Vec3 at, std::uint16_t id) {
        constexpr int Sides = 32;
        int step = 0;
        for (const auto& [radius, rgb] : {std::pair{1.95f, 0x36A3F0u}, {1.25f, 0x78C8F6u}, {0.7f, 0xD6F0FCu}}) {
            auto mesh = std::make_unique<ModelMesh>();
            const float y = 0.72f + 0.02f * float(step++);
            mesh->at.push_back({0, y, 0});
            for (int i = 0; i < Sides; ++i) {
                const float a = 2 * std::numbers::pi_v<float> * float(i) / Sides;
                mesh->at.push_back({radius * std::cos(a), y, radius * std::sin(a)});
                mesh->index.insert(mesh->index.end(), {0u, std::uint32_t((i + 1) % Sides + 1), std::uint32_t(i + 1)});
            }
            mesh->normal.assign(mesh->at.size(), {0, 1, 0});
            // The paint that the full sun of the plain light turns into that colour.
            static const tlc::Light plain;
            static const float facing = 1 / std::sqrt(1 + ShadowEast * ShadowEast + ShadowNorth * ShadowNorth);
            const auto paint = [&](float v, std::size_t k) {
                return std::max(0.f, -std::log(1 - std::min(v, 0.97f)) - plain.haze[k]) / (plain.sky[k] + plain.sun[k] * facing);
            };
            const Color c = LinearOf(rgb);
            Piece piece{mesh.get(), 0, {}, at, 0, id};
            piece.paint.color = {paint(c.r, 0), paint(c.g, 1), paint(c.b, 2)};
            solid_.push_back({piece, Raster::Lines(piece, MapLean)});
            own_.push_back(std::move(mesh));
        }
    }

    // Land first, flat at 0; then everything that casts.
    void Shadows() {
        shadow_.Reset(MapPictureWidth, MapPictureHeight);
        for (int y = 0; y < MapPictureHeight; ++y)
            for (int x = 0; x < W; ++x)
                if (Land(x, y / MapCellPx))
                    std::fill_n(shadow_.top.begin() + y * MapPictureWidth + x * MapCellPx, MapCellPx, ShadowMap::Pack(0));
        for (const auto& p : casts_) {
            if (stop_)
                return;
            Raster::Shadow(p, {PxUnit, ShadowEast, -ShadowNorth}, shadow_);
        }
    }

    // Part of the sun that reaches a point, read at five places around it.
    float Lit(float x, float y, float z) const {
        const float u = (x + ShadowEast * y) * PxUnit, v = (z - ShadowNorth * y) * PxUnit;
        constexpr float R = 0.35f;
        constexpr std::array<std::array<float, 2>, 5> Taps{{{0, 0}, {R, R}, {-R, R}, {R, -R}, {-R, -R}}};
        int seen = 0;
        for (const auto& t : Taps)
            seen += shadow_.At(int(std::floor(u + t[0])), int(std::floor(v + t[1]))) <= y + ShadowBias;
        return float(seen) / float(Taps.size());
    }

    // Colours of the open sea, and the distance to land that tells where foam can be.
    void Sea() {
        auto away = DistanceTo([&](int x, int y) {
            const auto r = At(x, y).role;
            return r == Role::Beach || r == Role::Shore;
        });
        if (stop_)
            return;
        land_away_ = DistanceTo([&](int x, int y) { return Land(x, y); });
        for (std::size_t i = 0; i < away.v.size(); ++i) // water under a wall is deeper than by a beach
            away.v[i] = std::min(away.v[i] * 1.25f, land_away_.v[i] * 1.1f + 3);
        if (stop_)
            return;
        // Softer offshore, where two coasts would otherwise meet in a crease.
        const auto near = Softened(std::move(away), 0.5f);
        if (stop_)
            return;
        const auto far = Softened(near, 2);
        if (stop_)
            return;
        foam_ = Water(FoamColor);
        std::array<Color, SeaRamp.size()> tint;
        for (std::size_t i = 0; i < tint.size(); ++i)
            tint[i] = Water(SeaRamp[i].second);
        sea_.resize(std::size_t(SeaW) * SeaH);
        for (int j = 0; j < SeaH; ++j)
            for (int i = 0; i < SeaW; ++i) {
                const float x = float(i * FieldPx) / PxUnit, z = float(j * FieldPx) / PxUnit + Tilt * SeaY;
                const float close = near.At(x / 2, z / 2), d = Lerp(close, far.At(x / 2, z / 2), Unit((close - 1) / 3));
                std::size_t k = 1;
                while (k + 1 < SeaRamp.size() && d > SeaRamp[k].first)
                    ++k;
                const float t = Unit((d - SeaRamp[k - 1].first) / (SeaRamp[k].first - SeaRamp[k - 1].first));
                sea_[std::size_t(j) * SeaW + std::size_t(i)] =
                    Lerp(tint[k - 1], tint[k], t) *
                    (1 + 0.05f * (Noise(x / 6, z / 6, 3) - 0.5f) + 0.035f * (Noise(x / 2.2f, z / 2.2f, 4) - 0.5f));
            }
    }
    // A colour of the sea or its foam, measured on the capture of 07:37, in the light of the hour.
    Color Water(std::uint32_t rgb) const {
        const Color c = LinearOf(rgb);
        if (!light_.graded)
            return c;
        // That capture was written in Display P3, like every one of the device: its values are put back in sRGB.
        const auto seen = light_.Sea({1.2249f * c.r - 0.2247f * c.g, -0.0420f * c.r + 1.0419f * c.g,
                                      -0.0197f * c.r - 0.0786f * c.g + 1.0979f * c.b});
        return {seen[0], seen[1], seen[2]};
    }
    Color SeaAt(float px, float py) const { // pixels of the picture
        const float x = px / FieldPx, y = py / FieldPx;
        const int ix = std::clamp(int(x), 0, SeaW - 2), iy = std::clamp(int(y), 0, SeaH - 2);
        const auto* c = sea_.data() + std::size_t(iy) * SeaW + std::size_t(ix);
        return Lerp(Lerp(c[0], c[1], x - float(ix)), Lerp(c[SeaW], c[SeaW + 1], x - float(ix)), y - float(iy));
    }

    // Units to the nearest wall of the land, up to 2.
    float Wall(float x, float z) const {
        const int cx = int(std::floor(x / 2)), cy = int(std::floor(z / 2));
        float best = 4;
        for (int j = cy - 1; j <= cy + 1; ++j)
            for (int i = cx - 1; i <= cx + 1; ++i)
                if (Land(i, j)) {
                    const float dx = std::max({2.f * float(i) - x, 0.f, x - 2.f * float(i + 1)}),
                                dz = std::max({2.f * float(j) - z, 0.f, z - 2.f * float(j + 1)});
                    best = std::min(best, dx * dx + dz * dz);
                }
        return std::sqrt(best);
    }

    Color Texel(const Floor& f, int px, int py) const {
        return f.texels[std::size_t(py % tile_) * std::size_t(tile_) + std::size_t(px % tile_)];
    }
    // The land's floor at a sample of the plane y = 0.
    Color LandColor(int px, int py) const {
        constexpr int Half = CellSamples / 2;
        const Tile& t = tiles_[std::size_t((py + Half) / CellSamples) * (W + 1) + std::size_t((px + Half) / CellSamples)];
        if (t.count == 0)
            return {};
        Color c = Texel(floors_[std::size_t(t.floor[0])], px, py);
        for (int k = 1; k < t.count; ++k) {
            const Floor& f = floors_[std::size_t(t.floor[k])];
            static const EdgeMasks none;
            const float m = EdgeCover(f.edges >= 0 ? edges_[std::size_t(f.edges)] : none, t.bits[k],
                                      (float((px + Half) % CellSamples) + 0.5f) / CellSamples,
                                      (float((py + Half) % CellSamples) + 0.5f) / CellSamples);
            // As on the quick map; the rim, bevelled in the game, is darkened by 22 % (ours).
            c = Lerp(c, Texel(f, px, py) * (1 - 0.22f * Unit((0.9f - m) / 0.5f)), Unit((m - 0.08f) / 0.12f));
        }
        return c;
    }

    // The flat grounds of a band, before the models.
    void Grounds(Band& band) const {
        constexpr int Down = int(-BeachY * Tilt * SampleUnit); // the beach is seen that much lower
        for (int y = 0; y < band.height; ++y) {
            const int py = band.top + y;
            for (int px = 0; px < band.width; ++px) {
                const auto at = std::size_t(y) * std::size_t(band.width) + std::size_t(px);
                const Floor& high = At(px / CellSamples, py / CellSamples);
                if (High(high.role)) {
                    band.depth[at] = 0;
                    if (high.role == Role::Unknown) {
                        const auto* c = Hatched(px / Samples, py / Samples) ? HatchLine : HatchBack;
                        band.color[at] = {ToLinear(c[0], true), ToLinear(c[1], true), ToLinear(c[2], true)};
                        band.normal[at][3] = 1; // our own sign: no light on it
                    } else {
                        band.color[at] = LandColor(px, py);
                    }
                } else if (py >= Down) {
                    const Floor& low = At(px / CellSamples, (py - Down) / CellSamples);
                    if (low.role == Role::Beach) {
                        band.depth[at] = BeachY;
                        band.color[at] = Texel(low, px, py - Down);
                    }
                }
            }
        }
    }

    Color Tone(Color albedo, float up, float facing, float lit, float front, Color glow, Color through) const {
        return Toned(light_, albedo, up, facing, lit, front, glow, through);
    }

    // Light, sea and foam of one pixel of the picture: the paint of its samples becomes what is seen.
    void Shade(Band& band, int px, int line) const {
        const int py = band.top / Samples + line;
        const auto sample = [&](int i, int j) {
            return std::size_t(line * Samples + j) * std::size_t(band.width) + std::size_t(px * Samples + i);
        };
        bool open = true;
        for (int j = 0; j < Samples; ++j)
            for (int i = 0; i < Samples; ++i)
                open = open && band.depth[sample(i, j)] == NoGround;
        const float ux = (float(px) + 0.5f) / PxUnit, uz = (float(py) + 0.5f) / PxUnit + Tilt * SeaY;
        const bool foamy = land_away_.At(ux / 2, uz / 2) < 1.5f;
        if (open && !foamy) {
            const auto c = SeaAt(float(px) + 0.5f, float(py) + 0.5f) * (1 - SeaShade + SeaShade * Lit(ux, SeaY, uz));
            for (int j = 0; j < Samples; ++j)
                for (int i = 0; i < Samples; ++i)
                    band.color[sample(i, j)] = c;
            return;
        }
        const Color foam = foam_;
        const bool own_light = !band.glow.empty();
        for (int j = 0; j < Samples; ++j)
            for (int i = 0; i < Samples; ++i) {
                const auto at = sample(i, j);
                const auto& n = band.normal[at];
                if (n[3] != 0)
                    continue;
                const float ground = band.depth[at];
                const bool water = ground < SeaY;
                const float y = water ? SeaY : ground;
                const float x = (float(px * Samples + i) + 0.5f) / SampleUnit,
                            z = (float(py * Samples + j) + 0.5f) / SampleUnit + Tilt * y;
                const float lit = Lit(x, y, z), up = float(n[1]) / 127;
                const float facing = Facing(n);
                Color seen{};
                if (ground != NoGround)
                    seen = Tone(band.color[at], up, facing, lit + (1 - light_.shadow) * (1 - lit),
                                std::max(0.f, float(n[2]) / 127), own_light ? band.glow[at] : Color{},
                                own_light ? band.through[at] : Color{});
                // Where the beach meets the sea: a line at the sea's height, broken by the noise.
                const bool edge = ground > BeachY - 0.35f && ground < BeachY - 0.001f && up > 0.5f;
                const bool wall = water && foamy;
                const float n1 = edge || wall ? Noise(x / 0.55f, z / 0.55f, 1) : 0,
                            n2 = edge || wall ? Noise(x / 0.22f, z / 0.22f, 2) : 0;
                float white = 0;
                if (water) {
                    const float deep = ground == NoGround ? 1 : Unit(0.2f + 0.8f * (SeaY - ground) / 0.11f);
                    const auto sea = SeaAt(float(px) + (float(i) + 0.5f) / Samples, float(py) + (float(j) + 0.5f) / Samples);
                    seen = Lerp(seen, sea * (1 - SeaShade + SeaShade * lit), deep);
                }
                if (wall) { // at the foot of the walls, as wide as the noise says
                    const float wide = 0.12f + 0.6f * (0.5f * Noise(x / 1.4f, z / 1.4f, 7) + 0.3f * n1 + 0.2f * n2);
                    white = 0.92f * Unit((wide - Wall(x, z)) / 0.08f);
                }
                if (const float ragged = 0.6f * n1 + 0.4f * n2; edge && ragged > 0.3f) {
                    const float off = std::abs(ground - SeaY + 0.008f + 0.02f * (n1 - 0.5f));
                    white = std::max(white, Unit((0.012f + 0.02f * ragged - off) / 0.006f));
                }
                band.color[at] = Lerp(seen, foam * (0.82f + 0.18f * lit), white);
            }
    }

    // The samples of a band become lines of the picture.
    void Finish(const Band& band, int top, int lines) {
        constexpr int IdW = MapPictureWidth / MapGround::IdPx;
        for (int y = 0; y < lines; ++y) {
            auto* p = out_.picture.rgba.data() + std::size_t(top + y) * MapPictureWidth * 4;
            for (int x = 0; x < MapPictureWidth; ++x, p += 4) {
                Color sum{};
                const auto first = std::size_t(y * Samples) * std::size_t(band.width) + std::size_t(x * Samples);
                for (int j = 0; j < Samples; ++j)
                    for (int i = 0; i < Samples; ++i) {
                        const auto& c = band.color[first + std::size_t(j) * std::size_t(band.width) + std::size_t(i)];
                        sum = {sum.r + c.r, sum.g + c.g, sum.b + c.b};
                    }
                // The sea's shades change by less than a step of 8 bits: rounded at random, not in stripes.
                constexpr float Share = 1.f / (Samples * Samples);
                const float round = Random(x, top + y, 5);
                p[0] = std::uint8_t(std::min(Encoded(sum.r * Share) + round, 255.f));
                p[1] = std::uint8_t(std::min(Encoded(sum.g * Share) + round, 255.f));
                p[2] = std::uint8_t(std::min(Encoded(sum.b * Share) + round, 255.f));
                if ((top + y) % MapGround::IdPx == 2 && x % MapGround::IdPx == 2)
                    out_.id[std::size_t((top + y) / MapGround::IdPx * IdW + x / MapGround::IdPx)] = band.id[first];
            }
        }
    }

    bool Paint() {
        out_.picture = {std::uint32_t(MapPictureWidth), std::uint32_t(MapPictureHeight),
                        ByteVector(std::size_t(MapPictureWidth) * MapPictureHeight * 4, 255)};
        out_.id.assign(std::size_t(MapPictureWidth / MapGround::IdPx) * (MapPictureHeight / MapGround::IdPx), 0);
        Band band;
        for (int top = 0; top < MapPictureHeight; top += BandPx) {
            if (stop_)
                return false;
            const int lines = std::min(BandPx, MapPictureHeight - top), from = top * Samples, to = (top + lines) * Samples;
            const auto here = [&](const Seen& s) { return s.lines.first < to && s.lines.second > from; };
            band.Reset(MapPictureWidth * Samples, from, lines * Samples, NoGround, light_.graded);
            Grounds(band);
            for (const auto& s : solid_)
                if (here(s))
                    Raster::Solid(s.piece, MapLean, band);
            for (int y = 0; y < lines; ++y)
                for (int x = 0; x < MapPictureWidth; ++x)
                    Shade(band, x, y);
            if (std::ranges::any_of(glass_, here)) {
                for (auto& d : band.depth)
                    d = std::max(d, SeaY);
                for (const auto& s : glass_)
                    if (here(s))
                        Raster::Blend(s.piece, MapLean, band);
            }
            Finish(band, top, lines);
        }
        auto& bytes = out_.counts.peak_bytes;
        bytes = models_.Bytes() + out_.picture.rgba.size() + out_.id.size() * 2 + shadow_.top.size() * 2;
        bytes += std::size_t(MapPictureWidth) * Samples * BandPx * Samples * 
                 (sizeof(float) + sizeof(Color) + 4 + 2 + (light_.graded ? 2 * sizeof(Color) : 0));
        bytes += (sea_.size() + floors_.size() * std::size_t(tile_) * std::size_t(tile_)) * sizeof(Color);
        bytes += (solid_.capacity() + glass_.capacity()) * sizeof(Seen) + casts_.capacity() * sizeof(Piece);
        return true;
    }

    static constexpr int SeaW = MapPictureWidth / FieldPx + 1, SeaH = MapPictureHeight / FieldPx + 1;

    const Island& island_;
    const Catalog& catalog_;
    const CatalogReader& read_;
    AstcDecoder astc_;
    const std::atomic<bool>& stop_;
    const Light& light_;
    ModelStore models_;
    MapStyle style_;
    int tile_ = 0; // side of one repeat of a floor, in samples
    std::vector<Floor> floors_;
    std::vector<EdgeMasks> edges_;
    std::vector<std::int16_t> cells_; // in floors_, row by row
    std::vector<Tile> tiles_;
    std::vector<Seen> solid_, glass_;
    std::vector<Piece> casts_;
    std::vector<std::unique_ptr<ModelMesh>> own_;
    std::unordered_map<std::uint32_t, std::unique_ptr<Rgba>> covers_; // by Creation::ground; null: unreadable
    ShadowMap shadow_;
    Field land_away_;
    std::vector<Color> sea_;
    Color foam_{};
    MapGround out_;
};

} // namespace

std::optional<CoastPiece> CoastOf(int mask) {
    constexpr std::array Shapes{0, 1, 5, 7, 17, 21, 23, 29, 31, 85, 87, 95, 119, 127};
    for (int q = 0; q < 4; ++q) {
        const int turned = (mask >> (2 * q) | mask << (8 - 2 * q)) & 255;
        if (std::ranges::find(Shapes, turned) != Shapes.end())
            return CoastPiece{turned, -90 * q};
    }
    return std::nullopt;
}

std::vector<CurbPiece> CurbsOf(const std::array<bool, 4>& road, const std::array<bool, 4>& land, bool flip) {
    // An arm goes north, east, south or west from the point, between two cells of land of which one is a road.
    std::array<bool, 4> arm{};
    int count = 0;
    for (std::size_t i = 0; i < 4; ++i) {
        const auto j = (i + 1) % 4;
        arm[i] = land[i] && land[j] && road[i] != road[j];
        count += arm[i];
    }
    if (count == 4)
        return {{"Cross", 0}};
    if (count == 2 && arm[0] == arm[2])
        return {{"All", arm[0] ? 90 : 0}};
    if (count == 2) {
        std::size_t corner = 0; // the cell between the two arms: NW, NE, SE, SW
        while (!arm[corner] || !arm[(corner + 3) % 4])
            ++corner;
        const int turn = -90 * int(corner);
        if (road[corner]) // which of the two suits a road: supposed, it joins well
            return {{flip ? "RightAngleFlip" : "RightAngle", turn}};
        return {{flip ? "RightAngleCurbFlip" : "RightAngleCurb", turn}};
    }
    std::vector<CurbPiece> out;
    constexpr std::array Turns{-90, 180, 90, 0};
    for (std::size_t i = 0; i < 4; ++i)
        if (arm[i])
            out.push_back({flip ? "HalfFlip" : "Half", Turns[i]});
    return out;
}

std::optional<std::size_t> MapGround::ObjectSeen(float x, float y) const {
    constexpr int Wide = MapPictureWidth / IdPx, High = MapPictureHeight / IdPx;
    const float u = x * MapCellPx / IdPx, v = y * MapCellPx / IdPx;
    if (!(u >= 0 && v >= 0 && u < float(Wide) && v < float(High)) || id.size() != std::size_t(Wide) * High)
        return std::nullopt;
    const auto seen = id[std::size_t(v) * Wide + std::size_t(u)];
    return seen ? std::optional{std::size_t(seen) - 1} : std::nullopt;
}

std::optional<MapGround> RenderGround(const Island& island, const Catalog& catalog, const CatalogReader& read,
                                      const AstcDecoder& astc, const std::atomic<bool>& stop, const Light& light) {
    return Scene{island, catalog, read, astc, stop, light}.Draw();
}

std::optional<Picture> ObjectPicture(const CatalogItem& item, const Catalog& catalog, const CatalogReader& read,
                                     const AstcDecoder& astc, int side, const Rgba* creation) {
    // Seen from 30 degrees above, the thing turned so that its front and its right show (ours): a height goes
    // up by cos, the ground is flattened by sin. The raster does not flatten: its lines are thinner instead.
    constexpr float Turn = -35, Lean = -1.7320508f, Flat = 0.5f, Margin = 0.96f;
    constexpr int Across = 3, Down = int(Across / Flat);
    if (side < 8 || side > 1024 || !astc.decode)
        return std::nullopt;
    const Light light;
    ModelStore models{read, astc, 256, light};
    std::vector<Piece> solid, glass;
    const auto put = [&](const ModelRef& ref, Vec3 at, float turn) {
        ModelLook look;
        look.creation = creation;
        if (const auto* parts = models.Get(ref, look))
            for (const auto& p : *parts)
                if (p.seen)
                    (p.blend ? glass : solid).push_back({p.mesh, p.uv, p.paint, at, turn, 1});
    };
    if (item.model)
        put(*item.model, {}, Turn);
    if (const auto more = PartsOf(read, catalog, item))
        for (const auto& p : more->parts) {
            const auto* part = p.fixed && !p.hidden ? catalog.Find(Shelf::MapObject, p.actor) : nullptr;
            if (!part || !part->model)
                continue;
            constexpr float A = Turn * std::numbers::pi_v<float> / 180;
            const float c = std::cos(A), s = std::sin(A);
            put(*part->model, {c * p.x + s * p.z, p.y, c * p.z - s * p.x}, Turn + p.turn);
        }
    if (solid.empty())
        return std::nullopt;
    // Its box on the picture, by its points.
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f, low = 1e9f;
    for (const auto* list : {&solid, &glass})
        for (const auto& p : *list) {
            const float a = p.turn * std::numbers::pi_v<float> / 180, c = std::cos(a), s = std::sin(a);
            for (const auto k : p.mesh->index) {
                const auto& v = p.mesh->at[k];
                const float x = c * v.x + s * v.z + p.at.x, y = v.y + p.at.y, z = c * v.z - s * v.x + p.at.z + Lean * y;
                x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, z), y1 = std::max(y1, z), low = std::min(low, y);
            }
        }
    const float wide = x1 - x0, high = (y1 - y0) * Flat;
    if (!(wide > 0) || !(high > 0) || !(std::max(wide, high) < 1e4f))
        return std::nullopt;
    // Moved, so that its box is in the middle. A unit is `scale` samples across, and as many down before they thin.
    const float scale = float(side * Across) * Margin / std::max(wide, high);
    const Vec3 move{float(side * Across) / 2 / scale - (x0 + x1) / 2, 0, float(side * Down) / 2 / scale - (y0 + y1) / 2};
    Band band;
    band.Reset(side * Across, 0, side * Down, low - 1);
    const View view{scale, 0, Lean};
    for (auto* list : {&solid, &glass})
        for (auto& p : *list)
            p.at.x += move.x, p.at.z += move.z;
    std::size_t drawn = 0;
    for (const auto& p : solid)
        drawn += Raster::Solid(p, view, band);
    if (!drawn)
        return std::nullopt;
    for (std::size_t i = 0; i < band.color.size(); ++i)
        if (const auto& n = band.normal[i]; band.id[i])
            band.color[i] = Toned(light, band.color[i], float(n[1]) / 127, Facing(n), 1, std::max(0.f, float(n[2]) / 127), {}, {});
    for (const auto& p : glass) // over the thing only: a pane alone against the card is not seen
        Raster::Blend(p, view, band);
    Picture out{std::uint32_t(side), std::uint32_t(side), ByteVector(std::size_t(side) * std::size_t(side) * 4)};
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            Color sum{};
            int seen = 0;
            for (int j = 0; j < Down; ++j)
                for (int i = 0; i < Across; ++i) {
                    const auto at = std::size_t(y * Down + j) * std::size_t(band.width) + std::size_t(x * Across + i);
                    if (!band.id[at])
                        continue;
                    const auto& c = band.color[at];
                    sum = {sum.r + c.r, sum.g + c.g, sum.b + c.b};
                    ++seen;
                }
            if (!seen)
                continue;
            auto* p = &out.rgba[(std::size_t(y) * std::size_t(side) + std::size_t(x)) * 4];
            const float share = 1.f / float(seen);
            p[0] = std::uint8_t(std::min(Encoded(sum.r * share) + .5f, 255.f));
            p[1] = std::uint8_t(std::min(Encoded(sum.g * share) + .5f, 255.f));
            p[2] = std::uint8_t(std::min(Encoded(sum.b * share) + .5f, 255.f));
            p[3] = std::uint8_t(255 * seen / (Across * Down));
        }
    return out;
}

std::optional<Picture> ThingPicture(const std::string& path, const Catalog* catalog, const CatalogReader& read,
                                    const AstcDecoder& astc, int side, PictureFrom* from) {
    PictureFrom source = PictureFrom::Icon;
    auto out = IconPicture(read, path, astc, side);
    if (!out) {
        source = PictureFrom::Large;
        out = IconPicture(read, LargeIcon(path), astc, side);
    }
    if (const auto* thing = !out && catalog ? MapObjectOf(*catalog, path) : nullptr) {
        source = PictureFrom::Model;
        out = ObjectPicture(*thing, *catalog, read, astc, side);
    }
    if (out && from)
        *from = source;
    return out;
}

} // namespace tlc
