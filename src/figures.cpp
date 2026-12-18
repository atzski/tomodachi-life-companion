// SPDX-License-Identifier: GPL-3.0-or-later
#include "figures.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <deque>
#include <numbers>
#include <utility>

#include "byml.h"
#include "portraits.h"
#include "raster.h"
#include "save_container.h"
#include "zstd_decode.h"

namespace tlc {
namespace {

constexpr std::size_t MaxFile = 64 * 1024 * 1024;

// ---- The portrait ----
// The game's icon of a resident looks straight ahead, without perspective: 1.31 units for its whole height,
// its middle .45 above the foot of the head (GfxSnapshotSetting/MiiIcon: ProjHeight, CameraAt). The foot of
// the head, where the bone Head is, then falls on this line. Checked on five portraits: the chin is there.
constexpr float PortraitUnits = 1.31f, PortraitMiddle = 0.45f;
constexpr float UnitPx = float(PortraitSize) / PortraitUnits, ChinRow = float(PortraitSize) / 2 + PortraitMiddle * UnitPx;
// Ours, measured on the same five: under this line, the shoulders are `Bust` wide on each side of the middle.
constexpr int BustTop = int(ChinRow) - 5, ChinEnd = int(ChinRow) + 3;
int Bust(int row) {
    return std::min(20 + (row - 198) * 4 / 5, 38);
}
constexpr int MiddleColumn = PortraitSize / 2;
constexpr int SameOutline = 90; // per cent of the portrait and of the models together (ours)
constexpr int SameHair = 30, NearHair = 110; // sum of the differences of the three channels (ours)

// Ours: how a figure is drawn.
constexpr float Deep = 0.6f;        // a unit of ground towards us goes that far down the picture; a map cell: 1
constexpr float SideTurn = 70;      // degrees: a little towards us, as its face is
constexpr float Tall = 1.88f;       // units from the feet to the top of plain hair
constexpr int Samples = 3;          // per side of a pixel
constexpr float BackDeep = 0.15f;   // a head seen from behind is nearly as flat as the portrait of its front
constexpr float HeadFront = 0.25f;  // the plane of the portrait, before the bone of the head
constexpr float Under = 0.03f;      // the skin gives way to the clothes by that much
constexpr float Shade = 0.40f, Bright = 0.62f;
constexpr std::array<float, 3> Sunward{-0.5f, 0.65f, 0.57f};
constexpr float ShadowWide = 0.30f, ShadowDeep = 0.11f, ShadowInk = 0.32f; // under the feet; units, opacity
constexpr int TextureSide = 128;

int Gap(const std::uint8_t* a, const std::uint8_t* b) {
    return std::abs(a[0] - b[0]) + std::abs(a[1] - b[1]) + std::abs(a[2] - b[2]);
}

bool IsPortrait(const Picture& p) {
    return p.width == std::uint32_t(PortraitSize) && p.height == std::uint32_t(PortraitSize) &&
           p.rgba.size() == std::size_t(PortraitSize) * PortraitSize * 4;
}

// The most common colour among the pixels of a box that `take` accepts, by steps of 16; its mean.
template <class Take>
std::optional<std::array<std::uint8_t, 3>> Common(const Picture& p, int x0, int y0, int x1, int y1, Take take) {
    std::vector<int> count(4096);
    const auto key = [](const std::uint8_t* c) { return (c[0] >> 4) << 8 | (c[1] >> 4) << 4 | c[2] >> 4; };
    const auto at = [&](int x, int y) { return p.rgba.data() + (std::size_t(y) * p.width + std::size_t(x)) * 4; };
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (take(at(x, y)))
                ++count[std::size_t(key(at(x, y)))];
    const auto best = std::max_element(count.begin(), count.end());
    if (*best == 0)
        return std::nullopt;
    std::array<int, 3> sum{};
    for (int y = y0; y < y1; ++y)
        for (int x = x0; x < x1; ++x)
            if (const auto* c = at(x, y); take(c) && key(c) == int(best - count.begin()))
                for (std::size_t k = 0; k < 3; ++k)
                    sum[k] += c[k];
    return std::array<std::uint8_t, 3>{std::uint8_t(sum[0] / *best), std::uint8_t(sum[1] / *best),
                                       std::uint8_t(sum[2] / *best)};
}

float ToSrgb(float v) { // IEC 61966-2-1
    v = std::clamp(v, 0.f, 1.f);
    return v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f;
}

} // namespace

std::optional<std::array<std::uint8_t, 3>> SkinOf(const Picture& portrait) {
    if (!IsPortrait(portrait))
        return std::nullopt;
    // Around the mouth and the cheeks (ours): skin, or a beard, darker than any other there.
    return Common(portrait, 92, 140, 146, 192, [](const std::uint8_t* c) {
        return Gap(c, PortraitGround) != 0 && c[0] >= c[1] && c[1] >= c[2] && c[0] > 70;
    });
}

namespace {

// The first line of a portrait that shows someone; nullopt: nobody.
std::optional<int> TopOf(const Picture& portrait) {
    for (int y = 0; y + 30 <= int(ChinRow); ++y) {
        int n = 0;
        for (int x = 0; x < PortraitSize; ++x)
            n += Gap(portrait.rgba.data() + (std::size_t(y) * PortraitSize + std::size_t(x)) * 4, PortraitGround) != 0;
        if (n >= PortraitSize / 8)
            return y;
    }
    return std::nullopt;
}

// The hair, or the hat: the first thing met from above.
std::optional<std::array<std::uint8_t, 3>> HairOf(const Picture& portrait) {
    const auto top = TopOf(portrait);
    return top ? Common(portrait, 0, *top, PortraitSize, *top + 14,
                        [](const std::uint8_t* c) { return Gap(c, PortraitGround) != 0; })
               : std::nullopt;
}

} // namespace

std::optional<Rgba> HeadOf(const Picture& portrait) {
    if (!IsPortrait(portrait) || !TopOf(portrait))
        return std::nullopt;
    constexpr int N = PortraitSize;
    Rgba out{N, N, true, portrait.rgba};
    const auto at = [&](int x, int y) { return out.pixels.data() + (std::size_t(y) * N + std::size_t(x)) * 4; };
    const auto ground = [&](int x, int y) { return Gap(at(x, y), PortraitGround) == 0; };
    const auto hair = HairOf(portrait);
    enum : std::uint8_t { Kept, Bare, Body };
    std::vector<std::uint8_t> kind(std::size_t(N) * N, Kept);
    const auto of = [&](int x, int y) -> std::uint8_t& { return kind[std::size_t(y) * N + std::size_t(x)]; };
    // The chin, then under it only the hair that comes down from above.
    std::deque<std::pair<int, int>> next;
    for (int y = BustTop; y < N; ++y)
        for (int x = 0; x < N; ++x)
            of(x, y) = Body;
    const auto falls = [&](int x, int y) {
        if (const auto* c = at(x, y); y < ChinEnd && !ground(x, y) && c[0] >= c[1] && c[1] >= c[2] && c[0] - c[2] > 45)
            return true; // skin, its shade included
        const bool bust = std::abs(x - MiddleColumn) <= Bust(y);
        return hair && !ground(x, y) && Gap(at(x, y), hair->data()) < (bust ? SameHair : NearHair);
    };
    for (int x = 0; x < N; ++x)
        if (!ground(x, BustTop - 1) && falls(x, BustTop))
            of(x, BustTop) = Kept, next.emplace_back(x, BustTop);
    const auto around = [&](auto visit) {
        while (!next.empty()) {
            const auto [x, y] = next.front();
            next.pop_front();
            for (const auto& [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}})
                if (x + dx >= 0 && y + dy >= 0 && x + dx < N && y + dy < N)
                    visit(x + dx, y + dy);
        }
    };
    around([&](int x, int y) {
        if (y >= BustTop && of(x, y) == Body && falls(x, y))
            of(x, y) = Kept, next.emplace_back(x, y);
    });
    // The background is what touches the border, through the exact yellow and what was just taken away.
    const auto open = [&](int x, int y) { return of(x, y) == Body || (of(x, y) == Kept && ground(x, y)); };
    for (int i = 0; i < N; ++i)
        for (const auto& [x, y] : {std::pair{i, 0}, {i, N - 1}, {0, i}, {N - 1, i}})
            if (open(x, y))
                of(x, y) = Bare, next.emplace_back(x, y);
    around([&](int x, int y) {
        if (open(x, y))
            of(x, y) = Bare, next.emplace_back(x, y);
    });
    for (auto& k : kind)
        k = k == Kept ? Kept : Bare;
    // The edge pixels are mixed with the yellow: how much is told by the colour two pixels further in.
    const auto source = out.pixels;
    const auto bare = [&](int x, int y) { return x < 0 || y < 0 || x >= N || y >= N || of(x, y) == Bare; };
    for (int y = 0; y < N; ++y)
        for (int x = 0; x < N; ++x) {
            auto* p = at(x, y);
            p[3] = bare(x, y) ? 0 : 255;
            if (bare(x, y))
                continue;
            float sum[3]{}, n = 0;
            bool edge = false;
            for (int dy = -1; dy <= 1; ++dy)
                for (int dx = -1; dx <= 1; ++dx) {
                    edge = edge || bare(x + dx, y + dy);
                    if ((dx || dy) && bare(x - dx, y - dy) && !bare(x + 2 * dx, y + 2 * dy) && !bare(x + dx, y + dy)) {
                        const auto* in = source.data() + (std::size_t(y + 2 * dy) * N + std::size_t(x + 2 * dx)) * 4;
                        for (int k = 0; k < 3; ++k)
                            sum[k] += float(in[k]);
                        ++n;
                    }
                }
            if (!edge || n == 0)
                continue;
            float dot = 0, whole = 0;
            for (int k = 0; k < 3; ++k) {
                const float d = sum[k] / n - float(PortraitGround[k]);
                dot += d * (float(p[k]) - float(PortraitGround[k]));
                whole += d * d;
            }
            const float cover = whole > 300 ? std::clamp(dot / whole, 0.f, 1.f) : 1; // as yellow as the paper: whole
            if (cover < 0.95f)
                for (int k = 0; k < 3; ++k)
                    p[k] = std::uint8_t(std::lround(sum[k] / n));
            p[3] = std::uint8_t(std::lround(255 * cover));
        }
    // A yellow pixel lost in a face takes the colour on its left; a larger one is a thing of the portrait.
    for (int y = 1; y + 1 < N; ++y)
        for (int x = 1; x + 1 < N; ++x)
            if (!bare(x, y) && ground(x, y)) {
                int run = 0;
                while (x + run < N && ground(x + run, y) && !bare(x + run, y))
                    ++run;
                if (run <= 4)
                    for (int i = 0; i < run; ++i)
                        std::copy_n(at(x - 1, y), 3, at(x + i, y));
                x += run;
            }
    // No yellow under the clear pixels: the drawing reads between four of them.
    for (int ring = 0; ring < 3; ++ring) {
        const auto was = out.pixels;
        const auto near = kind;
        for (int y = 1; y + 1 < N; ++y)
            for (int x = 1; x + 1 < N; ++x) {
                if (near[std::size_t(y) * N + std::size_t(x)] != Bare)
                    continue;
                for (const auto& [dx, dy] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}, {1, 1}, {-1, 1}, {1, -1}, {-1, -1}}) {
                    const auto from = std::size_t(y + dy) * N + std::size_t(x + dx);
                    if (near[from] == Bare)
                        continue;
                    std::copy_n(was.data() + from * 4, 3, at(x, y));
                    of(x, y) = Kept;
                    break;
                }
            }
    }
    return out;
}

std::vector<Worn> WornBy(const Resident& resident, const Catalog& catalog) {
    std::vector<Worn> out;
    const auto add = [&](std::uint32_t cloth, int color) {
        const auto type = TypeColorOf(cloth, resident.personality);
        out.push_back({cloth, type ? type->texture : color});
    };
    for (const auto& g : resident.outfit.value_or(std::vector<Garment>{})) {
        const int color = std::max(g.color.value_or(0), 0);
        if (g.part != ClothPart::Coordinate) {
            add(g.key, color);
            continue;
        }
        if (const auto* whole = catalog.Find(Shelf::Coordinate, g.key))
            for (const auto& piece : whole->pieces)
                add(piece.cloth, std::size_t(color) < piece.colors.size() ? piece.colors[std::size_t(color)] : 0);
    }
    return out;
}

const Picture& FigureSheet::At(Facing facing, int step) const {
    const std::size_t from = facing == Facing::Left   ? Steps
                             : facing == Facing::Down ? 2 * Steps
                             : facing == Facing::Up && Back() ? 3 * Steps
                                                              : 0;
    const auto i = from + std::size_t(((step % Steps) + Steps) % Steps);
    return i < walk.size() ? walk[i] : stand;
}

std::size_t FigureSheet::Bytes() const {
    std::size_t n = stand.rgba.capacity();
    for (const auto& p : walk)
        n += p.rgba.capacity();
    return n;
}

// ---- The body and the clothes ----

namespace {

std::optional<ByteVector> Unpacked(const CatalogReader& read, const std::string& path) {
    const auto packed = read(path);
    return packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
}

std::optional<Model> Rigged(const CatalogReader& read, const std::string& file, const std::string& fmdl) {
    const auto bytes = Unpacked(read, ModelRef{file, fmdl}.Path());
    return bytes ? ReadModel(*bytes, fmdl, 0, true) : std::nullopt;
}

std::string Words(const Byml::Node& row, std::string_view key) {
    const auto v = row.Get(key).String();
    return v ? std::string(*v) : std::string{};
}

} // namespace

std::shared_ptr<const FigureMaker> FigureMaker::Load(const CatalogReader& read, const AstcDecoder& astc) {
    auto out = std::make_shared<FigureMaker>();
    out->read_ = read;
    out->astc_ = astc;
    auto skeleton = Rigged(read, "BodySkeleton", "BodySkeleton"), body = Rigged(read, "BodyBaseDefault", "BodyBaseDefault");
    if (!skeleton || !body)
        return nullptr;
    out->skeleton_ = std::move(*skeleton);
    out->body_ = std::move(*body);
    {
        const auto moves = Unpacked(read, "Model/AnimationProduct.bfres.zs");
        auto walk = moves ? ReadAnimation(*moves, "Walk") : std::nullopt;
        auto wait = moves ? ReadAnimation(*moves, "Wait") : std::nullopt;
        if (!walk || !wait)
            return nullptr;
        out->walk_ = std::move(*walk);
        out->wait_ = std::move(*wait);
    }
    out->stride_ = StrideOf(out->skeleton_, out->walk_, "Toe_L", "Toe_R");
    if (!(out->stride_ > 0.05f))
        return nullptr;
    // Cloth.ModelHash names a row of ClothModelParam.
    const auto cloth = ReadTable(read, "Cloth"), param = ReadTable(read, "ClothModelParam");
    const auto rows = cloth ? Byml::Parse(*cloth) : std::nullopt, models = param ? Byml::Parse(*param) : std::nullopt;
    if (!rows || !models)
        return nullptr;
    std::unordered_map<std::uint32_t, Cloth> units;
    const auto list = models->Root();
    for (std::size_t i = 0; i < list.Size(); ++i) {
        const auto row = list.At(i), unit = row.Get("ModelUnit");
        if (const auto id = row.Get("__RowId").Integer())
            units[std::uint32_t(*id)] = {0, Words(unit, "ModelResName"), Words(unit, "ModelName"),
                                         Words(unit, "TextureProjectName")};
    }
    const auto all = rows->Root();
    for (std::size_t i = 0; i < all.Size(); ++i) {
        const auto row = all.At(i);
        const auto model = row.Get("ModelHash").Integer();
        const auto found = model ? units.find(std::uint32_t(*model)) : units.end();
        if (found == units.end())
            continue;
        auto& c = out->clothes_[Murmur3(Words(row, "__RowId"))] = found->second;
        c.type = Murmur3(Words(row, "Type"));
    }
    // For the backs; without them the rest still walks.
    out->skull_ = Rigged(read, "MiiHead00", "MiiHead00");
    if (const auto parts = ReadTable(read, "MiiParts"))
        if (const auto table = Byml::Parse(*parts)) {
            const auto root = table->Root();
            for (std::size_t i = 0; i < root.Size(); ++i) {
                const auto row = root.At(i);
                const auto index = row.Get("PartsIndex").Integer();
                if (!index || *index < 0 || Words(row, "Category") != "Hair")
                    continue;
                auto file = Words(row.Get("ModelUnit"), "Fmdb");
                file = file.substr(file.rfind('/') + 1);
                if (const auto dot = file.rfind(".fmdb"); dot != std::string::npos && dot > 0)
                    out->hairs_[int(*index)] = {file.substr(0, dot), row.Get("IsUseHairPartsModel").Bool().value_or(true)};
            }
        }
    return out->clothes_.empty() ? nullptr : out;
}

std::size_t FigureMaker::Bytes() const {
    std::size_t n = 0;
    for (const auto* m : {&skeleton_, &body_})
        for (const auto& mesh : m->meshes)
            n += (mesh.at.size() + mesh.normal.size()) * sizeof(Vec3) + mesh.index.size() * 4 +
                 mesh.holds.size() * sizeof(ModelMesh::Hold) + mesh.uv[0].size() * sizeof(Vec2);
    for (const auto* a : {&walk_, &wait_})
        for (const auto& b : a->bones)
            for (const auto& c : b.curves)
                n += c.keys.size() * sizeof(c.keys[0]);
    for (const auto& [hash, c] : clothes_)
        n += sizeof c + c.file.size() + c.fmdl.size() + c.project.size() + 32;
    return n;
}

std::optional<Rgba> FigureMaker::Texture(const std::string& name, int color) const {
    const std::string number{'.', char('0' + color / 10 % 10), char('0' + color % 10)};
    for (const auto& file : {name + number, name}) {
        const auto plain = Unpacked(read_, "Tex/" + file + ".bntx.zs");
        if (auto image = plain ? BntxImage(*plain, "", astc_, TextureSide) : std::nullopt)
            return image;
    }
    return std::nullopt;
}

// Everything that is drawn of a resident but its movement.
struct FigureMaker::Dressed {
    struct Layer {
        Model model;                        // its meshes, with their bones
        std::vector<std::optional<Rgba>> paint; // by mesh; none: not drawn
        std::vector<bool> cut;
        bool skin = false; // the body itself, under the clothes
    };
    std::vector<Layer> layers;
    Rgba head;
    std::vector<ModelMesh> behind; // skull, then hair; empty: no back
    std::array<Rgba, 2> behind_paint;
};

std::optional<std::vector<ModelMesh>> FigureMaker::Behind(const Resident& resident, const Rgba& head) const {
    constexpr std::size_t HairType = 0x44; // CharInfoEx, u16
    if (!skull_ || !resident.char_info || resident.char_info->size() < HairType + 2)
        return std::nullopt;
    const auto& info = *resident.char_info;
    const auto found = hairs_.find(info[HairType] | info[HairType + 1] << 8);
    if (found == hairs_.end() || found->second.more)
        return std::nullopt;
    const auto hair = Rigged(read_, found->second.fmdl, found->second.fmdl);
    if (!hair)
        return std::nullopt;
    std::vector<ModelMesh> out(2);
    const auto add = [](ModelMesh& to, const ModelMesh& from) {
        const auto base = std::uint32_t(to.at.size());
        to.at.insert(to.at.end(), from.at.begin(), from.at.end());
        to.normal.insert(to.normal.end(), from.normal.begin(), from.normal.end());
        for (const auto i : from.index)
            to.index.push_back(base + i);
        to.uv[0].resize(to.at.size());
    };
    for (const auto& mesh : skull_->meshes)
        if (skull_->materials[mesh.material].name == "mt_Head")
            add(out[0], mesh);
    for (const auto& mesh : hair->meshes)
        if (!hair->materials[mesh.material].shadow_only)
            add(out[1], mesh);
    if (out[0].index.empty() || out[1].index.empty())
        return std::nullopt;
    // The proof: seen from the front, the two must have the outline of the portrait, above the chin.
    Band band;
    const View view{UnitPx, 0, -1};
    band.Reset(PortraitSize, 0, BustTop, -1000);
    for (const auto& mesh : out) {
        Piece piece;
        piece.paint.both = true;
        piece.at = {PortraitUnits / 2, 0, ChinRow / UnitPx};
        piece.id = 1;
        auto flat = mesh; // no depth: straight ahead
        for (auto& p : flat.at)
            p.z = 0;
        piece.mesh = &flat;
        Raster::Solid(piece, view, band);
    }
    int both = 0, either = 0;
    for (std::size_t i = 0; i < band.id.size(); ++i) {
        const bool a = band.id[i] != 0, b = head.pixels[i * 4 + 3] >= 128;
        both += a && b, either += a || b;
    }
    return both >= SameOutline * either / 100 ? std::optional(std::move(out)) : std::nullopt;
}

std::optional<FigureMaker::Dressed> FigureMaker::Dress(const Resident& resident, const Catalog& catalog,
                                                       const Picture& portrait) const {
    constexpr auto Tops = Murmur3("Tops"), Bottoms = Murmur3("BottomsA"), Socks = Murmur3("BottomsB"),
                   Topslong = Murmur3("Topslong"), All = Murmur3("All"), Headwear = Murmur3("Headwear");
    if (!resident.outfit)
        return std::nullopt;
    auto head = HeadOf(portrait);
    const auto skin = SkinOf(portrait);
    if (!head || !skin)
        return std::nullopt;
    Dressed out;
    out.head = std::move(*head);

    // The body and what is painted on it: `_Skm` says where the cloth is, over the skin.
    std::array<std::pair<std::string, int>, 3> painted{}; // Tops, Bottoms, Socks: texture, colour
    const std::array<const char*, 3> parts{"Tops", "Bottoms", "Socks"};
    std::vector<std::pair<const Cloth*, int>> models;
    bool hat = false;
    for (const auto& w : WornBy(resident, catalog)) {
        const auto found = clothes_.find(w.cloth);
        if (found == clothes_.end())
            return std::nullopt;
        const auto& c = found->second;
        if (c.type == Headwear) {
            hat = true; // in the portrait
            continue;
        }
        if (!c.file.empty())
            models.emplace_back(&c, w.color);
        else if (!c.project.empty())
            painted[c.type == Socks ? 2 : c.type == Bottoms ? 1 : 0] = {c.project, w.color};
    }
    if (!hat) // the portrait shows it, its back is not read
        if (auto behind = Behind(resident, out.head)) {
            const auto hair = HairOf(portrait);
            if (hair) {
                out.behind = std::move(*behind);
                out.behind_paint = {Rgba{1, 1, true, {(*skin)[0], (*skin)[1], (*skin)[2], 255}},
                                    Rgba{1, 1, true, {(*hair)[0], (*hair)[1], (*hair)[2], 255}}};
            }
        }
    Dressed::Layer body;
    body.skin = true;
    body.model = body_;
    std::array<std::optional<Rgba>, 3> made;
    for (std::size_t i = 0; i < 3; ++i) {
        const auto name = (painted[i].first.empty() ? std::string("BodyBaseDefault") : painted[i].first) + "_" + parts[i];
        auto image = Texture(name + "_Alb", painted[i].second);
        const auto cover = Texture(name + "_Skm", 0);
        if (!image || !cover)
            return std::nullopt;
        for (int y = 0; y < image->height; ++y)
            for (int x = 0; x < image->width; ++x) {
                auto* p = image->pixels.data() + (std::size_t(y) * std::size_t(image->width) + std::size_t(x)) * 4;
                const int a = cover->pixels[(std::size_t(y * cover->height / image->height) * std::size_t(cover->width) +
                                             std::size_t(x * cover->width / image->width)) * 4];
                for (std::size_t k = 0; k < 3; ++k)
                    p[k] = std::uint8_t(((*skin)[k] * (255 - a) + p[k] * a) / 255);
                p[3] = 255;
            }
        made[i] = std::move(image);
    }
    for (const auto& mesh : body.model.meshes) {
        const auto& material = body.model.materials[mesh.material].name;
        body.paint.push_back(made[material == "mt_Socks" ? 2 : material == "mt_Bottoms" ? 1 : 0]);
        body.cut.push_back(false);
    }
    out.layers.push_back(std::move(body));

    for (const auto& [cloth, color] : models) {
        const bool main = cloth->type == Tops || cloth->type == Bottoms || cloth->type == Topslong || cloth->type == All;
        auto model = Rigged(read_, cloth->file, cloth->fmdl);
        if (!model && main)
            return std::nullopt;
        if (!model)
            continue;
        Dressed::Layer layer;
        bool any = false;
        for (const auto& mesh : model->meshes) {
            layer.paint.emplace_back();
            layer.cut.push_back(false);
            const auto& m = model->materials[mesh.material];
            // "Softmesh" moves the cloth, "Replace" waits for a drawing of the player's: neither is seen.
            if (m.shadow_only || m.name == "mt_Softmesh" || m.name == "mt_Replace")
                continue;
            const auto own = m.Texture("_a0");
            if (own.empty())
                continue;
            // A "Dummy_" material takes the textures of the cloth's project, by its own name.
            const std::string stem = own.starts_with("Dummy") ? cloth->project + "_" + m.name.substr(m.name.starts_with("mt_") ? 3 : 0)
                                                               : std::string(own.substr(0, own.rfind("_Alb")));
            auto image = Texture(stem + "_Alb", color);
            if (!image)
                continue;
            if (const auto hole = m.Texture("_alp0").empty() ? std::nullopt : Texture(stem + "_Msk", 0)) {
                for (int y = 0; y < image->height; ++y)
                    for (int x = 0; x < image->width; ++x)
                        image->pixels[(std::size_t(y) * std::size_t(image->width) + std::size_t(x)) * 4 + 3] =
                            hole->pixels[(std::size_t(y * hole->height / image->height) * std::size_t(hole->width) +
                                          std::size_t(x * hole->width / image->width)) * 4];
                layer.cut.back() = true;
            }
            layer.paint.back() = std::move(image);
            any = true;
        }
        if (!any && main)
            return std::nullopt;
        layer.model = std::move(*model);
        out.layers.push_back(std::move(layer));
    }
    return out;
}

float FigureMaker::Stride(Facing facing, int height) const {
    const float turn = facing == Facing::Right || facing == Facing::Left ? SideTurn * std::numbers::pi_v<float> / 180 : 0;
    const float along = turn != 0 ? std::sin(turn) : Deep;
    return stride_ * along * float(height) / Tall;
}

std::optional<FigureSheet> FigureMaker::Make(const Resident& resident, const Catalog& catalog, const Picture* portrait,
                                             int height, std::array<float, 3> tint) const {
    if (!portrait || height < 16 || height > 512)
        return std::nullopt;
    const auto dressed = Dress(resident, catalog, *portrait);
    if (!dressed)
        return std::nullopt;
    FigureSheet out;
    const float unit = float(height) / Tall; // pixels
    // Room for an arm's swing, for a foot and its shadow, and for high hair (ours).
    out.width = int(std::ceil(0.70f * float(height) / 2)) * 2;
    out.foot = int(std::ceil(1.02f * float(height)));
    out.height = out.foot + int(std::ceil(0.10f * float(height)));
    const View view{unit * Samples, 0, -1};
    const int wide = out.width * Samples, high = out.height * Samples;
    const float middle = float(out.width) / 2 / unit, foot = float(out.foot) / unit;

    ModelMesh card; // the portrait, upright, facing us
    const float half = PortraitUnits / 2, low = PortraitMiddle - half;
    card.at = {{-half, low + PortraitUnits, 0}, {half, low + PortraitUnits, 0}, {-half, low, 0}, {half, low, 0}};
    card.normal.assign(4, {0, 0, 1});
    card.uv[0] = {{0, 0}, {1, 0}, {0, 1}, {1, 1}};
    card.index = {0, 2, 1, 1, 2, 3};

    // Read as fine as it is drawn: an eye must not blink from one picture to the next.
    const int side = std::min(int(std::ceil(PortraitUnits * unit * Samples)), PortraitSize);
    const auto smaller = side < PortraitSize ? Downscale(dressed->head, side, side) : std::nullopt;
    const Rgba& head_paint = smaller ? *smaller : dressed->head;

    Band band;
    const auto draw = [&](const Animation& move, float frame, float degrees) {
        constexpr float Floor = -1000;
        band.Reset(wide, 0, high, Floor);
        const auto pose = PoseAt(skeleton_, &move, frame);
        const float a = degrees * std::numbers::pi_v<float> / 180, c = std::cos(a), s = std::sin(a);
        const auto turned = [&](Vec3 p) { return Vec3{c * p.x + s * p.z, p.y, c * p.z - s * p.x}; };
        for (const auto& layer : dressed->layers) {
            auto meshes = Carried(layer.model, pose);
            for (std::size_t i = 0; i < meshes.size(); ++i) {
                if (!layer.paint[i])
                    continue;
                for (auto& p : meshes[i].at) {
                    p = turned(p);
                    p.z *= Deep;
                    if (layer.skin) // further along our eye: the same pixel
                        p.y -= Under * Deep, p.z -= Under * Deep;
                }
                for (auto& n : meshes[i].normal)
                    n = turned(n);
                Piece piece;
                piece.mesh = &meshes[i];
                piece.paint.texture = &*layer.paint[i];
                piece.paint.cut_out = layer.cut[i];
                piece.paint.both = !layer.skin; // the inside of a sleeve or a skirt
                piece.at = {middle, 0, foot};
                piece.id = 1;
                Raster::Solid(piece, view, band);
            }
        }
        if (const auto head = pose.find("Head"); head != pose.end() && std::abs(degrees) > 90) {
            // The models stand straight at the bone, whose own axes are turned.
            const auto rest = std::find_if(skeleton_.bones.begin(), skeleton_.bones.end(),
                                           [](const ModelBone& b) { return b.name == "Head"; });
            const auto back = rest->world.Inverse().value_or(Affine{});
            const Vec3 from = rest->world.Move({}), bone = turned(head->second.Move({}));
            for (std::size_t i = 0; i < dressed->behind.size(); ++i) {
                auto mesh = dressed->behind[i];
                for (std::size_t v = 0; v < mesh.at.size(); ++v) {
                    mesh.at[v] = turned(head->second.Move(back.Move({mesh.at[v].x + from.x, mesh.at[v].y + from.y, mesh.at[v].z + from.z})));
                    mesh.at[v].z = (bone.z + HeadFront + BackDeep * (mesh.at[v].z - bone.z)) * Deep;
                    mesh.normal[v] = turned(head->second.Turn(back.Turn(mesh.normal[v])));
                }
                Piece piece;
                piece.mesh = &mesh;
                piece.paint.texture = &dressed->behind_paint[i];
                piece.paint.both = true;
                piece.at = {middle, 0, foot};
                piece.id = 3;
                Raster::Solid(piece, view, band);
            }
        } else if (head != pose.end()) {
            auto at = turned(head->second.Move({}));
            at.z = (at.z + HeadFront) * Deep;
            Piece piece;
            piece.mesh = &card;
            piece.paint.texture = &head_paint;
            piece.paint.cut_out = true;
            piece.paint.both = true;
            piece.at = {middle + at.x, at.y, foot + at.z};
            piece.id = 2;
            Raster::Solid(piece, view, band);
        }
        Picture picture{std::uint32_t(out.width), std::uint32_t(out.height), {}};
        picture.rgba.resize(std::size_t(out.width) * std::size_t(out.height) * 4);
        for (int y = 0; y < out.height; ++y)
            for (int x = 0; x < out.width; ++x) {
                float sum[3]{}, cover = 0;
                for (int j = 0; j < Samples; ++j)
                    for (int i = 0; i < Samples; ++i) {
                        const auto k = std::size_t((y * Samples + j) * wide + x * Samples + i);
                        if (band.id[k] == 0)
                            continue;
                        float shade = 1;
                        if (band.id[k] != 2) {
                            const auto& n = band.normal[k];
                            const float facing = (float(n[0]) * Sunward[0] + float(n[1]) * Sunward[1] + float(n[2]) * Sunward[2]) / 127;
                            shade = Bright + Shade * std::max(facing, 0.f);
                            shade *= shade; // the shade is in seen values, the colours are linear
                        }
                        const auto& t = band.color[k];
                        sum[0] += t.r * shade, sum[1] += t.g * shade, sum[2] += t.b * shade;
                        ++cover;
                    }
                auto* p = picture.rgba.data() + (std::size_t(y) * std::size_t(out.width) + std::size_t(x)) * 4;
                const float body = cover / (Samples * Samples);
                const float ex = (float(x) + 0.5f - float(out.width) / 2) / unit / ShadowWide,
                            ey = (float(y) + 0.5f - float(out.foot)) / unit / ShadowDeep;
                const float round = std::clamp(1 - (ex * ex + ey * ey), 0.f, 1.f);
                const float under = ShadowInk * std::min(1.f, round * 2) * (1 - body), whole = body + under;
                for (std::size_t k = 0; k < 3; ++k)
                    p[k] = whole > 0 ? std::uint8_t(std::lround(255 * ToSrgb(cover > 0 ? sum[k] / cover * tint[k] * body / whole : 0)))
                                     : std::uint8_t{0};
                p[3] = std::uint8_t(std::lround(255 * whole));
            }
        return picture;
    };
    const float step = float(walk_.frames) / FigureSheet::Steps;
    for (const float degrees : {SideTurn, -SideTurn, 0.f, 180.f})
        for (int i = 0; i < FigureSheet::Steps && (degrees != 180 || !dressed->behind.empty()); ++i)
            out.walk.push_back(draw(walk_, float(i) * step, degrees));
    out.stand = draw(wait_, 0, 0);
    return out;
}

} // namespace tlc
