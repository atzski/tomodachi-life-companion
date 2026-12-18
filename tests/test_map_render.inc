// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace, after test_island_map.inc (MadeIcon,
// PixelAt, Near). The ground of the map: edge masks on the shifted grid, the picture's size, sea and
// land without textures. No asset of the game: masks and floors are made here.

// A mask of `size` texels, white where `in(x, y)` holds, x and y in [0, 1).
template <class F>
tlc::Mask MadeMask(int size, F in) {
    tlc::Mask m{size, size, tlc::ByteVector(std::size_t(size) * std::size_t(size)), {}};
    for (int y = 0; y < size; ++y)
        for (int x = 0; x < size; ++x)
            m.r[std::size_t(y) * std::size_t(size) + std::size_t(x)] =
                in((float(x) + 0.5f) / float(size), (float(y) + 0.5f) / float(size)) ? 255 : 0;
    return m;
}

void TestEdgePatterns() {
    // The game's three shapes, reduced to their outline: Corner = top-left quarter, Line = left half,
    // LShape = all but the bottom-right quarter.
    tlc::EdgeMasks masks;
    masks.corner = MadeMask(16, [](float x, float y) { return x < 0.5f && y < 0.5f; });
    masks.line = MadeMask(16, [](float x, float) { return x < 0.5f; });
    masks.lshape = MadeMask(16, [](float x, float y) { return x < 0.5f || y < 0.5f; });
    const tlc::EdgeMasks none;
    // Each of the 16 patterns covers exactly the quarters of its cells: top-left 1, top-right 2,
    // bottom-left 4, bottom-right 8; empty and full included, and the same without masks.
    const float qx[4]{0.25f, 0.75f, 0.25f, 0.75f}, qy[4]{0.25f, 0.25f, 0.75f, 0.75f};
    bool all = true;
    for (int bits = 0; bits < 16; ++bits) {
        for (int q = 0; q < 4; ++q) {
            const float want = float((bits >> q) & 1);
            all = all && std::fabs(tlc::EdgeCover(masks, bits, qx[q], qy[q]) - want) < 1e-4f;
            all = all && tlc::EdgeCover(none, bits, qx[q], qy[q]) == want;
        }
    }
    CHECK(all);
    // Mirrors: a pattern and its mirror read the same mask at mirrored points.
    const auto blob = MadeMask(32, [](float x, float y) { return x * x + 0.5f * y < 0.3f; }); // not symmetric
    tlc::EdgeMasks odd{blob, blob, blob};
    bool mirrored = true;
    for (float y = 0.05f; y < 1; y += 0.1f) {
        for (float x = 0.05f; x < 1; x += 0.1f) {
            const auto c = [&](int b, float u, float v) { return tlc::EdgeCover(odd, b, u, v); };
            mirrored = mirrored && std::fabs(c(1, x, y) - c(2, 1 - x, y)) < 1e-4f &&
                       std::fabs(c(1, x, y) - c(4, x, 1 - y)) < 1e-4f && std::fabs(c(1, x, y) - c(8, 1 - x, 1 - y)) < 1e-4f;
            mirrored = mirrored && std::fabs(c(5, x, y) - c(10, 1 - x, y)) < 1e-4f &&
                       std::fabs(c(5, x, y) - c(3, y, x)) < 1e-4f && std::fabs(c(5, x, y) - c(12, y, 1 - x)) < 1e-4f;
            mirrored = mirrored && std::fabs(c(7, x, y) - c(11, 1 - x, y)) < 1e-4f &&
                       std::fabs(c(7, x, y) - c(13, x, 1 - y)) < 1e-4f && std::fabs(c(7, x, y) - c(14, 1 - x, 1 - y)) < 1e-4f;
            mirrored = mirrored && c(9, x, y) == std::max(c(1, x, y), c(8, x, y)) &&
                       c(6, x, y) == std::max(c(2, x, y), c(4, x, y)) && c(0, x, y) == 0 && c(15, x, y) == 1;
        }
    }
    CHECK(mirrored);
}

void TestSeaAndLand() {
    using tlc::Murmur3;
    static_assert(tlc::MapPictureWidth == 2400 && tlc::MapPictureHeight == 1600); // 20 px per cell
    const tlc::AstcDecoder eden{&EdenAstc, nullptr};
    auto files = FakeGame();
    files["Icon/Floor_Grassy.bntx.zs"] = MadeIcon([](int, int by) -> std::array<std::uint8_t, 4> {
        return by < 12 ? std::array<std::uint8_t, 4>{0, 0, 0, 0} : std::array<std::uint8_t, 4>{200, 100, 50, 255};
    });
    const auto read = ReaderOf(files);
    const auto catalog = tlc::Catalog::Load(read, "EUen");
    CHECK(catalog.has_value());
    if (!catalog)
        return;
    // Land on the left half, open water on the right; a bay of water in the land.
    tlc::Island island;
    island.floor = std::vector<std::uint32_t>(std::size_t(tlc::MapWidth) * tlc::MapHeight);
    for (std::uint32_t x = 0; x < tlc::MapWidth; ++x)
        for (std::uint32_t y = 0; y < tlc::MapHeight; ++y)
            (*island.floor)[x * tlc::MapHeight + y] =
                Murmur3(x < 60 && !(x >= 20 && x < 24 && y >= 20 && y < 24) ? "Grassy" : "Water");
    const auto map = tlc::MapArt::Load(read, *catalog, eden, island);
    CHECK(map && !map->HasGaps(island) && map->Stats().textures == 0); // no texture: the icon's colour
    if (!map)
        return;
    tlc::MapView view; // the whole island, 4 px per cell
    view.cell_px = 4, view.width = 480, view.height = 320;
    const auto pic = map->Draw(island, {}, view);
    CHECK(pic.width == 480 && pic.height == 320);
    const auto sea = [&](int x, int y) { // between the shallow and the deep colours of the capture
        const auto c = PixelAt(pic, x, y);
        return c[2] > c[0] && c[2] >= 0x9F && c[0] >= 0x3C && c[0] <= 0x81;
    };
    // No land cell gets the colour of the sea, no water cell the colour of the land.
    bool land_ok = true, water_ok = true;
    for (int y = 0; y < 80; ++y) {
        for (int x = 0; x < 120; ++x) {
            const bool land = x < 60 && !(x >= 20 && x < 24 && y >= 20 && y < 24);
            const int px = x * 4 + 2, py = y * 4 + 2; // the middle of the cell
            if (land)
                land_ok = land_ok && !sea(px, py);
            else
                water_ok = water_ok && sea(px, py) && !Near(pic, px, py, 200, 100, 50);
        }
    }
    CHECK(land_ok && water_ok);
    // Inside the land, its colour; the sea deepens away from it.
    CHECK(Near(pic, 30 * 4 + 2, 40 * 4 + 2, 200, 100, 50));
    CHECK(Near(pic, 119 * 4 + 2, 40 * 4 + 2, 0x3D, 0x6E, 0xA0));
    CHECK(PixelAt(pic, 62 * 4 + 2, 40 * 4 + 2)[0] > PixelAt(pic, 70 * 4 + 2, 40 * 4 + 2)[0]);
}

void TestMapRender() {
    TestEdgePatterns();
    TestSeaAndLand();
}
