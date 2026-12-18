// SPDX-License-Identifier: GPL-3.0-or-later
// Offsets measured on the base RomFS (1.0.0): the same on the 191 models of the 121 files that the map's
// actors name. No code taken from elsewhere (docs/REFERENCES.md).
#include "bfres.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace tlc {
namespace {

// Far above the game's largest map model (25 bones, 30 shapes, 79 532 vertices, 106 194 indices): a
// damaged file cannot ask for much memory.
constexpr std::uint32_t MaxBones = 1024, MaxParts = 512, MaxVertices = 1 << 20, MaxIndices = 3 << 20;

// Out of range reads give 0 and leave `ok` false: checked once at the end of each step.
struct Reader {
    ByteView b;
    bool ok = true;

    bool Fits(std::uint64_t at, std::uint64_t n) {
        const bool fits = at <= b.size() && n <= b.size() - at;
        ok = ok && fits;
        return fits;
    }
    std::uint64_t Get(std::uint64_t at, int n) {
        if (!Fits(at, std::uint64_t(n)))
            return 0;
        std::uint64_t v = 0;
        for (int i = 0; i < n; ++i)
            v |= std::uint64_t(b[std::size_t(at) + std::size_t(i)]) << (8 * i);
        return v;
    }
    std::uint32_t U8(std::uint64_t at) { return std::uint32_t(Get(at, 1)); }
    std::uint32_t U16(std::uint64_t at) { return std::uint32_t(Get(at, 2)); }
    std::uint32_t U32(std::uint64_t at) { return std::uint32_t(Get(at, 4)); }
    std::uint64_t U64(std::uint64_t at) { return Get(at, 8); }
    float F32(std::uint64_t at) {
        const float v = std::bit_cast<float>(U32(at));
        ok = ok && std::isfinite(v) && std::abs(v) < 1e6f;
        return v;
    }
    bool Magic(std::uint64_t at, std::string_view m) {
        const bool same = Fits(at, m.size()) && std::equal(m.begin(), m.end(), b.begin() + std::ptrdiff_t(at),
                                                           [](char a, std::uint8_t c) { return std::uint8_t(a) == c; });
        ok = ok && same;
        return same;
    }
    // A string is a u16 length, then its bytes. A null pointer is the empty string.
    std::string_view String(std::uint64_t at) {
        const std::uint32_t n = at ? U16(at) : 0;
        if (n == 0 || !Fits(at + 2, n))
            return {};
        return {reinterpret_cast<const char*>(b.data()) + at + 2, n};
    }
    // Keys of a dictionary, in the order of the array it names. Entry 0 is the root of its tree.
    std::vector<std::string_view> Keys(std::uint64_t at) {
        std::vector<std::string_view> out;
        const std::uint32_t n = at ? U32(at + 4) : 0;
        if (n > MaxParts)
            ok = false;
        for (std::uint32_t i = 0; ok && i < n; ++i)
            out.push_back(String(U64(at + 8 + 16ull * (i + 1) + 8)));
        return out;
    }
};

struct Skeleton {
    std::vector<ModelBone> bones;
    std::vector<std::uint32_t> indices; // of a vertex's matrix index: the smooth ones, then the rigid ones
    std::uint32_t smooth = 0;
};

Skeleton ReadSkeleton(Reader& r, std::uint64_t at) {
    Skeleton out;
    const std::uint32_t mode = r.U32(at + 4) >> 12 & 7; // 0 quaternion, 1 Euler XYZ in radians
    const std::uint64_t bones = r.U64(at + 0x10), list = r.U64(at + 0x18);
    const std::uint32_t count = r.U16(at + 0x38);
    out.smooth = r.U16(at + 0x3A);
    const std::uint32_t total = out.smooth + r.U16(at + 0x3C);
    if (count == 0 || count > MaxBones || total > 2 * MaxBones || mode > 1)
        r.ok = false;
    for (std::uint32_t i = 0; r.ok && i < count; ++i) {
        const std::uint64_t bone = bones + 0x58ull * i;
        const std::uint32_t parent = r.U16(bone + 0x22);
        ModelBone add;
        add.name = r.String(r.U64(bone));
        add.rest.euler = mode == 1; // Rz * Ry * Rx
        for (std::size_t k = 0; k < 3; ++k) {
            add.rest.scale[k] = r.F32(bone + 0x30 + 4 * k);
            add.rest.at[k] = r.F32(bone + 0x4C + 4 * k);
        }
        for (std::size_t k = 0; k < 4; ++k)
            add.rest.turn[k] = r.F32(bone + 0x3C + 4 * k);
        if (parent != 0xFFFF && parent >= i) { // parents come first
            r.ok = false;
            break;
        }
        add.parent = parent == 0xFFFF ? -1 : int(parent);
        add.world = add.parent < 0 ? add.rest.Matrix() : out.bones[parent].world * add.rest.Matrix();
        out.bones.push_back(std::move(add));
    }
    for (std::uint32_t i = 0; r.ok && i < total; ++i) {
        out.indices.push_back(r.U16(list + 2ull * i));
        if (out.indices.back() >= count)
            r.ok = false;
    }
    return out;
}

// One vertex attribute: where its first value is, the distance to the next, and its format.
struct Attribute {
    std::uint64_t at = 0;
    std::uint32_t stride = 0, format = 0;
};

// Bytes of one value of a format, 0 when it is not read. High byte: components; low byte: 1 UNORM,
// 2 SNORM, 3 UINT, 5 FLOAT. These are all the formats of the map's models.
std::uint32_t BytesOf(std::uint32_t format) {
    switch (format) {
    case 0x0203: return 1;                                                          // u8
    case 0x0901: case 0x0902: case 0x0903: return 2;                                // 8, 8
    case 0x0B01: case 0x0B02: case 0x0B03: case 0x0E02: return 4;                   // 8 x 4; 10, 10, 10, 2
    case 0x1201: case 0x1202: case 0x1205: return 4;                                // 16, 16
    case 0x1505: case 0x1705: return 8;                                             // 16 x 4; 32, 32
    case 0x1805: return 12;                                                         // 32 x 3
    default: return 0;
    }
}

float Half(std::uint32_t v) {
    const int exponent = int(v >> 10 & 31);
    const float part = float(v & 1023) / 1024;
    const float out = exponent ? std::ldexp(1 + part, exponent - 15) : std::ldexp(part, -14);
    return v & 0x8000 ? -out : out; // 31 (infinities) stays finite: 65536 and more, no model is that large
}

// The four values of a vertex's bones or shares: one byte or two bytes each.
std::array<float, 4> Four(Reader& r, const Attribute& a, std::uint32_t vertex) {
    const std::uint64_t at = a.at + std::uint64_t(a.stride) * vertex;
    const std::uint32_t kind = a.format & 0xFF, size = a.format >> 8;
    const std::size_t count = size == 0x02 ? 1 : size == 0x09 || size == 0x12 ? 2 : 4;
    const int width = size <= 0x0B ? 1 : 2;
    if ((kind != 1 && kind != 3) || (size != 0x02 && size != 0x09 && size != 0x0B && size != 0x12 && size != 0x15))
        r.ok = false;
    std::array<float, 4> out{};
    for (std::size_t k = 0; k < count; ++k) {
        const auto v = float(r.Get(at + std::uint64_t(width) * k, width));
        out[k] = kind == 1 ? v / float((1u << (8 * width)) - 1) : v;
    }
    return out;
}

std::array<float, 3> Value(Reader& r, const Attribute& a, std::uint32_t vertex) {
    const std::uint64_t at = a.at + std::uint64_t(a.stride) * vertex;
    std::array<float, 3> out{};
    const std::uint32_t kind = a.format & 0xFF, size = a.format >> 8;
    if (size == 0x0E) {
        const std::uint32_t v = r.U32(at);
        for (std::size_t k = 0; k < 3; ++k) {
            const int s = int(v >> (10 * k) & 1023);
            out[k] = std::max(float(s > 511 ? s - 1024 : s) / 511, -1.f);
        }
        return out;
    }
    const std::size_t count = size == 0x02 ? 1 : size == 0x09 || size == 0x12 || size == 0x17 ? 2 : 3;
    const int width = size <= 0x0B ? 1 : size <= 0x15 ? 2 : 4;
    const float top = float((1u << (8 * std::min(width, 2) - (kind == 2))) - 1);
    for (std::size_t k = 0; k < count; ++k) {
        const std::uint64_t from = at + std::uint64_t(width) * k;
        if (width == 4) {
            out[k] = r.F32(from);
            continue;
        }
        const std::uint32_t v = std::uint32_t(r.Get(from, width));
        if (kind == 5)
            out[k] = Half(v);
        else if (kind == 3)
            out[k] = float(v);
        else if (kind == 2)
            out[k] = std::max(float(width == 1 ? std::int8_t(v) : std::int16_t(v)) / top, -1.f);
        else
            out[k] = float(v) / top;
    }
    return out;
}

// The shader's options (GameUber): keys of the dictionary at +0x40 of its description, values in the material's
// own block at `info`: +0x28 bits of the first ones, +0x30 texts of the others, +0x38 the place of each in the
// dictionary (i16, null: in order), +0x46 how many are bits, +0x48 how many in all. An option that is not there
// has the shader's default. Checked by what the materials of the map's
// models say (docs/ASSETS.md). By value: what
// is wrong here only costs the material its own light.
ModelMaterial::OwnLight ReadOwnLight(Reader r, std::uint64_t info, std::uint64_t shader, std::uint64_t values) {
    const auto names = r.Keys(r.U64(shader + 0x40));
    const std::uint64_t bits = r.U64(info + 0x28), texts = r.U64(info + 0x30), places = r.U64(info + 0x38);
    const std::uint32_t flags = r.U16(info + 0x46), count = r.U16(info + 0x48);
    if (flags > count || count > names.size())
        return {};
    bool emits = false, mapped = false, at_night = false, switched = false, times_albedo = false, leaf = false;
    ModelMaterial::OwnLight out;
    for (std::uint32_t i = 0; r.ok && i < count; ++i) {
        const std::uint32_t place = places ? r.U16(places + 2ull * i) : i;
        if (place >= names.size())
            return {};
        const auto& name = names[place];
        if (i >= flags) {
            if (name == "texcoord_select_emmmap")
                out.emission_uv = r.String(r.U64(texts + 8ull * (i - flags))) == "1" ? 1 : 0;
            continue;
        }
        const bool on = r.U8(bits + i / 8) >> (i % 8) & 1;
        if (name == "enable_emission")
            emits = on;
        else if (name == "enable_emission_map")
            mapped = on;
        else if (name == "enable_night_emission")
            at_night = on;
        else if (name == "enable_emission_with_switch")
            switched = on;
        else if (name == "mul_emission_by_albedo")
            times_albedo = on;
        else if (name == "enable_transmission")
            leaf = on;
        else if (name == "enable_shading")
            out.shaded = on;
    }
    const std::uint64_t parameters = r.U64(shader + 0x20);
    const auto keys = r.Keys(r.U64(shader + 0x28));
    std::array<float, 3> color{1, 1, 1}, back{};
    float day = 0, night = 0, rate = 0;
    for (std::size_t i = 0; r.ok && i < keys.size(); ++i) {
        const auto value = [&](std::uint64_t k) {
            return std::max(0.f, r.F32(values + r.U16(parameters + 24 * i + 16) + 4 * k));
        };
        if (keys[i] == "emission_color")
            color = {value(0), value(1), value(2)};
        else if (keys[i] == "transmission_color_backlight")
            back = {value(0), value(1), value(2)};
        else if (keys[i] == "emission_intensity")
            day = value(0);
        else if (keys[i] == "night_emission_intensity")
            night = value(0);
        else if (keys[i] == "transmission_rate")
            rate = value(0);
    }
    if (!r.ok)
        return {};
    // Without a map of its own the light would cover the whole part, and times the paint is not read: none.
    const bool lit = emits && mapped && !times_albedo;
    for (std::size_t k = 0; k < 3; ++k) {
        out.emission[k] = lit && !switched ? color[k] * day : 0;
        out.night_emission[k] = lit ? color[k] * (at_night ? night : day) : 0;
        out.through[k] = leaf ? back[k] * rate : 0;
    }
    return out;
}

ModelMaterial ReadMaterial(Reader& r, std::uint64_t at, bool& pick_only) {
    using Mode = ModelMaterial::Mode;
    ModelMaterial out;
    r.Magic(at, "FMAT");
    out.name = r.String(r.U64(at + 8));
    const std::uint64_t names = r.U64(at + 0x20);
    const auto samplers = r.Keys(r.U64(at + 0x38));
    for (std::size_t i = 0; r.ok && i < samplers.size(); ++i)
        out.textures.emplace_back(samplers[i], r.String(r.U64(names + 8 * i)));

    const std::uint64_t shader = r.U64(r.U64(at + 0x10));
    // Render states: values at +0x40, their counts at +0x48 and their places at +0x50; kinds in the shader
    // description (16 bytes each, 2 is text).
    const std::uint64_t kinds = r.U64(shader + 0x10), data = r.U64(at + 0x40), counts = r.U64(at + 0x48),
                        places = r.U64(at + 0x50);
    const auto states = r.Keys(r.U64(shader + 0x18));
    for (std::size_t i = 0; r.ok && i < states.size(); ++i) {
        const auto& key = states[i];
        if (!key.starts_with("gsys_") && key != "gpu_pick_only")
            continue;
        if (r.U8(kinds + 16 * i + 8) != 2 || r.U16(counts + 2 * i) == 0)
            continue;
        const auto value = r.String(r.U64(data + r.U16(places + 2 * i)));
        if (key == "gsys_render_state_mode")
            out.mode = value == "mask"          ? Mode::Mask
                       : value == "translucent" ? Mode::Translucent
                       : value == "custom"      ? Mode::Custom
                                                : Mode::Opaque;
        else if (key == "gsys_render_state_display_face")
            out.both = value == "both";
        else if (key == "gsys_dynamic_depth_shadow")
            out.casts = value == "1";
        else if (key == "gsys_dynamic_depth_shadow_only")
            out.shadow_only = value == "1";
        else if (key == "gpu_pick_only")
            pick_only = value == "1";
    }
    const std::uint64_t parameters = r.U64(shader + 0x20), values = r.U64(at + 0x58);
    const auto keys = r.Keys(r.U64(shader + 0x28));
    for (std::size_t i = 0; r.ok && i < keys.size(); ++i)
        if (keys[i] == "const_color_albedo")
            for (std::size_t k = 0; k < 3; ++k)
                out.color[k] = std::max(0.f, r.F32(values + r.U16(parameters + 24 * i + 16) + 4 * k));
    if (r.ok)
        out.own = ReadOwnLight(r, r.U64(at + 0x10), shader, values);
    return out;
}

// The triangles of a shape in model space, with only the vertices they use.
ModelMesh ReadShape(Reader& r, std::uint64_t at, std::uint64_t buffers, const Skeleton& bones, int lod,
                    bool holds, std::uint32_t& vertices, std::uint32_t& indices) {
    ModelMesh out;
    r.Magic(at, "FSHP");
    out.name = r.String(r.U64(at + 8));
    const std::uint64_t fvtx = r.U64(at + 0x10);
    const std::uint32_t lods = r.U8(at + 0x5B), bone = r.U16(at + 0x54), skin = r.U8(at + 0x5A);
    r.Magic(fvtx, "FVTX");
    if (lods == 0 || (skin == 0 && bone >= bones.bones.size()))
        r.ok = false;

    const std::uint64_t mesh = r.U64(at + 0x18) + 0x38ull * std::uint32_t(std::clamp(lod, 0, int(lods) - (lods > 0)));
    const std::uint32_t kind = r.U32(mesh + 0x28), count = r.U32(mesh + 0x2C), base = r.U32(mesh + 0x30);
    const std::uint64_t list = buffers + r.U32(mesh + 0x20);
    if (r.U32(mesh + 0x24) != 3 || kind > 2 || count % 3 != 0) // 3: a list of triangles
        r.ok = false;
    const int width = 1 << std::min(kind, 2u);

    const std::uint64_t attributes = r.U64(fvtx + 8), sizes = r.U64(fvtx + 0x30), strides = r.U64(fvtx + 0x38);
    const std::uint32_t total = r.U32(fvtx + 0x50), align = r.U16(fvtx + 0x56);
    vertices += std::min(total, MaxVertices);
    indices += std::min(count, MaxIndices);
    if (total == 0 || total > MaxVertices || vertices > MaxVertices || indices > MaxIndices ||
        !std::has_single_bit(align) || !r.Fits(list, std::uint64_t(count) * std::uint64_t(width)))
        r.ok = false;
    if (!r.ok)
        return out;

    // The buffers of the shape follow each other, each on a multiple of `align`.
    std::vector<std::uint64_t> starts;
    std::uint64_t next = r.U32(fvtx + 0x48);
    for (std::uint32_t i = 0; i < r.U8(fvtx + 0x4D); ++i) {
        starts.push_back(buffers + next);
        next = (next + r.U32(sizes + 16ull * i) + align - 1) / align * align;
    }
    std::optional<Attribute> place, normal, uv[3], matrix, share;
    for (std::uint32_t i = 0; r.ok && i < r.U8(fvtx + 0x4C); ++i) {
        const std::uint64_t entry = attributes + 16ull * i;
        const auto name = r.String(r.U64(entry));
        auto* slot = name == "_p0"   ? &place
                     : name == "_n0" ? &normal
                     : name == "_u0" ? &uv[0]
                     : name == "_u1" ? &uv[1]
                     : name == "_u2" ? &uv[2]
                     : name == "_i0" ? &matrix
                     : name == "_w0" && holds ? &share
                                     : nullptr;
        if (!slot)
            continue;
        const std::uint32_t buffer = r.U8(entry + 14);
        if (buffer >= starts.size()) {
            r.ok = false;
            break;
        }
        const Attribute a{starts[buffer] + r.U16(entry + 12), r.U32(strides + 16ull * buffer), r.U32(entry + 8)};
        const std::uint32_t bytes = BytesOf(a.format);
        if (bytes == 0 || !r.Fits(a.at, std::uint64_t(a.stride) * (total - 1) + bytes))
            r.ok = false;
        if (slot == &matrix && (a.format & 0xFF) != 3) // a number
            r.ok = false;
        *slot = a;
    }
    if (!place || !normal || (skin == 1 && !matrix) || (holds && (skin > 4 || (skin > 1 && (!matrix || !share)))))
        r.ok = false;
    if (!r.ok)
        return out;

    constexpr std::uint32_t Unused = 0xFFFFFFFF;
    std::vector<std::uint32_t> kept(total, Unused);
    out.index.reserve(count);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint64_t v = r.Get(list + std::uint64_t(i) * std::uint64_t(width), width) + base;
        if (v >= total) {
            r.ok = false;
            return out;
        }
        auto& slot = kept[std::size_t(v)];
        if (slot == Unused) {
            slot = std::uint32_t(out.at.size());
            const auto p = Value(r, *place, std::uint32_t(v)), n = Value(r, *normal, std::uint32_t(v));
            Vec3 at_rest{p[0], p[1], p[2]}, up{n[0], n[1], n[2]};
            // Skin 0: the whole shape hangs from one bone. Skin 1: a rigid vertex is stored in its bone's
            // space; a smooth one, as in skins 2 to 4, is already in the model's space at rest.
            const Affine* hold = skin == 0 ? &bones.bones[bone].world : nullptr;
            if (skin == 1) {
                const std::size_t m = std::size_t(Value(r, *matrix, std::uint32_t(v))[0]);
                if (m >= bones.indices.size())
                    r.ok = false;
                else if (m >= bones.smooth)
                    hold = &bones.bones[bones.indices[m]].world;
            }
            if (hold) {
                at_rest = hold->Move(at_rest);
                up = hold->Turn(up);
            }
            out.at.push_back(at_rest);
            out.normal.push_back(up);
            if (holds) {
                ModelMesh::Hold carried;
                carried.bone[0] = std::uint16_t(bone);
                if (skin > 0) {
                    const auto which = Four(r, *matrix, std::uint32_t(v));
                    auto part = skin > 1 ? Four(r, *share, std::uint32_t(v)) : std::array<float, 4>{1, 0, 0, 0};
                    float sum = 0;
                    for (std::size_t k = 0; k < 4; ++k) {
                        if (k >= skin || part[k] <= 0) {
                            part[k] = 0;
                            continue;
                        }
                        if (std::size_t(which[k]) >= bones.indices.size()) {
                            r.ok = false;
                            return out;
                        }
                        carried.bone[k] = std::uint16_t(bones.indices[std::size_t(which[k])]);
                        sum += part[k];
                    }
                    if (!(sum > 0)) {
                        r.ok = false;
                        return out;
                    }
                    for (std::size_t k = 0; k < 4; ++k)
                        carried.share[k] = part[k] / sum;
                }
                out.holds.push_back(carried);
            }
            for (std::size_t k = 0; k < 3; ++k)
                if (uv[k]) {
                    const auto t = Value(r, *uv[k], std::uint32_t(v));
                    out.uv[k].push_back({t[0], t[1]});
                }
        }
        out.index.push_back(slot);
    }
    return out;
}

// FRES header: the models at 0x28 (0x78 bytes each), their number at 0xDC; the skeletal animations at 0x58
// (0x50 bytes each), their number at 0xE2.
struct Head {
    std::uint64_t models = 0;
    std::uint32_t count = 0;
    std::uint64_t moves = 0;
    std::uint32_t move_count = 0;
};
Head ReadHead(Reader& r) {
    r.Magic(0, "FRES    ");
    if (r.U32(8) >> 16 != 0x000A || r.U16(12) != 0xFEFF || r.U32(0x1C) > r.b.size()) // version 10, size
        r.ok = false;
    return {r.U64(0x28), r.U16(0xDC), r.U64(0x58), r.U16(0xE2)};
}

} // namespace

Vec3 Affine::Turn(Vec3 v) const {
    return {m[0][0] * v.x + m[0][1] * v.y + m[0][2] * v.z, m[1][0] * v.x + m[1][1] * v.y + m[1][2] * v.z,
            m[2][0] * v.x + m[2][1] * v.y + m[2][2] * v.z};
}
Vec3 Affine::Move(Vec3 v) const {
    const Vec3 t = Turn(v);
    return {t.x + m[0][3], t.y + m[1][3], t.z + m[2][3]};
}
Affine operator*(const Affine& a, const Affine& b) {
    Affine out;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 4; ++c) {
            out.m[r][c] = c == 3 ? a.m[r][3] : 0;
            for (int k = 0; k < 3; ++k)
                out.m[r][c] += a.m[r][k] * b.m[k][c];
        }
    return out;
}
std::optional<Affine> Affine::Inverse() const {
    Affine out;
    float det = 0;
    for (int r = 0; r < 3; ++r)
        for (int c = 0; c < 3; ++c) {
            const int a = (c + 1) % 3, b = (c + 2) % 3, d = (r + 1) % 3, e = (r + 2) % 3;
            out.m[r][c] = m[a][d] * m[b][e] - m[a][e] * m[b][d];
            det += r == 0 ? m[c][0] * out.m[0][c] : 0;
        }
    if (!(std::abs(det) > 1e-12f))
        return std::nullopt;
    for (auto& row : out.m)
        for (int c = 0; c < 3; ++c)
            row[c] /= det;
    const Vec3 back = out.Turn({m[0][3], m[1][3], m[2][3]});
    out.m[0][3] = -back.x, out.m[1][3] = -back.y, out.m[2][3] = -back.z;
    return out;
}

Affine BonePlace::Matrix() const {
    Affine out;
    if (euler) { // Rz * Ry * Rx
        const float cx = std::cos(turn[0]), sx = std::sin(turn[0]), cy = std::cos(turn[1]), sy = std::sin(turn[1]),
                    cz = std::cos(turn[2]), sz = std::sin(turn[2]);
        out = {{{cz * cy, cz * sy * sx - sz * cx, cz * sy * cx + sz * sx, 0},
                {sz * cy, sz * sy * sx + cz * cx, sz * sy * cx - cz * sx, 0},
                {-sy, cy * sx, cy * cx, 0}}};
    } else {
        const float x = turn[0], y = turn[1], z = turn[2], w = turn[3];
        out = {{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w), 0},
                {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w), 0},
                {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y), 0}}};
    }
    for (std::size_t row = 0; row < 3; ++row) {
        for (std::size_t k = 0; k < 3; ++k)
            out.m[row][k] *= scale[k];
        out.m[row][3] = at[row];
    }
    return out;
}

std::string_view ModelMaterial::Texture(std::string_view sampler) const {
    for (const auto& [key, texture] : textures)
        if (key == sampler)
            return texture;
    return {};
}

std::vector<std::string> ModelNames(ByteView b) {
    Reader r{b};
    const Head head = ReadHead(r);
    std::vector<std::string> out;
    for (std::uint32_t i = 0; r.ok && i < head.count; ++i) {
        const std::uint64_t at = head.models + 0x78ull * i;
        if (r.Magic(at, "FMDL"))
            out.emplace_back(r.String(r.U64(at + 8)));
    }
    return r.ok ? out : std::vector<std::string>{};
}

std::optional<Model> ReadModel(ByteView b, std::string_view fmdl, int lod, bool bones) {
    Reader r{b};
    const Head head = ReadHead(r);
    for (std::uint32_t i = 0; r.ok && i < head.count; ++i) {
        const std::uint64_t at = head.models + 0x78ull * i;
        const auto name = r.Magic(at, "FMDL") ? r.String(r.U64(at + 8)) : std::string_view{};
        if (!r.ok || (!fmdl.empty() && name != fmdl))
            continue;
        Model out;
        out.name = name;
        const std::uint64_t shapes = r.U64(at + 0x28), materials = r.U64(at + 0x38);
        const std::uint32_t shape_count = r.U16(at + 0x6A), material_count = r.U16(at + 0x6C);
        // Vertices and indices are in one block, whose place is in the memory pool's description.
        const std::uint64_t buffers = r.U64(r.U64(0xB0) + 8);
        Skeleton skeleton = ReadSkeleton(r, r.U64(at + 0x18));
        if (shape_count > MaxParts || material_count > MaxParts)
            r.ok = false;
        std::vector<bool> left_out;
        for (std::uint32_t m = 0; r.ok && m < material_count; ++m) {
            bool pick_only = false;
            out.materials.push_back(ReadMaterial(r, materials + 0xB0ull * m, pick_only));
            const auto& label = out.materials.back().name;
            left_out.push_back(pick_only || label.find("GpuPick") != label.npos ||
                               label.find("GpuClick") != label.npos || label.find("Wave") != label.npos);
        }
        std::uint32_t vertices = 0, indices = 0;
        bool seen = false;
        for (std::uint32_t s = 0; r.ok && s < shape_count; ++s) {
            const std::uint64_t shape = shapes + 0x60ull * s;
            const std::uint32_t material = r.U16(shape + 0x52);
            if (material >= out.materials.size()) {
                r.ok = false;
                break;
            }
            if (left_out[material])
                continue;
            auto mesh = ReadShape(r, shape, buffers, skeleton, lod, bones, vertices, indices);
            mesh.material = material;
            for (const auto& p : mesh.at) {
                if (out.materials[material].shadow_only)
                    break;
                if (!seen)
                    out.low = out.high = p;
                seen = true;
                out.low = {std::min(out.low.x, p.x), std::min(out.low.y, p.y), std::min(out.low.z, p.z)};
                out.high = {std::max(out.high.x, p.x), std::max(out.high.y, p.y), std::max(out.high.z, p.z)};
            }
            out.meshes.push_back(std::move(mesh));
        }
        if (bones)
            out.bones = std::move(skeleton.bones);
        return r.ok ? std::optional{std::move(out)} : std::nullopt;
    }
    return std::nullopt;
}

float AnimationCurve::At(float frame) const {
    if (frame <= keys.front()[0])
        return keys.front()[1];
    if (!(frame < keys.back()[0]))
        return keys.back()[1];
    const auto next = std::upper_bound(keys.begin(), keys.end(), frame, [](float f, const auto& k) { return f < k[0]; });
    const auto &a = *(next - 1), &b = *next;
    const float d = b[0] - a[0], u = (frame - a[0]) / d;
    const float u2 = u * u, u3 = u2 * u;
    return (2 * u3 - 3 * u2 + 1) * a[1] + (u3 - 2 * u2 + u) * d * a[2] + (3 * u2 - 2 * u3) * b[1] + (u3 - u2) * d * b[2];
}

// FSKA: bones at +0x28, frames at +0x40, number of bones at +0x4C. A bone (0x38 bytes): its name, its curves,
// its base values, flags at +0x28 (8 scale, 0x10 turn, 0x20 move), number of curves at +0x2E.
std::optional<Animation> ReadAnimation(ByteView b, std::string_view name) {
    constexpr std::uint32_t MaxFrames = 1 << 14, MaxKeys = 1 << 18; // far above Walk (32) and Wait (96)
    Reader r{b};
    const Head head = ReadHead(r);
    for (std::uint32_t i = 0; r.ok && i < head.move_count; ++i) {
        const std::uint64_t at = head.moves + 0x50ull * i;
        if (!r.Magic(at, "FSKA") || r.String(r.U64(at + 8)) != name)
            continue;
        Animation out;
        const std::uint32_t frames = r.U32(at + 0x40), count = r.U16(at + 0x4C);
        const bool euler = (r.U32(at + 4) >> 12 & 7) == 1;
        const std::uint64_t bones = r.U64(at + 0x28);
        if (frames == 0 || frames > MaxFrames || count > MaxBones)
            r.ok = false;
        out.frames = int(std::min(frames, MaxFrames));
        std::uint32_t total = 0;
        for (std::uint32_t k = 0; r.ok && k < count; ++k) {
            const std::uint64_t from = bones + 0x38ull * k;
            AnimationBone bone;
            bone.name = r.String(r.U64(from));
            bone.base.euler = euler;
            bone.base.turn = {0, 0, 0, euler ? 0.f : 1.f};
            const std::uint64_t curves = r.U64(from + 8);
            std::uint64_t base = r.U64(from + 16);
            const std::uint32_t flags = r.U32(from + 0x28), n = r.U8(from + 0x2E);
            const auto take = [&](bool there, auto& to) {
                for (std::size_t v = 0; there && v < to.size(); ++v, base += 4)
                    to[v] = r.F32(base);
                return there;
            };
            bone.scale = take(flags & 8, bone.base.scale);
            bone.turn = take(flags & 0x10, bone.base.turn);
            bone.move = take(flags & 0x20, bone.base.at);
            for (std::uint32_t c = 0; r.ok && c < n; ++c) {
                const std::uint64_t q = curves + 0x30ull * c;
                const std::uint64_t times = r.U64(q), values = r.U64(q + 8);
                const std::uint32_t kind = r.U16(q + 16), keys = r.U16(q + 18), target = r.U32(q + 20);
                const std::uint32_t time_kind = kind & 3, key_kind = kind >> 2 & 3, way = kind >> 4 & 7;
                const float scale = r.F32(q + 0x24), offset = r.F32(q + 0x28);
                total += keys;
                if (time_kind > 2 || key_kind > 2 || way != 0 || keys == 0 || total > MaxKeys || target % 4 != 0 ||
                    target < 4 || target > 0x2C || (target > 0xC && target < 0x10) || (target > 0x18 && target < 0x20)) {
                    r.ok = false;
                    break;
                }
                AnimationCurve curve;
                curve.target = std::uint8_t(target < 0x10 ? target / 4 - 1 : target < 0x20 ? 3 + (target - 0x10) / 4 : 6 + (target - 0x20) / 4);
                (curve.target < 3 ? bone.scale : curve.target < 6 ? bone.move : bone.turn) = true;
                // Whole numbers start with the scale and the offset of the slopes.
                const float slope_scale = key_kind ? r.F32(values) : 1, slope_offset = key_kind ? r.F32(values + 4) : 0;
                const std::uint64_t first = values + (key_kind ? 8 : 0);
                for (std::uint32_t f = 0; r.ok && f < keys; ++f) {
                    const float frame = time_kind == 0   ? r.F32(times + 4ull * f)
                                        : time_kind == 1 ? float(std::int16_t(r.U16(times + 2ull * f))) / 32
                                                         : float(r.U8(times + f));
                    float value, slope;
                    if (key_kind == 0)
                        value = r.F32(first + 8ull * f), slope = r.F32(first + 8ull * f + 4);
                    else if (key_kind == 1)
                        value = float(r.U16(first + 4ull * f)), slope = float(r.U16(first + 4ull * f + 2));
                    else
                        value = float(r.U8(first + 2ull * f)), slope = float(r.U8(first + 2ull * f + 1));
                    if (!curve.keys.empty() && frame < curve.keys.back()[0]) // the same frame twice: its slope breaks
                        r.ok = false;
                    curve.keys.push_back({frame, offset + scale * value, slope_offset + slope_scale * slope});
                }
                bone.curves.push_back(std::move(curve));
            }
            out.bones.push_back(std::move(bone));
        }
        return r.ok ? std::optional{std::move(out)} : std::nullopt;
    }
    return std::nullopt;
}

} // namespace tlc
