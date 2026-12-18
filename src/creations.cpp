// SPDX-License-Identifier: GPL-3.0-or-later
#include "creations.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <limits>
#include <map>
#include <unordered_map>
#include <unordered_set>

#include "byml.h"
#include "canvas.h"
#include "catalog.h"
#include "zstd_decode.h"

namespace tlc {
namespace {

constexpr std::size_t MaxPlain = 1 << 20; // the largest surface is 256 KiB
// Ours: what is kept in memory of the pictures, packed, newest first. A full table of 972 slots of flat
// drawings is far below; past it a creation keeps its name and its place, without its picture.
constexpr std::size_t MaxKept = 32u << 20;

struct Kind {
    const char* name;     // UGC.<name>.*, and Ugc/Ugc<name>NNN
    const char* type;     // the field of its type; null: its kind has only one
};
// Order of CreationKind. GameDataList; the tables hold 300 clothes, 72 face paints, 100 of the others.
constexpr std::array<Kind, CreationKindCount> Kinds{{{"Cloth", "UGC.Cloth.UgcClothType"},
                                                     {"Food", nullptr},
                                                     {"Goods", "UGC.Goods.UgcGoodsType"},
                                                     {"Exterior", "UGC.Exterior.UgcMapObjectType"},
                                                     {"MapObject", "UGC.MapObject.UgcMapObjectType"},
                                                     {"MapFloor", nullptr},
                                                     {"Interior", nullptr},
                                                     {"FacePaint", nullptr}}};

std::uint32_t Fnv(std::uint32_t h, const void* data, std::size_t size) {
    const auto* p = static_cast<const std::uint8_t*>(data);
    for (std::size_t i = 0; i < size; ++i)
        h = (h ^ p[i]) * 16777619u;
    return h;
}

// Size of a file, side of its square, format, block height (log2 of GOBs). One rule gives them all: the
// smallest block that holds the rows, 16 GOBs at most, padded to whole blocks.
struct SurfaceSize {
    SurfaceUse use;
    std::size_t bytes;
    std::uint32_t side;
    RawFormat format;
    std::uint32_t log;
};
constexpr SurfaceSize SurfaceSizes[]{
    {SurfaceUse::Canvas, 262144, 256, RawFormat::Rgba8, 4},
    {SurfaceUse::Texture, 131072, 512, RawFormat::Bc1, 4},
    {SurfaceUse::Texture, 98304, 384, RawFormat::Bc1, 4},
    {SurfaceUse::Texture, 65536, 256, RawFormat::Bc3, 3},
    {SurfaceUse::Texture, 32768, 256, RawFormat::Bc1, 3},
    {SurfaceUse::Thumb, 65536, 256, RawFormat::Bc3, 3},
    {SurfaceUse::Thumb, 16384, 128, RawFormat::Bc3, 2},
};

void Once(std::vector<std::uint32_t>& into, std::uint32_t slot) {
    const auto at = std::lower_bound(into.begin(), into.end(), slot);
    if (at == into.end() || *at != slot)
        into.insert(at, slot);
}

std::array<float, 3> Hsv(const DrawnColour& c) {
    const float r = float(c.r) / 255, g = float(c.g) / 255, b = float(c.b) / 255;
    const float high = std::max({r, g, b}), low = std::min({r, g, b}), d = high - low;
    float h = 0;
    if (d > 0)
        h = high == r ? (g - b) / d : high == g ? 2 + (b - r) / d : 4 + (r - g) / d;
    h /= 6;
    return {h < 0 ? h + 1 : h, high > 0 ? d / high : 0, high};
}

// "Work/Model/.../GoodsBook00_Uia.ftxb" -> "GoodsBook00_Uia"
std::string Stem(std::optional<std::string_view> path) {
    if (!path)
        return {};
    auto s = path->substr(path->rfind('/') + 1);
    return std::string(s.substr(0, s.find('.')));
}

} // namespace

const Creation* CreationList::Find(std::uint32_t ground) const {
    const auto at = std::ranges::find_if(all, [&](const Creation& c) { return c.ground == ground; });
    return ground == 0 || at == all.end() ? nullptr : &*at;
}

std::optional<CreationList> ReadCreations(const SaveContainer& player, const SaveReader& file) {
    static constexpr std::uint32_t Lock = Murmur3("Lock"), Invalid = Murmur3("Invalid");
    CreationList out;
    bool any = false;
    for (std::size_t k = 0; k < Kinds.size(); ++k) {
        const std::string head = std::string("UGC.") + Kinds[k].name + ".";
        const auto state = player.Words(head + "State");
        if (!state)
            continue;
        any = true;
        const auto names = player.Texts(head + "Name");
        const auto hashes = player.Words(head + "Hash");
        const auto times = player.Words64(head + "EntryTime");
        const auto types = Kinds[k].type ? player.Words(Kinds[k].type) : std::nullopt;
        for (std::size_t i = 0; i < state->size() && i < 1000; ++i) {
            if ((*state)[i] == Lock || (*state)[i] == 0)
                continue;
            Creation c;
            c.kind = CreationKind(k);
            c.slot = std::uint32_t(i);
            c.hash = hashes && i < hashes->size() ? (*hashes)[i] : 0;
            c.type = types && i < types->size() && (*types)[i] != Invalid ? (*types)[i] : 0;
            c.name = names && i < names->size() ? (*names)[i] : std::string{};
            c.made = times && i < times->size() ? (*times)[i] : 0;
            out.all.push_back(std::move(c));
        }
    }
    if (!any)
        return std::nullopt;
    std::ranges::stable_sort(out.all, [](const Creation& a, const Creation& b) { return a.made > b.made; });
    std::size_t kept = 0;
    for (auto& c : out.all) {
        std::uint32_t h = Fnv(2166136261u, &c.slot, sizeof c.slot);
        h = Fnv(h, &c.kind, 1);
        const auto load = [&](const char* tail) -> std::shared_ptr<const ByteVector> {
            char path[64];
            std::snprintf(path, sizeof path, "Ugc/Ugc%s%03u%s", Kinds[std::size_t(c.kind)].name, c.slot, tail);
            auto bytes = file && kept < MaxKept ? file(path) : std::nullopt;
            if (!bytes || bytes->empty() || bytes->size() > MaxPlain)
                return nullptr;
            kept += bytes->size();
            h = Fnv(h, bytes->data(), bytes->size());
            return std::make_shared<const ByteVector>(std::move(*bytes));
        };
        if (c.kind != CreationKind::FacePaint) // it has no small picture: the game draws it on the face
            c.thumb = load("_Thumb.ugctex.zs");
        c.canvas = load(".canvas.zs");
        c.texture = load(".ugctex.zs");
        // The pages write its name and lay its folds: they are part of its look. The map shows neither.
        c.look = Fnv(Fnv(h, &c.type, sizeof c.type), c.name.data(), c.name.size());
        // A name of our own for the map, different each time the drawing changes: the maps are drawn again
        // and nothing they keep by floor can be stale. Bit 0 keeps it from being 0.
        c.ground = Fnv(h, "ground", 6) | 1;
    }
    return out;
}

void PlaceCreations(Island& island, CreationList creations, const SaveContainer& mii, const SaveContainer& map) {
    static constexpr std::uint32_t Ugc = Murmur3("UGC");
    auto& all = creations.all;
    std::map<std::pair<CreationKind, std::uint32_t>, Creation*> by_slot;
    std::unordered_map<std::uint32_t, Creation*> by_hash;
    for (auto& c : all) {
        by_slot[{c.kind, c.slot}] = &c;
        if (c.hash != 0)
            by_hash.emplace(c.hash, &c);
    }
    const auto at_slot = [&](CreationKind kind, std::uint32_t raw) -> Creation* { // -1: none
        const auto it = std::int32_t(raw) < 0 ? by_slot.end() : by_slot.find({kind, raw});
        return it == by_slot.end() ? nullptr : it->second;
    };
    const auto& residents = island.residents;
    const auto lives = [&](std::size_t slot) {
        return residents && std::ranges::any_of(*residents, [&](const Resident& r) { return r.slot == slot; });
    };

    // One line per resident, `each` values long.
    const auto worn = [&](const char* field, CreationKind kind, std::size_t each) {
        const auto v = mii.Words(field);
        for (std::size_t i = 0; v && i < v->size(); ++i)
            if (auto* c = at_slot(kind, (*v)[i]); c && lives(i / each))
                Once(c->residents, std::uint32_t(i / each));
    };
    worn("Mii.MiiMisc.ClothInfo.TopsUGCIndex", CreationKind::Cloth, 1);
    worn("Mii.MiiMisc.ClothInfo.BottomsUGCIndex", CreationKind::Cloth, 1);
    worn("Mii.MiiMisc.ClothInfo.HeadwearUGCIndex", CreationKind::Cloth, 1);
    worn("Mii.Belongings.GoodsOwnInfoSlot.UgcGoodsIndex", CreationKind::Goods, 12); // 840 = 70 x 12
    worn("Mii.MiiMisc.FaceInfo.FacePaintIndex", CreationKind::FacePaint, 1);

    std::unordered_map<std::uint32_t, std::vector<Position>> cells; // by Creation::ground, as met
    // Walls and floors of the houses: 630 = 70 houses x 9 rooms, House.MapId the house.
    const auto ids = map.Words("House.MapId");
    for (const char* field : {"House.RoomSettings.OverrideFloorUgcHash", "House.RoomSettings.OverrideWallUgcHash"}) {
        const auto v = map.Words(field);
        const auto homes = mii.Words("Mii.Location.HouseMapId");
        if (!v || !ids || !homes || ids->empty() || v->size() % ids->size() != 0)
            continue;
        const std::size_t rooms = v->size() / ids->size();
        for (std::size_t i = 0; i < v->size(); ++i) {
            const auto c = (*v)[i] == 0 ? by_hash.end() : by_hash.find((*v)[i]);
            const auto id = (*ids)[i / rooms];
            if (c == by_hash.end() || std::int32_t(id) < 0)
                continue;
            for (std::size_t r = 0; r < homes->size(); ++r)
                if ((*homes)[r] == id && lives(r))
                    Once(c->second->residents, std::uint32_t(r));
            if (island.placed)
                for (const auto& o : *island.placed)
                    if (o.link && std::uint32_t(*o.link) == id)
                        cells[c->second->ground].push_back(o.cell);
        }
    }
    // The floor: "UGC", and which one beside it.
    const auto which = map.Words("MapGrid.GridX.GridZ.UgcIndex");
    if (island.floor && which && which->size() == island.floor->size())
        for (std::size_t i = 0; i < which->size(); ++i)
            if ((*island.floor)[i] == Ugc)
                if (const auto* c = at_slot(CreationKind::MapFloor, (*which)[i])) {
                    (*island.floor)[i] = c->ground;
                    cells[c->ground].push_back({std::int32_t(i / MapHeight), std::int32_t(i % MapHeight)});
                }
    // What stands on it.
    if (island.placed)
        for (auto& o : *island.placed)
            if (const auto c = o.creation == 0 ? by_hash.end() : by_hash.find(o.creation); c != by_hash.end()) {
                o.creation = c->second->ground;
                cells[o.creation].push_back(o.cell);
            } else {
                o.creation = 0;
            }
    for (auto& c : all)
        if (const auto it = cells.find(c.ground); it != cells.end()) {
            auto& v = it->second;
            const auto key = [](const Position& p) { return std::pair{p.x, p.y}; };
            std::ranges::sort(v, {}, key);
            v.erase(std::ranges::unique(v, {}, key).begin(), v.end());
            c.cells = std::move(v);
        }
    island.creations = std::make_shared<const CreationList>(std::move(creations));
}

std::optional<Picture> DecodeSurface(ByteView plain, SurfaceUse use) {
    const auto* size = std::ranges::find_if(SurfaceSizes, [&](const SurfaceSize& s) {
        return s.use == use && s.bytes == plain.size();
    });
    if (size == std::end(SurfaceSizes))
        return std::nullopt;
    auto image = RawSurface(plain, size->side, size->side, size->format, size->log);
    if (!image)
        return std::nullopt;
    // The values are linear light, as those of the game's materials.
    const auto& encode = draw::SrgbTable();
    for (std::size_t i = 0; i < image->pixels.size(); ++i)
        if (i % 4 != 3)
            image->pixels[i] = encode[std::size_t(image->pixels[i] * 4096 + 127) / 255];
    return Picture{size->side, size->side, std::move(image->pixels)};
}

std::optional<Picture> ReadSurface(const ByteVector* packed, SurfaceUse use) {
    const auto plain = packed ? ZstdDecode(*packed, MaxPlain) : std::nullopt;
    return plain ? DecodeSurface(*plain, use) : std::nullopt;
}

namespace {
std::optional<Picture> First(const Creation& c, std::initializer_list<SurfaceUse> order) {
    for (const auto use : order) {
        const auto& file = use == SurfaceUse::Canvas ? c.canvas : use == SurfaceUse::Texture ? c.texture : c.thumb;
        if (auto p = ReadSurface(file.get(), use))
            return p;
    }
    return std::nullopt;
}
} // namespace

std::optional<Picture> CreationThumb(const Creation& c) {
    return First(c, {SurfaceUse::Thumb, SurfaceUse::Canvas, SurfaceUse::Texture});
}
std::optional<Picture> CreationDrawing(const Creation& c) {
    return First(c, {SurfaceUse::Canvas, SurfaceUse::Texture, SurfaceUse::Thumb});
}
std::optional<Picture> CreationTexture(const Creation& c) {
    return First(c, {SurfaceUse::Texture, SurfaceUse::Canvas});
}

std::optional<Rgba> CreationCover(const Creation& c, int side) {
    const auto p = CreationTexture(c);
    const auto small = p ? Downscale({int(p->width), int(p->height), true, p->rgba}, side, side) : std::nullopt;
    if (!small)
        return std::nullopt;
    constexpr float Base = 0.92549f; // BaseColorGround, behind what is left transparent
    const auto& linear = draw::LinearTable();
    Rgba out{side, side, false, ByteVector(std::size_t(side) * std::size_t(side) * 4, 255)};
    for (std::size_t i = 0; i < out.pixels.size(); i += 4) {
        const float a = float(small->pixels[i + 3]) / 255;
        for (std::size_t k = 0; k < 3; ++k)
            out.pixels[i + k] =
                std::uint8_t(std::lround((linear[small->pixels[i + k]] * a + Base * (1 - a)) * 255));
    }
    return out;
}

std::vector<DrawnColour> ColoursOf(const Picture& drawing, std::size_t most) {
    struct Entry {
        std::array<int, 3> v;
        int n;
    };
    std::unordered_map<std::uint32_t, int> seen;
    int total = 0;
    for (std::size_t i = 0; i + 3 < drawing.rgba.size(); i += 4)
        if (drawing.rgba[i + 3] >= 128) {
            ++seen[std::uint32_t(drawing.rgba[i]) << 16 | std::uint32_t(drawing.rgba[i + 1]) << 8 | drawing.rgba[i + 2]];
            ++total;
        }
    if (total == 0 || most == 0)
        return {};
    std::vector<Entry> all;
    for (const auto& [rgb, n] : seen)
        all.push_back({{int(rgb >> 16 & 255), int(rgb >> 8 & 255), int(rgb & 255)}, n});
    std::ranges::sort(all, {}, &Entry::v); // the same drawing gives the same colours, whatever the table's order

    // Boxes of colours, the widest (by its spread and its pixels) cut at its mean until there are enough.
    struct Box {
        std::size_t from, to;
        int axis = 0;
        double weight = 0;
    };
    const auto measure = [&](Box b) {
        double n = 0, mean[3]{}, spread[3]{};
        for (auto i = b.from; i < b.to; ++i)
            for (std::size_t k = 0; k < 3; ++k)
                mean[k] += double(all[i].v[k]) * all[i].n, n += k == 0 ? all[i].n : 0;
        for (auto i = b.from; i < b.to; ++i)
            for (std::size_t k = 0; k < 3; ++k)
                spread[k] += (all[i].v[k] - mean[k] / n) * (all[i].v[k] - mean[k] / n) * all[i].n;
        b.axis = int(std::max_element(spread, spread + 3) - spread);
        b.weight = spread[b.axis];
        return b;
    };
    std::vector<Box> boxes{measure({0, all.size()})};
    while (boxes.size() < most * 2) { // twice as many: the close ones are put together below
        auto& wide = *std::ranges::max_element(boxes, {}, &Box::weight);
        if (wide.weight <= 0)
            break;
        double n = 0, sum = 0;
        for (auto i = wide.from; i < wide.to; ++i)
            n += all[i].n, sum += double(all[i].v[std::size_t(wide.axis)]) * all[i].n;
        const auto cut = std::stable_partition(
            all.begin() + std::ptrdiff_t(wide.from), all.begin() + std::ptrdiff_t(wide.to),
            [&](const Entry& e) { return e.v[std::size_t(wide.axis)] <= sum / n; });
        const auto middle = std::size_t(cut - all.begin());
        const Box right = measure({middle, wide.to});
        wide = measure({wide.from, middle});
        boxes.push_back(right);
    }
    // Each box by its most present colour, which is in the drawing.
    std::vector<Entry> chosen;
    for (const auto& b : boxes) {
        Entry e = all[b.from];
        int n = 0;
        for (auto i = b.from; i < b.to; ++i) {
            n += all[i].n;
            if (all[i].n > e.n)
                e = all[i];
        }
        chosen.push_back({e.v, n});
    }
    std::ranges::stable_sort(chosen, std::greater{}, &Entry::n);
    std::vector<DrawnColour> out;
    std::vector<Entry> kept;
    constexpr int Apart = 24;                        // sRGB steps on one channel at least: ours
    const int least = std::max(1, total / 1000);     // a thousandth of the drawing: ours
    for (const auto& e : chosen) {
        const bool close = std::ranges::any_of(kept, [&](const Entry& o) {
            return std::abs(o.v[0] - e.v[0]) < Apart && std::abs(o.v[1] - e.v[1]) < Apart && std::abs(o.v[2] - e.v[2]) < Apart;
        });
        if (close || e.n < least || kept.size() == most)
            continue;
        kept.push_back(e);
        out.push_back({std::uint8_t(e.v[0]), std::uint8_t(e.v[1]), std::uint8_t(e.v[2])});
    }
    return out;
}

PickerPlace PlaceInPicker(const DrawnColour& c) {
    const auto [h, s, v] = Hsv(c);
    return {s, 1 - v, s > 0 && h > 0 ? 1 - h : 0}; // a grey has no hue, and the bar opens on red
}

DrawnColour PickerAt(float hue, float x, float y) {
    const float h = (1 - std::clamp(hue, 0.f, 1.f)) * 6, v = 1 - std::clamp(y, 0.f, 1.f), s = std::clamp(x, 0.f, 1.f);
    const auto channel = [&](float shift) {
        const float k = std::fmod(h + shift, 6.f);
        const float on = std::clamp(std::abs(k - 3) - 1, 0.f, 1.f);
        return std::uint8_t(std::lround(v * (1 - s + s * on) * 255));
    };
    return {channel(0), channel(4), channel(2)};
}
DrawnColour PickerHue(float hue) { return PickerAt(hue, 1, 0); }

CanvasGuide GuideOf(const SaveReader& rom, const Creation& c) {
    if (c.type == 0 || !rom)
        return {};
    const bool cloth = c.kind == CreationKind::Cloth;
    const auto plain = ReadTable(rom, cloth ? "UgcClothParam" : "UgcObj");
    const auto doc = plain ? Byml::Parse(*plain) : std::nullopt;
    if (!doc)
        return {};
    const auto rows = doc->Root();
    for (std::size_t i = 0; i < rows.Size(); ++i) {
        const auto row = rows.At(i);
        if (row.Get("UgcType").Integer() != std::int64_t(c.type))
            continue;
        const auto detail = row.Get("UvDetail");
        return cloth ? CanvasGuide{Stem(row.Get("UvMask").String()), Stem(row.Get("UvGuide").String())}
                     : CanvasGuide{Stem(detail.Get("MaskTexture").String()), Stem(detail.Get("GuideTexture").String())};
    }
    return {};
}

} // namespace tlc
