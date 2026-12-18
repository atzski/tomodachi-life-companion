// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. save_dir and romfs may be null.
// Textures: BNTX decoding (BC1, BC4, BC5, ASTC through Eden's decoder) and the icon reduction.
} // namespace: Eden's decoder is declared outside the tests' anonymous namespace
#include "video_core/textures/astc.h"
namespace {

// Eden's decoder behind the checks of the host's decode_astc (mod_module_services.cpp:180-205).
std::uint32_t EdenAstc(void* calls, std::uint32_t w, std::uint32_t h, std::uint32_t bw, std::uint32_t bh,
                       const std::uint8_t* in, std::size_t in_size, std::uint8_t* out, std::size_t out_size) {
    static constexpr std::uint32_t Sizes[14][2]{{4, 4}, {5, 4},  {5, 5},  {6, 5},  {6, 6},   {8, 5},   {8, 6},
                                                {8, 8}, {10, 5}, {10, 6}, {10, 8}, {10, 10}, {12, 10}, {12, 12}};
    if (calls)
        ++*static_cast<int*>(calls);
    if (!in || !out || !w || !h || w > 2048 || h > 2048 ||
        std::none_of(std::begin(Sizes), std::end(Sizes), [&](const auto& s) { return s[0] == bw && s[1] == bh; }))
        return 0;
    if (in_size != std::uint64_t((w + bw - 1) / bw) * ((h + bh - 1) / bh) * 16 || out_size != std::uint64_t(w) * h * 4)
        return 0;
    Tegra::Texture::ASTC::Decompress({in, in_size}, w, h, 1, bw, bh, {out, out_size});
    return 1;
}

// Block-linear writer, written from the bit-deposit form of the layout (acnh_tex.cpp Unswizzle2d),
// not from game_files.cpp, so the two check each other. row_bytes: bytes of one row of cells.
Bytes SwizzleCells(const Bytes& linear, std::uint32_t row_bytes, std::uint32_t rows, std::uint32_t log) {
    const auto pdep = [](std::uint32_t v, std::uint32_t mask) {
        std::uint32_t r = 0;
        for (std::uint32_t bit = 1; mask; bit += bit) {
            if (v & bit)
                r |= mask & (~mask + 1);
            mask &= mask - 1;
        }
        return r;
    };
    const std::uint32_t width = (row_bytes + 63) & ~63u, high = 8u << log, height = (rows + high - 1) / high * high;
    Bytes out(std::size_t(width) * height);
    for (std::uint32_t y = 0; y < rows; ++y) {
        const std::uint32_t gob_row = y >> 3;
        const std::uint32_t base =
            (gob_row >> log) * ((width >> 6) << (9 + log)) + ((gob_row & ((1u << log) - 1)) << 9);
        for (std::uint32_t x = 0; x < row_bytes; ++x)
            out[base + ((x >> 6) << (9 + log)) + (pdep(x, 0b100101111) | pdep(y, 0b011010000))] =
                linear[std::size_t(y) * row_bytes + x];
    }
    return out;
}

// A BNTX holding one texture. Offsets as read by game_files.cpp (BRTI at 0x50, name, pointer, pixels).
Bytes OneTexture(std::uint32_t format, std::uint32_t w, std::uint32_t h, std::uint32_t log, const Bytes& pixels,
                 const std::string& name = "T", std::uint32_t selectors = 0x05040302, std::uint16_t tile = 0) {
    Bytes b(0x110);
    const auto put = [&](std::size_t at, std::uint64_t v, int n) {
        for (int i = 0; i < n; ++i)
            b[at + std::size_t(i)] = std::uint8_t(v >> (8 * i));
    };
    std::copy_n("BNTX", 4, b.begin());
    put(0x24, 1, 4);
    put(0x28, 0x40, 8);
    put(0x40, 0x50, 8);
    std::copy_n("BRTI", 4, b.begin() + 0x50);
    put(0x50 + 0x12, tile, 2);
    put(0x50 + 0x1C, format, 4);
    put(0x50 + 0x24, w, 4);
    put(0x50 + 0x28, h, 4);
    put(0x50 + 0x34, log, 4);
    put(0x50 + 0x50, pixels.size(), 4);
    put(0x50 + 0x58, selectors, 4);
    put(0x50 + 0x60, 0xF0, 8);
    put(0x50 + 0x70, 0x100, 8);
    put(0xF0, name.size(), 2);
    std::copy(name.begin(), name.end(), b.begin() + 0xF2);
    put(0x100, 0x110, 8);
    b.insert(b.end(), pixels.begin(), pixels.end());
    return b;
}

// An ASTC "void-extent" block: one colour, 16 bits per channel; Eden keeps the high byte.
void SolidAstc(Bytes& out, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    const std::uint8_t head[8]{0xFC, 0xFD, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    out.insert(out.end(), std::begin(head), std::end(head));
    for (std::uint8_t v : {r, g, b, a}) {
        out.push_back(0x80);
        out.push_back(v);
    }
}

bool Pixel(const tlc::Rgba& im, int x, int y, std::uint8_t r, std::uint8_t g, std::uint8_t b, std::uint8_t a) {
    const auto* p = im.pixels.data() + (std::size_t(y) * std::size_t(im.width) + std::size_t(x)) * 4;
    return p[0] == r && p[1] == g && p[2] == b && p[3] == a;
}

void TestAstcSynthetic() {
    int calls = 0;
    const tlc::AstcDecoder eden{&EdenAstc, &calls};
    // 13 x 9 in 5 x 5 blocks (0x2F): 3 x 2 blocks, each its own colour, block height 2^1.
    Bytes cells;
    for (int by = 0; by < 2; ++by)
        for (int bx = 0; bx < 3; ++bx)
            SolidAstc(cells, std::uint8_t(40 * bx), std::uint8_t(100 * by), 7, std::uint8_t(255 - bx - by));
    const Bytes bntx = OneTexture(0x2F06, 13, 9, 1, SwizzleCells(cells, 3 * 16, 2, 1));
    const auto im = tlc::BntxImage(bntx, "T", eden);
    CHECK(im && im->width == 13 && im->height == 9 && im->srgb && im->pixels.size() == 13 * 9 * 4 && calls == 1);
    bool all = im.has_value();
    for (int y = 0; im && y < 9; ++y)
        for (int x = 0; x < 13; ++x)
            all = all && Pixel(*im, x, y, std::uint8_t(40 * (x / 5)), std::uint8_t(100 * (y / 5)), 7,
                               std::uint8_t(255 - x / 5 - y / 5));
    CHECK(all);
    CHECK(tlc::BntxImage(bntx, "", eden)); // first texture
    CHECK(!tlc::BntxImage(bntx, "U", eden));
    CHECK(!tlc::BntxImage(bntx, "T", {})); // no decoder: unavailable, not blank
    const auto unorm = tlc::BntxImage(OneTexture(0x2F01, 13, 9, 1, SwizzleCells(cells, 48, 2, 1)), "T", eden);
    CHECK(unorm && !unorm->srgb);
    CHECK(!tlc::BntxImage(OneTexture(0x2F02, 13, 9, 1, SwizzleCells(cells, 48, 2, 1)), "T", eden)); // SNORM
    CHECK(!tlc::BntxImage(OneTexture(0x2F06, 13, 9, 1, SwizzleCells(cells, 48, 2, 1), "T", 0x05040302, 1), "T",
                          eden)); // pitch-linear: not read
    Bytes cut = SwizzleCells(cells, 48, 2, 1);
    cut.resize(200);
    CHECK(!tlc::BntxImage(OneTexture(0x2F06, 13, 9, 1, cut), "T", eden));
    const auto refuse = [](void*, std::uint32_t, std::uint32_t, std::uint32_t, std::uint32_t, const std::uint8_t*,
                           std::size_t, std::uint8_t*, std::size_t) -> std::uint32_t { return 0; };
    CHECK(!tlc::BntxImage(bntx, "T", {refuse, nullptr}));

    // The 4 x 4 and 6 x 6 entries of the table (0x2D, 0x31) and the last one (0x3A, 12 x 12).
    for (const auto& [format, side] : {std::pair{0x2D01u, 4u}, std::pair{0x3101u, 6u}, std::pair{0x3A01u, 12u}}) {
        Bytes two;
        SolidAstc(two, 10, 20, 30, 40);
        SolidAstc(two, 50, 60, 70, 80);
        const auto t = tlc::BntxImage(OneTexture(format, 2 * side, side, 0, SwizzleCells(two, 32, 1, 0)), "", eden);
        CHECK(t && t->width == int(2 * side) && Pixel(*t, int(side) - 1, int(side) - 1, 10, 20, 30, 40) &&
              Pixel(*t, int(side), 0, 50, 60, 70, 80));
    }

    // Wider and taller than the host's 2048: decoded in tiles cut on block boundaries.
    for (const bool wide : {true, false}) {
        const std::uint32_t cols = wide ? 525 : 2, rows = wide ? 2 : 525; // 2100 px = 525 blocks of 4
        Bytes many;
        for (std::uint32_t y = 0; y < rows; ++y)
            for (std::uint32_t x = 0; x < cols; ++x) {
                const std::uint32_t i = wide ? x : y;
                SolidAstc(many, std::uint8_t(i), std::uint8_t(i >> 8), std::uint8_t(wide ? y : x), 255);
            }
        calls = 0;
        const auto big = tlc::BntxImage(
            OneTexture(0x2D01, cols * 4 - 1, rows * 4 - 2, 2, SwizzleCells(many, cols * 16, rows, 2)), "", eden);
        CHECK(big && calls == 2);
        bool same = big.has_value();
        for (int y = 0; big && y < big->height; ++y)
            for (int x = 0; x < big->width; ++x) {
                const int i = wide ? x / 4 : y / 4;
                same = same && Pixel(*big, x, y, std::uint8_t(i), std::uint8_t(i >> 8),
                                     std::uint8_t(wide ? y / 4 : x / 4), 255);
            }
        CHECK(same);
    }
}

void TestBcSynthetic() {
    // BC1, 6 x 5: four blocks. Block 0 has c0 > c1 (four colours), block 1 c0 < c1 (three and transparent).
    Bytes cells;
    const auto block = [&](std::uint16_t c0, std::uint16_t c1, std::uint32_t indices) {
        for (const std::uint32_t v : {std::uint32_t(c0), std::uint32_t(c1)}) {
            cells.push_back(std::uint8_t(v));
            cells.push_back(std::uint8_t(v >> 8));
        }
        for (int i = 0; i < 4; ++i)
            cells.push_back(std::uint8_t(indices >> (8 * i)));
    };
    block(0xF800, 0x001F, 0b11100100);  // red, blue; texels 0-3: indices 0, 1, 2, 3
    block(0x001F, 0xF800, 0b11100100);  // blue, red: three colours and transparent
    block(0x07E0, 0x07E0, 0);           // green
    block(0xFFFF, 0x0000, 0x55555555u); // all index 1: black
    const auto bc1 = tlc::BntxImage(OneTexture(0x1A06, 6, 5, 0, SwizzleCells(cells, 16, 2, 0)), "", {});
    CHECK(bc1 && bc1->width == 6 && bc1->height == 5 && bc1->srgb);
    CHECK(bc1 && Pixel(*bc1, 0, 0, 255, 0, 0, 255) && Pixel(*bc1, 1, 0, 0, 0, 255, 255) &&
          Pixel(*bc1, 2, 0, 170, 0, 85, 255) && Pixel(*bc1, 3, 0, 85, 0, 170, 255));
    CHECK(bc1 && Pixel(*bc1, 4, 0, 0, 0, 255, 255) && Pixel(*bc1, 5, 0, 255, 0, 0, 255) &&
          Pixel(*bc1, 0, 4, 0, 255, 0, 255) && Pixel(*bc1, 5, 4, 0, 0, 0, 255));
    const auto three = tlc::BntxImage(OneTexture(0x1A01, 8, 4, 0, SwizzleCells(cells, 16, 1, 0)), "", {});
    CHECK(three && Pixel(*three, 6, 0, 127, 0, 127, 255) && Pixel(*three, 7, 0, 0, 0, 0, 0) && !three->srgb);

    // BC4 and BC5: what a GPU samples, (R, 0, 0, 1) and (R, G, 0, 1); then the channel selectors.
    const Bytes bc4{200, 100, 0, 0, 0, 0, 0, 0}, bc5{200, 100, 0, 0, 0, 0, 0, 0, 30, 60, 0, 0, 0, 0, 0, 0};
    const auto r = tlc::BntxImage(OneTexture(0x1D01, 4, 4, 0, SwizzleCells(bc4, 8, 1, 0)), "", {});
    CHECK(r && Pixel(*r, 3, 3, 200, 0, 0, 255));
    const auto rg = tlc::BntxImage(OneTexture(0x1E01, 4, 4, 0, SwizzleCells(bc5, 16, 1, 0)), "", {});
    CHECK(rg && Pixel(*rg, 0, 0, 200, 30, 0, 255));
    const auto mask = tlc::BntxImage(OneTexture(0x1D01, 4, 4, 0, SwizzleCells(bc4, 8, 1, 0), "T", 0x02010101), "", {});
    CHECK(mask && Pixel(*mask, 1, 2, 255, 255, 255, 200)); // "111R": white, alpha from red
    CHECK(!tlc::BntxImage(OneTexture(0x1D01, 4, 4, 0, SwizzleCells(bc4, 8, 1, 0), "T", 0x02010107), "", {}));
    CHECK(!tlc::BntxImage(OneTexture(0x1F01, 4, 4, 0, SwizzleCells(bc5, 16, 1, 0)), "", {})); // BC6: not read
    CHECK(!tlc::BntxImage(Bytes(64), "", {}));

    // BC3: alpha as BC4, then a colour that has four shades whatever the order of its ends.
    const Bytes bc3{200, 100, 1, 0, 0, 0, 0, 0, 0x1F, 0x00, 0x00, 0xF8, 0b11100100, 0, 0, 0};
    const auto glass = tlc::BntxImage(OneTexture(0x1C06, 4, 4, 0, SwizzleCells(bc3, 16, 1, 0)), "", {});
    CHECK(glass && glass->srgb && Pixel(*glass, 0, 0, 0, 0, 255, 100) && Pixel(*glass, 1, 0, 255, 0, 0, 200) &&
          Pixel(*glass, 2, 0, 85, 0, 170, 200) && Pixel(*glass, 3, 0, 170, 0, 85, 200));
}

// One block per mode, made of random bits; the texels are those of another decoder (Pillow 13, BC7 in a
// DDS file), which also agreed on 2048 random blocks per mode.
void TestBc7() {
    struct Case {
        std::uint8_t cell[16];
        std::uint32_t texel[16]; // RRGGBBAA
    };
    static constexpr Case Cases[8]{
    {{0xB9, 0x7F, 0x69, 0xF7, 0x5E, 0xDF, 0x35, 0xC7, 0x1F, 0xDA, 0xD3, 0x70, 0x66, 0xEA, 0xE9, 0x1D},
     {0xE29A7AFF, 0x5AF3FDFF, 0xBDADEFFF, 0xB6AFB9FF,
      0xDC8787FF, 0x8CD0F6FF, 0x9DC4F4FF, 0xBCE525FF,
      0xF3D853FF, 0x5AF3FDFF, 0x8CD0F6FF, 0xBBDA42FF,
      0xFFFF39FF, 0x6AE8FBFF, 0x8CD0F6FF, 0xBDEF08FF}},
    {{0x16, 0xF6, 0xEA, 0x01, 0x45, 0x6B, 0x34, 0x17, 0x70, 0xB8, 0x35, 0xE9, 0x42, 0xF5, 0x49, 0xF1},
     {0xD52D51FF, 0xC85A37FF, 0x562048FF, 0x562048FF,
      0xAFB702FF, 0x562048FF, 0x78181CFF, 0x222C8DFF,
      0xCF4344FF, 0x0034B9FF, 0x45245EFF, 0x562048FF,
      0x562048FF, 0x671C32FF, 0x1130A3FF, 0x45245EFF}},
    {{0xD4, 0xEE, 0x73, 0xF0, 0xBD, 0xB5, 0x97, 0xCE, 0xD9, 0xDD, 0x0C, 0x95, 0xD4, 0xEB, 0xF0, 0x08},
     {0xBD5A73FF, 0x7983B6FF, 0x84D684FF, 0x7BDEBDFF,
      0x7EAD9CFF, 0x7BCE7EFF, 0x7BCE68FF, 0x7983B6FF,
      0x735ACEFF, 0x7BCE52FF, 0x7BCE94FF, 0x84D684FF,
      0xBD5A73FF, 0x7EAD9CFF, 0x735ACEFF, 0xBD5A73FF}},
    {{0x98, 0x95, 0xEB, 0xAB, 0x5C, 0x2D, 0x6E, 0xB1, 0xC6, 0xF9, 0x7C, 0x15, 0xED, 0x2F, 0x32, 0x19},
     {0xD591E9FF, 0xD591E9FF, 0xEAE2F8FF, 0xEAE2F8FF,
      0x72AC54FF, 0xD591E9FF, 0xD591E9FF, 0xCA6AE2FF,
      0x6057C3FF, 0xCA6AE2FF, 0xEAE2F8FF, 0xCA6AE2FF,
      0x6057C3FF, 0x69828AFF, 0xD591E9FF, 0xCA6AE2FF}},
    {{0x30, 0x18, 0x38, 0xC4, 0x28, 0x66, 0xC9, 0x5A, 0xC9, 0x90, 0x9F, 0x3C, 0x22, 0x2A, 0x76, 0x04},
     {0x5E7363C6, 0x5E637985, 0x5F528F41, 0x5A637985,
      0x5E637985, 0x5C42A500, 0x61528F41, 0x60528F41,
      0x5F7363C6, 0x5B637985, 0x61528F41, 0x5E637985,
      0x597363C6, 0x61528F41, 0x607363C6, 0x6142A500}},
    {{0x60, 0x6D, 0xE3, 0x07, 0xA7, 0x99, 0x97, 0xFC, 0x48, 0x02, 0xED, 0xC9, 0x30, 0x1E, 0x0E, 0x04},
     {0x253E34DB, 0x254E6FC1, 0x3F60ACA7, 0x253E34DB,
      0x364E6FC1, 0x3F3E34DB, 0x2E3E34DB, 0x2560ACA7,
      0x3660ACA7, 0x3F4E6FC1, 0x2570E78D, 0x2570E78D,
      0x253E34DB, 0x2E4E6FC1, 0x2560ACA7, 0x254E6FC1}},
    {{0x40, 0x49, 0x99, 0x58, 0x0A, 0x0A, 0xF8, 0xA5, 0xFB, 0x5F, 0x8F, 0x9F, 0x4D, 0x8A, 0xF7, 0x7B},
     {0x5B755AC0, 0xCB4B054B, 0xCB4B054B, 0x5B755AC0,
      0xCB4B054B, 0x7D68409D, 0xCB4B054B, 0x88643892,
      0xB4541763, 0x517962CB, 0x955F2E84, 0x7D68409D,
      0x736C48A7, 0xCB4B054B, 0x9F5B2679, 0x736C48A7}},
    {{0x80, 0x18, 0xA6, 0x9D, 0x75, 0x14, 0xAB, 0x76, 0x5F, 0xAD, 0x07, 0x26, 0x41, 0x99, 0x5E, 0x17},
     {0xC3EBD359, 0xC3EBD359, 0xEF8EFF04, 0xC097C635,
      0xB8B3B364, 0xAD79916F, 0xB8B3B364, 0x90A18A69,
      0xAD79916F, 0xA2417179, 0xB8B3B364, 0xC097C635,
      0xA2417179, 0xB8B3B364, 0xB8B3B364, 0xC3EBD359}},
    };
    for (const auto& c : Cases) {
        const Bytes cell(std::begin(c.cell), std::end(c.cell));
        const auto im = tlc::BntxImage(OneTexture(0x2001, 4, 4, 0, SwizzleCells(cell, 16, 1, 0)), "", {});
        CHECK(im && im->pixels.size() == 64);
        bool same = im.has_value();
        for (std::size_t i = 0; im && i < 16; ++i)
            same = same && Pixel(*im, int(i % 4), int(i / 4), std::uint8_t(c.texel[i] >> 24),
                                 std::uint8_t(c.texel[i] >> 16), std::uint8_t(c.texel[i] >> 8), std::uint8_t(c.texel[i]));
        CHECK(same);
    }
    // No mode bit at all: reserved, transparent black.
    const auto none = tlc::BntxImage(OneTexture(0x2001, 4, 4, 0, SwizzleCells(Bytes(16), 16, 1, 0)), "", {});
    CHECK(none && Pixel(*none, 2, 2, 0, 0, 0, 0));
}

// Four levels of a BC4 texture of 64 x 32, each one flat value, and a block height of 2^2 at level 0.
void TestLevels() {
    const auto level = [](std::uint32_t w, std::uint32_t h, std::uint8_t v, std::uint32_t log) {
        Bytes cells;
        for (std::uint32_t i = 0; i < w * h / 16; ++i)
            cells.insert(cells.end(), {std::uint8_t(i % 2 ? v + 1 : v), v, 0, 0, 0, 0, 0, 0}); // odd blocks differ
        return SwizzleCells(cells, w / 4 * 8, h / 4, log);
    };
    Bytes all;
    std::vector<std::uint64_t> starts;
    for (const auto& part : {level(64, 32, 10, 0), level(32, 16, 20, 0), level(16, 8, 30, 0), level(8, 4, 40, 0)}) {
        starts.push_back(all.size());
        all.insert(all.end(), part.begin(), part.end());
    }
    // 8 rows of blocks fill one GOB: the writer's height 0 is also what 2 lowers to on the small levels,
    // and level 0 is written with its own height.
    const Bytes tall = level(64, 32, 10, 2);
    all.erase(all.begin(), all.begin() + std::ptrdiff_t(starts[1]));
    all.insert(all.begin(), tall.begin(), tall.end());
    for (std::size_t i = 1; i < 4; ++i)
        starts[i] += tall.size() - 512 * 2;
    auto bntx = OneTexture(0x1D01, 64, 32, 2, {});
    const std::size_t table = bntx.size(), pixels = table + 32;
    const auto put = [&](std::size_t at, std::uint64_t v, int n) {
        for (int i = 0; i < n; ++i)
            bntx[at + std::size_t(i)] = std::uint8_t(v >> (8 * i));
    };
    bntx.resize(pixels);
    put(0x50 + 0x16, 4, 2);
    put(0x50 + 0x50, all.size(), 4);
    put(0x50 + 0x70, table, 8);
    for (std::size_t i = 0; i < 4; ++i)
        put(table + 8 * i, pixels + starts[i], 8);
    bntx.insert(bntx.end(), all.begin(), all.end());
    struct Case {
        int side, width, height, value;
    };
    for (const auto& c : {Case{0, 64, 32, 10}, Case{100, 64, 32, 10}, Case{64, 64, 32, 10}, Case{33, 64, 32, 10},
                          Case{32, 32, 16, 20}, Case{17, 32, 16, 20}, Case{16, 16, 8, 30}, Case{8, 8, 4, 40},
                          Case{1, 8, 4, 40}}) {
        const auto im = tlc::BntxImage(bntx, "", {}, c.side);
        CHECK(im && im->width == c.width && im->height == c.height);
        CHECK(im && Pixel(*im, 0, 0, std::uint8_t(c.value), 0, 0, 255) &&
              Pixel(*im, c.width - 1, c.height - 1, std::uint8_t(c.value + 1), 0, 0, 255));
    }
    auto wrong = bntx; // a level before the first one
    for (int i = 0; i < 8; ++i)
        wrong[table + 8 + std::size_t(i)] = 0;
    CHECK(tlc::BntxImage(wrong, "", {}) && !tlc::BntxImage(wrong, "", {}, 32));
    bntx.resize(bntx.size() - 300); // the last level is cut short
    CHECK(!tlc::BntxImage(bntx, "", {}, 8));
}

void TestDownscale() {
    const auto make = [](int w, int h, bool srgb, std::initializer_list<std::uint8_t> px) {
        tlc::Rgba im{w, h, srgb, Bytes(px)};
        return im;
    };
    // Linear light: black and white average to 50 % of the light, 188 in sRGB, 128 in linear bytes.
    const auto grey = tlc::Downscale(make(2, 1, true, {0, 0, 0, 255, 255, 255, 255, 255}), 1, 1);
    const auto half = tlc::Downscale(make(2, 1, false, {0, 0, 0, 255, 255, 255, 255, 255}), 1, 1);
    CHECK(grey && Pixel(*grey, 0, 0, 188, 188, 188, 255) && half && Pixel(*half, 0, 0, 128, 128, 128, 255));
    // Alpha weighting: a transparent texel lends no colour.
    const auto edge = tlc::Downscale(make(2, 1, true, {255, 0, 0, 255, 0, 255, 0, 0}), 1, 1);
    const auto none = tlc::Downscale(make(2, 1, true, {9, 9, 9, 0, 0, 255, 0, 0}), 1, 1);
    CHECK(edge && Pixel(*edge, 0, 0, 255, 0, 0, 128) && none && Pixel(*none, 0, 0, 0, 0, 0, 0));
    // Partial coverage: 3 -> 2 takes 1 and 1/2 texel each.
    const auto third = tlc::Downscale(make(3, 1, false, {0, 0, 0, 255, 90, 90, 90, 255, 255, 255, 255, 255}), 2, 1);
    CHECK(third && Pixel(*third, 0, 0, 30, 30, 30, 255) && Pixel(*third, 1, 0, 200, 200, 200, 255));
    // A flat colour stays itself at icon sizes.
    tlc::Rgba flat{300, 300, true, {}};
    for (int i = 0; i < 300 * 300; ++i)
        flat.pixels.insert(flat.pixels.end(), {157, 182, 59, 255});
    for (const int side : {64, 96, 128, 160}) {
        const auto small = tlc::Downscale(flat, side, side);
        CHECK(small && small->width == side && small->height == side && small->srgb &&
              Pixel(*small, side - 1, side / 2, 157, 182, 59, 255));
    }
    CHECK(!tlc::Downscale(flat, 0, 10) && !tlc::Downscale(make(2, 1, true, {1, 2, 3}), 1, 1));
}

// Prints sizes and alpha counts only. Real icons of the player's game: a floor, a dish, an outfit,
// a BC1 picture and an ASTC picture wider than the host's 2048.
void TestRealTextures(const std::filesystem::path& romfs) {
    const tlc::AstcDecoder eden{&EdenAstc, nullptr};
    struct Case {
        const char* file;
        int width, height;
        bool cut_out; // an object on a transparent ground (seen in images decoded by this test)
    };
    for (const auto& c : {Case{"Icon/Floor_Grass.bntx.zs", 300, 300, true},
                          Case{"Icon/Food000.bntx.zs", 384, 384, true},
                          Case{"Icon/Coordinate0018_00.bntx.zs", 300, 300, true},
                          Case{"Icon/Travel_Alhambra.bntx.zs", 1920, 1080, false},     // BC1
                          Case{"Icon/MiiNews_Wrestling.bntx.zs", 3107, 1748, false}}) { // ASTC 6 x 6, > 2048
        const auto raw = tlc::ZstdDecode(Slurp(romfs / c.file), 64 << 20);
        CHECK(raw.has_value());
        if (!raw)
            continue;
        const auto im = tlc::BntxImage(*raw, "", eden);
        CHECK(im && im->width == c.width && im->height == c.height && im->srgb);
        if (!im)
            continue;
        std::size_t clear = 0, solid = 0;
        for (std::size_t p = 3; p < im->pixels.size(); p += 4) {
            clear += im->pixels[p] == 0;
            solid += im->pixels[p] == 255;
        }
        std::printf("texture %dx%d: %zu clear, %zu opaque of %d\n", im->width, im->height, clear, solid,
                    im->width * im->height);
        const auto alpha = [](const tlc::Rgba& i, int x, int y) {
            return i.pixels[(std::size_t(y) * std::size_t(i.width) + std::size_t(x)) * 4 + 3];
        };
        if (c.cut_out)
            CHECK(clear > 0 && solid > 0 && alpha(*im, 0, 0) == 0 && alpha(*im, c.width / 2, c.height / 2) == 255);
        else
            CHECK(solid == im->pixels.size() / 4);
        const auto icon = tlc::Downscale(*im, 96, 96 * c.height / c.width);
        CHECK(icon && icon->width == 96 && icon->height == 96 * c.height / c.width && icon->srgb);
        if (icon && c.cut_out)
            CHECK(alpha(*icon, 0, 0) == 0 && alpha(*icon, 48, 48) == 255);
        else if (icon)
            CHECK(alpha(*icon, 0, 0) == 255 && alpha(*icon, 95, icon->height - 1) == 255);
    }
}

// Textures of models: each level asked for is the picture of the level above, reduced.
void TestRealLevels(const std::filesystem::path& romfs) {
    const tlc::AstcDecoder eden{&EdenAstc, nullptr};
    for (const char* name : {"OneRoom_CharacterColor_Mct", "OneRoom_CharacterColor_Cgr", "Tower_Glass_Trs",
                             "TreePalm_Leaf_Alb", "Tower_Plant_Msk"}) {
        std::error_code error;
        const auto file = romfs / "Tex" / (std::string(name) + ".bntx.zs");
        if (!std::filesystem::is_regular_file(file, error)) {
            std::puts("level test: a texture is missing");
            continue;
        }
        const auto raw = tlc::ZstdDecode(Slurp(file), 64 << 20);
        const auto large = raw ? tlc::BntxImage(*raw, "", eden, 128) : std::nullopt,
                   small = raw ? tlc::BntxImage(*raw, "", eden, 64) : std::nullopt;
        CHECK(large && small);
        const auto same = large && small ? tlc::Downscale(*large, small->width, small->height) : std::nullopt;
        double apart = 0;
        for (std::size_t i = 0; same && i < small->pixels.size(); ++i)
            apart += std::abs(int(same->pixels[i]) - int(small->pixels[i]));
        if (same)
            apart /= double(small->pixels.size());
        std::printf("level of a %s: %d and %d wide, %.1f apart\n", small && small->srgb ? "colour" : "mask",
                    large ? large->width : 0, small ? small->width : 0, apart);
        CHECK(same && apart < 12);
    }
}

void TestTextures(const char* save_dir, const char* romfs) {
    (void)save_dir;
    TestAstcSynthetic();
    TestBcSynthetic();
    TestBc7();
    TestLevels();
    TestDownscale();
    if (romfs) {
        TestRealTextures(romfs);
        TestRealLevels(romfs);
    }
}
