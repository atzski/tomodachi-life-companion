// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. Triangles to pixels: no holes, the highest
// wins, the light throws shadows to the north-east.
namespace raster_test {

using tlc::Raster;

tlc::ModelMesh Mesh(std::vector<tlc::Vec3> at, std::vector<std::uint32_t> index) {
    tlc::ModelMesh m;
    m.normal.assign(at.size(), {0, 1, 0});
    m.at = std::move(at);
    m.index = std::move(index);
    return m;
}
// A flat square seen from above, anticlockwise for who looks at it.
tlc::ModelMesh Square(float x0, float z0, float x1, float z1, float y) {
    auto m = Mesh({{x0, y, z0}, {x0, y, z1}, {x1, y, z1}, {x1, y, z0}}, {0, 1, 2, 0, 2, 3});
    m.uv[0] = {{0, 0}, {0, 1}, {1, 1}, {1, 0}};
    return m;
}
tlc::Piece Of(const tlc::ModelMesh& m, std::uint16_t id = 1) {
    tlc::Piece p;
    p.mesh = &m;
    p.id = id;
    return p;
}
std::size_t Count(const tlc::Band& b, std::uint16_t id) {
    return std::size_t(std::count(b.id.begin(), b.id.end(), id));
}

void TestNoHoles() {
    // A net of 20 x 20 crooked squares over the whole picture: each pixel is drawn once, and only once.
    std::vector<tlc::Vec3> at;
    std::vector<std::uint32_t> index;
    std::uint32_t rng = 5;
    const auto shake = [&] {
        rng = rng * 1664525 + 1013904223;
        return float(rng >> 8) / float(1 << 24) * 0.3f - 0.15f; // a third of a square
    };
    for (std::uint32_t z = 0; z <= 20; ++z)
        for (std::uint32_t x = 0; x <= 20; ++x) {
            at.push_back({(float(x) - 0.5f) * 0.5f + shake(), 0, (float(z) - 0.5f) * 0.5f + shake()});
            if (x < 20 && z < 20) {
                const std::uint32_t a = z * 21 + x;
                for (const std::uint32_t v : {a, a + 21, a + 22, a, a + 22, a + 1})
                    index.push_back(v);
            }
        }
    auto net = Mesh(at, index);
    net.uv[0].assign(net.at.size(), {0.5f, 0.5f});
    const tlc::Rgba veil{1, 1, false, {255, 255, 255, 102}}; // 0.4: a second coat would show
    auto coat = Of(net);
    coat.paint.texture = &veil;
    for (const float scale : {10.f, 20.f, 7.3f}) {
        const int side = int(9 * scale);
        const std::size_t all = std::size_t(side) * std::size_t(side);
        tlc::Band band;
        band.Reset(side, 0, side, -1);
        CHECK(Raster::Blend(coat, {scale, 0, -1}, band) == all);
        bool once = true;
        for (const auto& c : band.color)
            once = once && std::abs(c.r - 0.4f) < 1e-4f;
        CHECK(once);
        // Drawn whole, or in bands of 16 lines: the same picture.
        tlc::Band whole, part;
        whole.Reset(side, 0, side, -1);
        CHECK(Raster::Solid(Of(net, 7), {scale, 0, -1}, whole) == all && Count(whole, 7) == all);
        std::size_t pixels = 0;
        for (int top = 0; top < side; top += 16) {
            part.Reset(side, top, std::min(16, side - top), -1);
            pixels += Raster::Solid(Of(net, 7), {scale, 0, -1}, part);
        }
        CHECK(pixels == all);
    }
    // Two copies side by side, turned by quarters as the coasts are.
    const auto cell = Square(-1, -1, 1, 1, 0);
    tlc::Band band;
    band.Reset(80, 0, 40, -1);
    auto a = Of(cell, 1), b = Of(cell, 2);
    a.at = {1, 0, 1};
    a.turn = -90;
    b.at = {3, 0, 1};
    b.turn = 180;
    Raster::Solid(a, {20, 0, -1}, band);
    Raster::Solid(b, {20, 0, -1}, band);
    CHECK(Count(band, 1) == 1600 && Count(band, 2) == 1600 && band.id[39] == 1 && band.id[40] == 2);
}

void TestOrder() {
    const auto low = Square(0, 0, 4, 4, 0), high = Square(1, 3, 3, 5, 2); // seen two units up the picture
    const auto glass = Square(1, 4, 3, 6, 3);
    const tlc::View view{10, 0, -1};
    for (const bool high_first : {true, false}) {
        tlc::Band band;
        band.Reset(40, 0, 40, -1);
        auto l = Of(low, 1), h = Of(high, 2);
        l.paint.color = {0.5f, 0, 0};
        h.paint.color = {0, 0.25f, 0};
        Raster::Solid(high_first ? h : l, view, band);
        Raster::Solid(high_first ? l : h, view, band);
        CHECK(Count(band, 2) == 400 && Count(band, 1) == 1200);
        const std::size_t in = 20 * 40 + 20;
        CHECK(band.id[in] == 2 && band.depth[in] == 2 && band.color[in].g == 0.25f && band.color[in].r == 0);
        CHECK(band.id[10 * 40 + 9] == 1 && band.id[9 * 40 + 10] == 1 && band.id[10 * 40 + 10] == 2);
        CHECK(band.normal[in][1] == 127 && band.normal[in][0] == 0);
        // Something lower is not mixed over it, something higher is; height and number stay.
        CHECK(Raster::Blend(l, view, band) == 0 && Raster::Blend(Of(glass), view, band) == 400);
        CHECK(band.id[in] == 2 && band.depth[in] == 2 && band.color[in].r == 1);
    }
    const auto [from, to] = Raster::Lines(Of(high), view);
    CHECK(from <= 10 && from >= 8 && to >= 30 && to <= 32);
    // Corners too far for a whole number: still an order, and no overflow.
    const auto wide = Raster::Lines(Of(Square(0, -1e30f, 4, 1e30f, 0)), view);
    CHECK(wide.first < 0 && wide.second > 40);
}

void TestFaces() {
    auto back = Square(0, 0, 2, 2, 1);
    std::reverse(back.index.begin(), back.index.end());
    tlc::Band band;
    band.Reset(20, 0, 20, -1);
    auto p = Of(back);
    CHECK(Raster::Solid(p, {10, 0, 0}, band) == 0);
    p.paint.both = true;
    CHECK(Raster::Solid(p, {10, 0, 0}, band) == 400);
    // A wall that faces south is seen, one that faces north is not.
    const auto south = Mesh({{0, 1, 1}, {0, 0, 1}, {2, 0, 1}, {2, 1, 1}}, {0, 1, 2, 0, 2, 3});
    const auto north = Mesh({{0, 1, 1}, {0, 0, 1}, {2, 0, 1}, {2, 1, 1}}, {2, 1, 0, 3, 2, 0});
    band.Reset(20, 0, 20, -1);
    CHECK(Raster::Solid(Of(north), {10, 0, -1}, band) == 0 && Raster::Solid(Of(south), {10, 0, -1}, band) == 200);
}

void TestTexture() {
    // Left half red and solid, right half green and clear; the mesh shows it once.
    const tlc::Rgba image{2, 1, false, {255, 0, 0, 255, 0, 255, 0, 0}};
    const auto m = Square(0, 0, 4, 4, 0);
    const tlc::View view{10, 0, -1};
    auto p = Of(m);
    p.paint.texture = &image;
    p.paint.color = {0.5f, 1, 1};
    tlc::Band band;
    band.Reset(40, 0, 40, -1);
    Raster::Solid(p, view, band);
    CHECK(std::abs(band.color[10].r - 0.5f) < 0.03f && std::abs(band.color[30].g - 1) < 0.03f);
    band.Reset(40, 0, 40, -1);
    p.paint.cut_out = true;
    Raster::Solid(p, view, band);
    CHECK(band.id[10] == 1 && band.id[30] == 0);
    // sRGB texels are read as light: 188 is half of it.
    const tlc::Rgba grey{1, 1, true, {188, 188, 188, 255}};
    p.paint = {};
    p.paint.texture = &grey;
    band.Reset(40, 0, 40, -1);
    Raster::Solid(p, view, band);
    CHECK(std::abs(band.color[0].r - 0.5f) < 0.005f);
}

void TestShadow() {
    // A pole of 4 units at (5, 0, 6): each unit up the pole is (0.9, -1) farther on the ground.
    const auto pole = Mesh({{-0.1f, 0, 0}, {0.1f, 0, 0}, {0.1f, 4, 0}, {-0.1f, 4, 0}}, {0, 1, 2, 0, 2, 3});
    auto p = Of(pole);
    p.at = {5, 0, 6};
    tlc::ShadowMap map;
    map.Reset(120, 80);
    CHECK(Raster::Shadow(p, {10, 0.9f, -1}, map) > 0);
    for (const float y : {0.5f, 2.f, 3.5f})
        CHECK(std::abs(map.At(int(50 + 9 * y), int(60 - 10 * y)) - y) < 0.12f);
    CHECK(map.At(41, 50) == tlc::ShadowMap::Lowest && map.At(59, 70) == tlc::ShadowMap::Lowest); // west, south
    CHECK(map.At(-1, 0) == tlc::ShadowMap::Lowest && map.At(0, 80) == tlc::ShadowMap::Lowest);
    CHECK(tlc::ShadowMap::Pack(-9) == 0 && tlc::ShadowMap::Pack(1e9f) == 65535);
}

void TestDamagedMesh() {
    tlc::Band band;
    band.Reset(16, 0, 16, 0);
    tlc::ShadowMap map;
    map.Reset(16, 16);
    const float nan = std::nanf("");
    const auto bad = Mesh({{nan, 0, 0}, {1e30f, 1, 1}, {0, nan, 1}, {1, 1, 1}}, {0, 1, 2, 3, 9, 1, 3, 3, 3, 1, 3, 2, 0});
    auto p = Of(bad);
    p.paint.both = true;
    CHECK(Raster::Solid(p, {10, 0, -1}, band) == 0 && Raster::Shadow(p, {10, 0.9f, -1}, map) == 0);
    CHECK(Raster::Solid({}, {10, 0, -1}, band) == 0);
    const tlc::Rgba broken{64, 64, true, Bytes(3)};
    const auto square = Square(0, 0, 1, 1, 1);
    p = Of(square);
    p.paint.texture = &broken; // not its size: plain colour
    CHECK(Raster::Solid(p, {10, 0, 0}, band) == 100);
    tlc::Band empty;
    CHECK(Raster::Solid(p, {10, 0, 0}, empty) == 0);
}

} // namespace raster_test

void TestRaster(const char*, const char*, const char*) {
    raster_test::TestNoHoles();
    raster_test::TestOrder();
    raster_test::TestFaces();
    raster_test::TestTexture();
    raster_test::TestShadow();
    raster_test::TestDamagedMesh();
}
