// SPDX-License-Identifier: GPL-3.0-or-later
#include "game_files.h"

#include <algorithm>
#include <cmath>

namespace tlc {
namespace {

// Out of range reads give 0: the callers check sizes and magics, never offsets one by one.
std::uint64_t Get(ByteView b, std::uint64_t at, int n) {
    if (at > b.size() || b.size() - at < std::uint64_t(n))
        return 0;
    std::uint64_t v = 0;
    for (int i = 0; i < n; ++i)
        v |= std::uint64_t(b[std::size_t(at) + std::size_t(i)]) << (8 * i);
    return v;
}
std::uint32_t U16(ByteView b, std::uint64_t at) {
    return std::uint32_t(Get(b, at, 2));
}
std::uint32_t U32(ByteView b, std::uint64_t at) {
    return std::uint32_t(Get(b, at, 4));
}
ByteView Part(ByteView b, std::uint64_t at, std::uint64_t n) {
    if (at > b.size() || n > b.size() - at)
        return {};
    return b.subspan(std::size_t(at), std::size_t(n));
}
bool Magic(ByteView b, std::uint64_t at, std::string_view m) {
    const auto p = Part(b, at, m.size());
    return p.size() == m.size() &&
           std::equal(m.begin(), m.end(), p.begin(), [](char a, std::uint8_t c) { return std::uint8_t(a) == c; });
}

void AppendUtf8(std::string& out, std::uint32_t c) {
    if (c < 0x80) {
        out += char(c);
    } else if (c < 0x800) {
        out += char(0xC0 | (c >> 6));
        out += char(0x80 | (c & 63));
    } else if (c < 0x10000) {
        out += char(0xE0 | (c >> 12));
        out += char(0x80 | ((c >> 6) & 63));
        out += char(0x80 | (c & 63));
    } else {
        out += char(0xF0 | (c >> 18));
        out += char(0x80 | ((c >> 12) & 63));
        out += char(0x80 | ((c >> 6) & 63));
        out += char(0x80 | (c & 63));
    }
}

// Tegra block-linear layout: address of the 16-byte-wide cell holding byte column `x`, row `y`.
std::uint64_t BlockLinear(std::uint32_t x, std::uint32_t y, std::uint32_t row_gobs, std::uint32_t log) {
    const std::uint32_t high = 1u << log;
    return std::uint64_t(y / (8 * high)) * row_gobs * high * 512 + std::uint64_t(x / 64) * high * 512 +
           (y % (8 * high)) / 8 * 512 + (x % 64) / 32 * 256 + (y % 8) / 2 * 64 + (x % 32) / 16 * 32 +
           (y % 2) * 16 + x % 16;
}

void Bc4Cell(const std::uint8_t* cell, std::uint8_t out[16]) {
    const int a = cell[0], c = cell[1];
    int p[8]{a, c, 0, 0, 0, 0, 0, 255};
    if (a > c)
        for (int i = 1; i < 7; ++i)
            p[i + 1] = ((7 - i) * a + i * c) / 7;
    else
        for (int i = 1; i < 5; ++i)
            p[i + 1] = ((5 - i) * a + i * c) / 5;
    std::uint64_t bits = 0;
    for (int i = 0; i < 6; ++i)
        bits |= std::uint64_t(cell[2 + i]) << (8 * i);
    for (int i = 0; i < 16; ++i)
        out[i] = std::uint8_t(p[(bits >> (3 * i)) & 7]);
}

// BC1 as Eden decodes it (externals/bc_decoder/bc_decoder.cpp, BC_color): 565 widened by replicating the
// top bits, 2/3-1/3 mixes when c0 > c1, else a half mix and transparent black. RGBA, 16 texels.
// four: the colour half of a BC3 cell, which has no three-colour mode.
void Bc1Cell(const std::uint8_t* cell, std::uint8_t out[64], bool four = false) {
    const std::uint32_t c0 = cell[0] | cell[1] << 8, c1 = cell[2] | cell[3] << 8;
    four = four || c0 > c1;
    std::uint32_t c[4][4]{};
    for (int i = 0; i < 2; ++i) {
        const std::uint32_t v = i ? c1 : c0;
        c[i][0] = (v >> 8 & 0xF8) | v >> 13;
        c[i][1] = (v >> 3 & 0xFC) | (v >> 9 & 3);
        c[i][2] = (v << 3 & 0xF8) | (v >> 2 & 7);
        c[i][3] = 255;
    }
    for (int k = 0; k < 3; ++k) {
        if (four) {
            c[2][k] = (2 * c[0][k] + c[1][k]) / 3;
            c[3][k] = (2 * c[1][k] + c[0][k]) / 3;
        } else {
            c[2][k] = (c[0][k] + c[1][k]) / 2;
        }
    }
    c[2][3] = 255;
    c[3][3] = four ? 255 : 0;
    const std::uint32_t bits = cell[4] | cell[5] << 8 | cell[6] << 16 | std::uint32_t(cell[7]) << 24;
    for (int i = 0; i < 16; ++i)
        for (int k = 0; k < 4; ++k)
            out[4 * i + k] = std::uint8_t(c[bits >> (2 * i) & 3][k]);
}

// BC3: the alpha as a BC4 cell, then the colour as a BC1 cell that always has four colours.
void Bc3Cell(const std::uint8_t* cell, std::uint8_t out[64]) {
    std::uint8_t alpha[16];
    Bc4Cell(cell, alpha);
    Bc1Cell(cell + 8, out, true);
    for (int i = 0; i < 16; ++i)
        out[4 * i + 3] = alpha[i];
}

// BC7, written from the Khronos Data Format Specification 1.3, "BC7": the partitions of two and three
// subsets (one or two bits per texel, texel 0 lowest), their anchor texels, the weights and the modes.
constexpr std::uint16_t Bc7Two[64]{
    0xCCCC, 0x8888, 0xEEEE, 0xECC8, 0xC880, 0xFEEC, 0xFEC8, 0xEC80, 0xC800, 0xFFEC, 0xFE80, 0xE800,
    0xFFE8, 0xFF00, 0xFFF0, 0xF000, 0xF710, 0x008E, 0x7100, 0x08CE, 0x008C, 0x7310, 0x3100, 0x8CCE,
    0x088C, 0x3110, 0x6666, 0x366C, 0x17E8, 0x0FF0, 0x718E, 0x399C, 0xAAAA, 0xF0F0, 0x5A5A, 0x33CC,
    0x3C3C, 0x55AA, 0x9696, 0xA55A, 0x73CE, 0x13C8, 0x324C, 0x3BDC, 0x6996, 0xC33C, 0x9966, 0x0660,
    0x0272, 0x04E4, 0x4E40, 0x2720, 0xC936, 0x936C, 0x39C6, 0x639C, 0x9336, 0x9CC6, 0x817E, 0xE718,
    0xCCF0, 0x0FCC, 0x7744, 0xEE22};
constexpr std::uint32_t Bc7Three[64]{
    0xAA685050, 0x6A5A5040, 0x5A5A4200, 0x5450A0A8, 0xA5A50000, 0xA0A05050, 0x5555A0A0, 0x5A5A5050,
    0xAA550000, 0xAA555500, 0xAAAA5500, 0x90909090, 0x94949494, 0xA4A4A4A4, 0xA9A59450, 0x2A0A4250,
    0xA5945040, 0x0A425054, 0xA5A5A500, 0x55A0A0A0, 0xA8A85454, 0x6A6A4040, 0xA4A45000, 0x1A1A0500,
    0x0050A4A4, 0xAAA59090, 0x14696914, 0x69691400, 0xA08585A0, 0xAA821414, 0x50A4A450, 0x6A5A0200,
    0xA9A58000, 0x5090A0A8, 0xA8A09050, 0x24242424, 0x00AA5500, 0x24924924, 0x24499224, 0x50A50A50,
    0x500AA550, 0xAAAA4444, 0x66660000, 0xA5A0A5A0, 0x50A050A0, 0x69286928, 0x44AAAA44, 0x66666600,
    0xAA444444, 0x54A854A8, 0x95809580, 0x96969600, 0xA85454A8, 0x80959580, 0xAA141414, 0x96960000,
    0xAAAA1414, 0xA05050A0, 0xA0A5A5A0, 0x96000000, 0x40804080, 0xA9A8A9A8, 0xAAAAAA44, 0x2A4A5254};
constexpr std::uint8_t Bc7Anchor2[64]{
    15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 2, 8, 2, 2, 8,
    8, 15, 2, 8, 2, 2, 8, 8, 2, 2, 15, 15, 6, 8, 2, 8, 15, 15, 2, 8, 2, 2,
    2, 15, 15, 6, 6, 2, 6, 8, 15, 15, 2, 2, 15, 15, 15, 15, 15, 2, 2, 15};
constexpr std::uint8_t Bc7Anchor3a[64]{
    3, 3, 15, 15, 8, 3, 15, 15, 8, 8, 6, 6, 6, 5, 3, 3, 3, 3, 8, 15, 3, 3,
    6, 10, 5, 8, 8, 6, 8, 5, 15, 15, 8, 15, 3, 5, 6, 10, 8, 15, 15, 3, 15, 5,
    15, 15, 15, 15, 3, 15, 5, 5, 5, 8, 5, 10, 5, 10, 8, 13, 15, 12, 3, 3};
constexpr std::uint8_t Bc7Anchor3b[64]{
    15, 8, 8, 3, 15, 15, 3, 8, 15, 15, 15, 15, 15, 15, 15, 8, 15, 8, 15, 3, 15, 8,
    15, 8, 3, 15, 6, 10, 15, 15, 10, 8, 15, 3, 15, 10, 10, 8, 9, 10, 6, 15, 8, 15,
    3, 6, 6, 8, 15, 3, 15, 15, 15, 15, 15, 15, 15, 15, 15, 15, 3, 15, 15, 8};
constexpr std::uint8_t Bc7Weights[3][16]{{0, 21, 43, 64},
                                         {0, 9, 18, 27, 37, 46, 55, 64},
                                         {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64}};
struct Bc7Mode {
    int subsets, partition, rotation, selector, colour, alpha, end_p, subset_p, index, index2; // bits, but subsets
};
constexpr Bc7Mode Bc7Modes[8]{{3, 4, 0, 0, 4, 0, 1, 0, 3, 0}, {2, 6, 0, 0, 6, 0, 0, 1, 3, 0},
                              {3, 6, 0, 0, 5, 0, 0, 0, 2, 0}, {2, 6, 0, 0, 7, 0, 1, 0, 2, 0},
                              {1, 0, 2, 1, 5, 6, 0, 0, 2, 3}, {1, 0, 2, 0, 7, 8, 0, 0, 2, 2},
                              {1, 0, 0, 0, 7, 7, 1, 0, 4, 0}, {2, 6, 0, 0, 5, 5, 1, 0, 2, 0}};

void Bc7Cell(const std::uint8_t* cell, std::uint8_t out[64]) {
    int at = 0;
    const auto take = [&](int bits) {
        int v = 0;
        for (int i = 0; i < bits; ++i, ++at)
            v |= (cell[at >> 3] >> (at & 7) & 1) << i;
        return v;
    };
    int mode = 0;
    while (mode < 8 && !take(1))
        ++mode;
    std::fill_n(out, 64, std::uint8_t(0));
    if (mode == 8) // reserved: transparent black
        return;
    const auto& m = Bc7Modes[mode];
    const int partition = take(m.partition), rotation = take(m.rotation), selector = take(m.selector);
    const int ends = m.subsets * 2;
    int end[6][4];
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < ends; ++i)
            end[i][k] = take(m.colour);
    for (int i = 0; i < ends; ++i)
        end[i][3] = m.alpha ? take(m.alpha) : 255;
    int bits[4]{m.colour, m.colour, m.colour, m.alpha};
    if (m.end_p || m.subset_p) {
        int low[6];
        for (int i = 0; i < ends; ++i)
            low[i] = m.end_p || i % 2 == 0 ? take(1) : low[i - 1];
        for (int k = 0; k < 4; ++k) {
            if (!bits[k])
                continue;
            for (int i = 0; i < ends; ++i)
                end[i][k] = end[i][k] << 1 | low[i];
            ++bits[k];
        }
    }
    for (int k = 0; k < 4; ++k)
        for (int i = 0; bits[k] && i < ends; ++i) {
            const int v = end[i][k] << (8 - bits[k]);
            end[i][k] = v | v >> bits[k];
        }
    int subset[16], first[16], second[16]{};
    for (int i = 0; i < 16; ++i) {
        subset[i] = m.subsets == 1   ? 0
                    : m.subsets == 2 ? Bc7Two[partition] >> i & 1
                                     : int(Bc7Three[partition] >> (2 * i) & 3);
        const bool anchor = i == 0 || (m.subsets == 2 && i == Bc7Anchor2[partition]) ||
                            (m.subsets == 3 && (i == Bc7Anchor3a[partition] || i == Bc7Anchor3b[partition]));
        first[i] = take(m.index - anchor);
    }
    for (int i = 0; m.index2 && i < 16; ++i)
        second[i] = take(m.index2 - (i == 0));
    for (int i = 0; i < 16; ++i) {
        int colour = Bc7Weights[m.index - 2][first[i]], alpha = colour;
        if (m.index2) {
            alpha = Bc7Weights[m.index2 - 2][second[i]];
            if (selector)
                std::swap(colour, alpha);
        }
        const int *a = end[subset[i] * 2], *b = end[subset[i] * 2 + 1];
        std::uint8_t* p = out + 4 * i;
        for (int k = 0; k < 4; ++k) {
            const int w = k == 3 ? alpha : colour;
            p[k] = std::uint8_t(((64 - w) * a[k] + w * b[k] + 32) >> 6);
        }
        if (rotation)
            std::swap(p[3], p[rotation - 1]);
    }
}

// One texture of a BNTX. `pixels` starts at the level asked for and covers everything after it.
struct Brti {
    std::uint32_t format = 0, width = 0, height = 0, log = 0, tile = 0, selectors = 0;
    ByteView pixels;
    bool small = false; // not level 0: `log` is still the one of level 0
};
// An empty name takes the first texture. A damaged entry ends the search. max_side > 0: the smallest level
// whose longer side still has max_side texels, with its own size; level 0 when there is none.
std::optional<Brti> FindBrti(ByteView b, std::string_view name, int max_side) {
    if (!Magic(b, 0, "BNTX"))
        return std::nullopt;
    const std::uint32_t count = std::min<std::uint32_t>(U32(b, 0x24), 4096);
    const std::uint64_t list = Get(b, 0x28, 8);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint64_t info = Get(b, list + 8ull * i, 8);
        if (!Magic(b, info, "BRTI"))
            return std::nullopt;
        const std::uint64_t label = Get(b, info + 0x60, 8);
        if (!name.empty() && (U16(b, label) != name.size() || !Magic(b, label + 2, name)))
            continue;
        Brti t{U32(b, info + 0x1C), U32(b, info + 0x24), U32(b, info + 0x28), U32(b, info + 0x34),
               U16(b, info + 0x12),   U32(b, info + 0x58), {}};
        std::uint32_t level = 0;
        const std::uint32_t levels = std::min(U16(b, info + 0x16), 16u), longer = std::max(t.width, t.height);
        while (max_side > 0 && level + 1 < levels && longer >> (level + 1) >= std::uint32_t(max_side))
            ++level;
        // The levels follow each other from the first; the table holds the address of each.
        const std::uint64_t table = Get(b, info + 0x70, 8), start = Get(b, table, 8);
        const std::uint64_t from = level ? Get(b, table + 8ull * level, 8) : start, size = U32(b, info + 0x50);
        if (from < start || from - start > size)
            return std::nullopt;
        t.pixels = Part(b, from, size - (from - start));
        t.width = std::max(t.width >> level, 1u);
        t.height = std::max(t.height >> level, 1u);
        t.small = level > 0;
        return t;
    }
    return std::nullopt;
}

// Block size and bytes per block of a BNTX format type (format >> 8).
struct Cells {
    std::uint32_t width, height, bytes;
};
std::optional<Cells> CellsOf(std::uint32_t type) {
    // ASTC from 0x2D, in this order (acnh_tex.cpp GetFormat, GPL-3.0; the same 14 sizes as the host's
    // decode_astc in mod_module_services.cpp).
    static constexpr std::uint8_t Astc[14][2]{{4, 4},  {5, 4},  {5, 5},  {6, 5},   {6, 6},   {8, 5},   {8, 6},
                                              {8, 8},  {10, 5}, {10, 6}, {10, 8},  {10, 10}, {12, 10}, {12, 12}};
    if (type == 0x1A || type == 0x1D) // BC1, BC4
        return Cells{4, 4, 8};
    if (type == 0x1C || type == 0x1E || type == 0x20) // BC3, BC5, BC7
        return Cells{4, 4, 16};
    if (type >= 0x2D && type < 0x2D + 14)
        return Cells{Astc[type - 0x2D][0], Astc[type - 0x2D][1], 16};
    return std::nullopt;
}

// The first level of `pixels`, block-linear, as row-major cells.
std::optional<ByteVector> Unswizzle(ByteView pixels, std::uint32_t cols, std::uint32_t rows, std::uint32_t bytes,
                                    std::uint32_t log) {
    const std::uint32_t gobs = (cols * bytes + 63) / 64;
    ByteVector out(std::size_t(cols) * rows * bytes);
    for (std::uint32_t y = 0; y < rows; ++y) {
        for (std::uint32_t x = 0; x < cols; ++x) {
            const auto at = BlockLinear(x * bytes, y, gobs, log);
            if (at + bytes > pixels.size())
                return std::nullopt;
            std::copy_n(pixels.data() + at, bytes, out.data() + (std::size_t(y) * cols + x) * bytes);
        }
    }
    return out;
}

// The host decodes at most 2048 x 2048 (mod_module_services.cpp:196): larger images go in tiles cut on
// block boundaries.
bool DecodeAstc(const ByteVector& cells, std::uint32_t w, std::uint32_t h, Cells c, const AstcDecoder& astc,
                ByteVector& rgba) {
    if (!astc.decode)
        return false;
    constexpr std::uint32_t Side = 2048;
    const std::uint32_t cols = (w + c.width - 1) / c.width, step_x = Side / c.width * c.width,
                        step_y = Side / c.height * c.height;
    ByteVector in, out;
    for (std::uint32_t ty = 0; ty < h; ty += step_y) {
        for (std::uint32_t tx = 0; tx < w; tx += step_x) {
            const std::uint32_t tw = std::min(step_x, w - tx), th = std::min(step_y, h - ty);
            const std::uint32_t tc = (tw + c.width - 1) / c.width, tr = (th + c.height - 1) / c.height;
            in.resize(std::size_t(tc) * tr * 16);
            for (std::uint32_t r = 0; r < tr; ++r)
                std::copy_n(cells.data() + ((std::size_t(ty / c.height) + r) * cols + tx / c.width) * 16,
                            std::size_t(tc) * 16, in.data() + std::size_t(r) * tc * 16);
            out.assign(std::size_t(tw) * th * 4, 0);
            if (!astc.decode(astc.userdata, tw, th, c.width, c.height, in.data(), in.size(), out.data(), out.size()))
                return false;
            for (std::uint32_t y = 0; y < th; ++y)
                std::copy_n(out.data() + std::size_t(y) * tw * 4, std::size_t(tw) * 4,
                            rgba.data() + ((std::size_t(ty) + y) * w + tx) * 4);
        }
    }
    return true;
}

// Source texels covered by each destination texel, with their share of its area.
std::vector<std::vector<std::pair<int, float>>> BoxWeights(int from, int to) {
    std::vector<std::vector<std::pair<int, float>>> out(static_cast<std::size_t>(to));
    const double scale = double(from) / to;
    for (int i = 0; i < to; ++i) {
        const double a = i * scale, b = (i + 1) * scale;
        for (int j = int(a); j < from && j < b; ++j) {
            const double cover = std::min(b, j + 1.0) - std::max(a, double(j));
            if (cover > 1e-9)
                out[std::size_t(i)].push_back({j, float(cover / scale)});
        }
    }
    return out;
}

// sRGB transfer functions of IEC 61966-2-1.
float SrgbToLinear(float v) {
    return v <= 0.04045f ? v / 12.92f : std::pow((v + 0.055f) / 1.055f, 2.4f);
}
std::uint8_t Encode(float v, bool srgb) {
    v = std::clamp(v, 0.f, 1.f);
    if (srgb)
        v = v <= 0.0031308f ? v * 12.92f : 1.055f * std::pow(v, 1 / 2.4f) - 0.055f;
    return std::uint8_t(std::lround(v * 255));
}

} // namespace

ByteView SarcFile(ByteView b, std::string_view name) {
    if (!Magic(b, 0, "SARC") || U16(b, 6) != 0xFEFF)
        return {};
    const std::uint32_t data = U32(b, 12), head = U16(b, 4);
    if (!Magic(b, head, "SFAT"))
        return {};
    const std::uint32_t count = U16(b, head + 6), nodes = head + 12;
    const std::uint64_t names = std::uint64_t(nodes) + 16ull * count + 8;
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint64_t node = nodes + 16ull * i;
        const std::uint32_t attribute = U32(b, node + 4), from = U32(b, node + 8), to = U32(b, node + 12);
        const std::uint64_t at = names + (attribute & 0xFFFFFF) * 4ull;
        if (Magic(b, at, name) && Part(b, at + name.size(), 1).size() == 1 &&
            b[std::size_t(at) + name.size()] == 0 && to >= from) {
            return Part(b, std::uint64_t(data) + from, to - from);
        }
    }
    return {};
}

float Mask::At(float x, float y, bool second) const {
    const auto& v = second ? g : r;
    if (v.empty())
        return 0;
    x = std::clamp(x - 0.5f, 0.f, float(width - 1));
    y = std::clamp(y - 0.5f, 0.f, float(height - 1));
    const int x0 = int(x), y0 = int(y), x1 = std::min(x0 + 1, width - 1), y1 = std::min(y0 + 1, height - 1);
    const float fx = x - float(x0), fy = y - float(y0);
    const auto p = [&](int a, int b) { return float(v[std::size_t(b) * std::size_t(width) + std::size_t(a)]); };
    return ((p(x0, y0) * (1 - fx) + p(x1, y0) * fx) * (1 - fy) + (p(x0, y1) * (1 - fx) + p(x1, y1) * fx) * fy) /
           255.f;
}

std::optional<Mask> BntxMask(ByteView b, std::string_view name) {
    if (!Magic(b, 0, "BNTX"))
        return std::nullopt;
    const std::uint32_t count = std::min<std::uint32_t>(U32(b, 0x24), 4096);
    const std::uint64_t list = Get(b, 0x28, 8);
    for (std::uint32_t i = 0; i < count; ++i) {
        const std::uint64_t info = Get(b, list + 8ull * i, 8);
        if (!Magic(b, info, "BRTI"))
            return std::nullopt;
        const std::uint64_t label = Get(b, info + 0x60, 8);
        if (U16(b, label) != name.size() || !Magic(b, label + 2, name))
            continue;
        const std::uint32_t format = U32(b, info + 0x1C) >> 8, w = U32(b, info + 0x24), h = U32(b, info + 0x28);
        const std::uint32_t log = U32(b, info + 0x34);
        const std::uint32_t cell = format == 0x1D ? 8 : format == 0x1E ? 16 : 0; // BC4, BC5
        if ((cell == 0 && format != 0x02) || w == 0 || h == 0 || w > 4096 || h > 4096 || log > 5)
            return std::nullopt;
        const auto pixels = Part(b, Get(b, Get(b, info + 0x70, 8), 8), U32(b, info + 0x50));
        Mask out{int(w), int(h), ByteVector(std::size_t(w) * h), {}};
        for (std::uint32_t y = 0; format == 0x02 && y < h; ++y) // [DESSIN] R8, one byte a pixel: the icons of the tools
            for (std::uint32_t x = 0; x < w; ++x) {
                const auto at = BlockLinear(x, y, (w + 63) / 64, log);
                if (at >= pixels.size())
                    return std::nullopt;
                out.r[std::size_t(y) * w + x] = pixels[at];
            }
        if (cell == 0)
            return out;
        if (cell == 16)
            out.g.resize(out.r.size());
        const std::uint32_t cells = (w + 3) / 4, gobs = (cells * cell + 63) / 64;
        for (std::uint32_t y = 0; y < (h + 3) / 4; ++y) {
            for (std::uint32_t x = 0; x < cells; ++x) {
                const auto at = BlockLinear(x * cell, y, gobs, log);
                if (at + cell > pixels.size())
                    return std::nullopt;
                for (std::uint32_t c = 0; c < cell / 8; ++c) {
                    std::uint8_t v[16];
                    Bc4Cell(pixels.data() + at + c * 8, v);
                    auto& plane = c ? out.g : out.r;
                    for (std::uint32_t k = 0; k < 16; ++k) {
                        const std::uint32_t px = x * 4 + k % 4, py = y * 4 + k / 4;
                        if (px < w && py < h)
                            plane[std::size_t(py) * w + px] = v[k];
                    }
                }
            }
        }
        return out;
    }
    return std::nullopt;
}

std::optional<Rgba> BntxImage(ByteView b, std::string_view name, const AstcDecoder& astc, int max_side) {
    auto t = FindBrti(b, name, max_side);
    if (!t)
        return std::nullopt;
    const std::uint32_t type = t->format >> 8, kind = t->format & 0xFF, w = t->width, h = t->height;
    const auto c = CellsOf(type);
    // Type 1 UNORM, 6 sRGB (mod_nx_assets.cpp, format names); tile 0 is block-linear.
    if (!c || (kind != 1 && kind != 6) || t->tile != 0 || t->log > 5 || w == 0 || h == 0 || w > 4096 || h > 4096)
        return std::nullopt;
    const std::uint32_t cols = (w + c->width - 1) / c->width, rows = (h + c->height - 1) / c->height;
    // A smaller level has the smallest block height that holds it (the rule of yuzu and Eden,
    // texture_cache/util.cpp, AdjustMipBlockSize; the test compares real levels with each other).
    while (t->small && t->log > 0 && rows <= (8u << (t->log - 1)))
        --t->log;
    const auto cells = Unswizzle(t->pixels, cols, rows, c->bytes, t->log);
    if (!cells)
        return std::nullopt;
    Rgba out{int(w), int(h), kind == 6, ByteVector(std::size_t(w) * h * 4)};
    if (type >= 0x2D) {
        if (!DecodeAstc(*cells, w, h, *c, astc, out.pixels))
            return std::nullopt;
    } else {
        for (std::uint32_t y = 0; y < rows; ++y) {
            for (std::uint32_t x = 0; x < cols; ++x) {
                const std::uint8_t* cell = cells->data() + (std::size_t(y) * cols + x) * c->bytes;
                std::uint8_t v[64], r[16], g[16]{};
                if (type == 0x1A) {
                    Bc1Cell(cell, v);
                } else if (type == 0x1C) {
                    Bc3Cell(cell, v);
                } else if (type == 0x20) {
                    Bc7Cell(cell, v);
                } else { // what a GPU samples from BC4 and BC5: (R, 0, 0, 1) and (R, G, 0, 1)
                    Bc4Cell(cell, r);
                    if (type == 0x1E)
                        Bc4Cell(cell + 8, g);
                    for (int k = 0; k < 16; ++k) {
                        v[4 * k] = r[k];
                        v[4 * k + 1] = g[k];
                        v[4 * k + 2] = 0;
                        v[4 * k + 3] = 255;
                    }
                }
                for (std::uint32_t k = 0; k < 16; ++k) {
                    const std::uint32_t px = x * 4 + k % 4, py = y * 4 + k / 4;
                    if (px < w && py < h)
                        std::copy_n(v + 4 * k, 4, out.pixels.data() + (std::size_t(py) * w + px) * 4);
                }
            }
        }
    }
    // Channel selectors, one byte per output channel: 0 zero, 1 one, 2-5 R, G, B, A (mod_nx_assets.cpp).
    if (t->selectors != 0x05040302u) {
        std::uint8_t sel[4];
        for (int k = 0; k < 4; ++k) {
            sel[k] = std::uint8_t(t->selectors >> (8 * k));
            if (sel[k] > 5)
                return std::nullopt;
        }
        for (std::size_t p = 0; p < out.pixels.size(); p += 4) {
            const std::uint8_t s[6]{0, 255, out.pixels[p], out.pixels[p + 1], out.pixels[p + 2], out.pixels[p + 3]};
            for (int k = 0; k < 4; ++k)
                out.pixels[p + std::size_t(k)] = s[sel[k]];
        }
    }
    return out;
}

std::optional<Rgba> RawSurface(ByteView pixels, std::uint32_t w, std::uint32_t h, RawFormat format, std::uint32_t log) {
    const std::uint32_t cell = format == RawFormat::Rgba8 ? 1 : 4, bytes = format == RawFormat::Rgba8 ? 4 : format == RawFormat::Bc1 ? 8 : 16;
    if (w == 0 || h == 0 || w > 4096 || h > 4096 || log > 5)
        return std::nullopt;
    const std::uint32_t cols = (w + cell - 1) / cell, rows = (h + cell - 1) / cell;
    auto cells = Unswizzle(pixels, cols, rows, bytes, log);
    if (!cells)
        return std::nullopt;
    if (format == RawFormat::Rgba8)
        return Rgba{int(w), int(h), false, std::move(*cells)};
    Rgba out{int(w), int(h), false, ByteVector(std::size_t(w) * h * 4)};
    for (std::uint32_t i = 0; i < cols * rows; ++i) {
        std::uint8_t v[64];
        (format == RawFormat::Bc1 ? Bc1Cell(cells->data() + std::size_t(i) * 8, v) : Bc3Cell(cells->data() + std::size_t(i) * 16, v));
        for (std::uint32_t k = 0; k < 16; ++k) {
            const std::uint32_t x = i % cols * 4 + k % 4, y = i / cols * 4 + k / 4;
            if (x < w && y < h)
                std::copy_n(v + 4 * k, 4, out.pixels.data() + (std::size_t(y) * w + x) * 4);
        }
    }
    return out;
}

std::optional<Rgba> Downscale(const Rgba& image, int width, int height) {
    const int sw = image.width, sh = image.height;
    if (sw <= 0 || sh <= 0 || sw > 4096 || sh > 4096 || width <= 0 || height <= 0 || width > 4096 ||
        height > 4096 || image.pixels.size() != std::size_t(sw) * std::size_t(sh) * 4)
        return std::nullopt;
    float linear[256];
    for (int v = 0; v < 256; ++v)
        linear[v] = image.srgb ? SrgbToLinear(float(v) / 255) : float(v) / 255;
    const auto wx = BoxWeights(sw, width), wy = BoxWeights(sh, height);
    // Rows first, premultiplied by alpha, then columns.
    std::vector<float> rows(std::size_t(width) * std::size_t(sh) * 4);
    for (int y = 0; y < sh; ++y) {
        for (int x = 0; x < width; ++x) {
            float* acc = rows.data() + (std::size_t(y) * std::size_t(width) + std::size_t(x)) * 4;
            for (const auto& [j, share] : wx[std::size_t(x)]) {
                const std::uint8_t* p = image.pixels.data() + (std::size_t(y) * std::size_t(sw) + std::size_t(j)) * 4;
                const float a = float(p[3]) / 255 * share;
                for (int k = 0; k < 3; ++k)
                    acc[k] += linear[p[k]] * a;
                acc[3] += a;
            }
        }
    }
    Rgba out{width, height, image.srgb, ByteVector(std::size_t(width) * std::size_t(height) * 4)};
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            float acc[4]{};
            for (const auto& [j, share] : wy[std::size_t(y)]) {
                const float* p = rows.data() + (std::size_t(j) * std::size_t(width) + std::size_t(x)) * 4;
                for (int k = 0; k < 4; ++k)
                    acc[k] += p[k] * share;
            }
            std::uint8_t* q = out.pixels.data() + (std::size_t(y) * std::size_t(width) + std::size_t(x)) * 4;
            for (int k = 0; k < 3; ++k)
                q[k] = acc[3] > 0 ? Encode(acc[k] / acc[3], image.srgb) : 0;
            q[3] = Encode(acc[3], false);
        }
    }
    return out;
}

Messages MsbtTexts(ByteView b, bool readings) {
    Messages out;
    if (!Magic(b, 0, "MsgStdBn") || U16(b, 8) != 0xFEFF)
        return out;
    std::map<std::uint32_t, std::string> labels;
    ByteView texts;
    std::uint64_t at = 32;
    for (std::uint32_t s = 0, n = U16(b, 14); s < n; ++s) {
        const auto body = Part(b, at + 16, U32(b, at + 4));
        if (Magic(b, at, "LBL1")) {
            const std::uint32_t groups = std::min<std::uint32_t>(U32(body, 0), 65536);
            for (std::uint32_t g = 0; g < groups; ++g) {
                const std::uint32_t count = U32(body, 4 + 8ull * g);
                std::uint64_t p = U32(body, 8 + 8ull * g);
                for (std::uint32_t k = 0; k < count && p < body.size(); ++k) {
                    const std::uint32_t size = body[std::size_t(p)];
                    const auto text = Part(body, p + 1, size);
                    if (text.size() != size)
                        break;
                    labels[U32(body, p + 1 + size)] = std::string(text.begin(), text.end());
                    p += 5ull + size;
                }
            }
        } else if (Magic(b, at, "TXT2")) {
            texts = body;
        }
        at += 16 + ((std::uint64_t(body.size()) + 15) & ~15ull);
        if (body.empty())
            break;
    }
    const std::uint32_t count = U32(texts, 0);
    for (const auto& [index, label] : labels) {
        if (index >= count)
            continue;
        const std::uint64_t end = index + 1 < count ? U32(texts, 8 + 4ull * index) : texts.size();
        std::string text;
        for (std::uint64_t p = U32(texts, 4 + 4ull * index); p + 2 <= end && p + 2 <= texts.size(); p += 2) {
            std::uint32_t c = U16(texts, p);
            if (c == 0)
                break;
            if (c == 0x0E) { // group, type, parameter size, parameters
                const std::uint32_t group = U16(texts, p + 2), type = U16(texts, p + 4), size = U16(texts, p + 6);
                if (readings && group == 0 && type == 0 && size >= 4) { // bytes covered, bytes of kana, the kana
                    const std::uint32_t covered = U16(texts, p + 8), kana = std::min(U16(texts, p + 10) + 0u, size - 4);
                    for (std::uint32_t k = 0; k + 2 <= kana; k += 2)
                        AppendUtf8(text, U16(texts, p + 12 + k));
                    p += covered & ~1u;
                }
                p += 6ull + size;
                if (group != 201 && group != 6 && (group != 0 || type != 0)) // silent: game_files.h
                    text += '\x01';
            } else if (c == 0x0F) { // closing tag: group, type
                p += 4;
            } else {
                if (c >= 0xD800 && c < 0xDC00) {
                    c = 0x10000 + ((c - 0xD800) << 10) + ((U16(texts, p + 2) - 0xDC00) & 0x3FF);
                    p += 2;
                }
                AppendUtf8(text, c);
            }
        }
        out[label] = std::move(text);
    }
    return out;
}

std::optional<ByteVector> PlainFont(ByteView b) {
    if (b.size() < 12)
        return std::nullopt;
    const auto big = [&](std::size_t at) {
        return std::uint32_t(b[at]) << 24 | std::uint32_t(b[at + 1]) << 16 | std::uint32_t(b[at + 2]) << 8 | b[at + 3];
    };
    const std::uint32_t key = big(0) ^ 0x7F9A0218u, size = big(4) ^ key;
    if (size == 0 || size > b.size() - 8)
        return std::nullopt;
    ByteVector out(b.begin() + 8, b.begin() + 8 + std::ptrdiff_t(size));
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] ^= std::uint8_t(key >> (24 - 8 * (i & 3)));
    if (!Magic(out, 0, "OTTO") && !Magic(out, 0, std::string_view{"\0\1\0\0", 4}) && !Magic(out, 0, "true"))
        return std::nullopt;
    return out;
}

} // namespace tlc
