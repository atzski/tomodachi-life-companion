// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace, after test_catalog.inc and
// test_textures.inc (FakeGame, Zstd, OneTexture, SwizzleCells, SolidAstc, EdenAstc). save_dir and
// romfs may be null. The island's map: floors measured on icons, icons cut out, houses and taps.

using catalog_test::FakeGame;
using catalog_test::ReaderOf;
using catalog_test::Zstd;

// A 300 x 300 icon in 5 x 5 ASTC blocks (sRGB): `colour(bx, by)` gives each block, RGBA.
template <class F>
Bytes MadeIcon(F colour) {
    Bytes cells;
    for (int by = 0; by < 60; ++by) {
        for (int bx = 0; bx < 60; ++bx) {
            const std::array<std::uint8_t, 4> c = colour(bx, by);
            SolidAstc(cells, c[0], c[1], c[2], c[3]);
        }
    }
    return Zstd(OneTexture(0x2F06, 300, 300, 2, SwizzleCells(cells, 60 * 16, 60, 2)));
}

std::array<std::uint8_t, 3> PixelAt(const tlc::Picture& p, int x, int y) {
    const auto* c = p.rgba.data() + (std::size_t(y) * p.width + std::size_t(x)) * 4;
    return {c[0], c[1], c[2]};
}

// Within one step of 8-bit sRGB: the map blends in linear light.
bool Near(const tlc::Picture& p, int x, int y, int r, int g, int b) {
    const auto c = PixelAt(p, x, y);
    return std::abs(c[0] - r) <= 1 && std::abs(c[1] - g) <= 1 && std::abs(c[2] - b) <= 1;
}

void TestMapGeometry() {
    tlc::Island island;
    CHECK(!tlc::HousesArea(island) && !tlc::ResidentAt(island, 10, 10));
    island.residents = std::vector<tlc::Resident>(3);
    (*island.residents)[0].house = tlc::Position{10, 10};
    (*island.residents)[2].house = tlc::Position{30, 20};
    const auto area = tlc::HousesArea(island);
    CHECK(area && area->x0 == 10 && area->y0 == 10 && area->x1 == 30 && area->y1 == 20);
    // Its three cells, centred on the house (MapEditSetting "All"), and its marker above it.
    CHECK(tlc::ResidentAt(island, 10.5f, 10.5f) == 0u && tlc::ResidentAt(island, 9.0f, 12.0f) == 0u);
    CHECK(!tlc::ResidentAt(island, 12.2f, 10.5f) && !tlc::ResidentAt(island, 10.5f, 12.2f));
    CHECK(tlc::ResidentAt(island, 10.5f, 6.5f) == 0u && !tlc::ResidentAt(island, 10.5f, 3.4f));
    // Its icon on the quick map is 1.3 cells lower, and its marker with it.
    CHECK(tlc::ResidentAt(island, 10.5f, 5) == 0u && !tlc::ResidentAt(island, 10.5f, 4.7f, false) &&
          tlc::ResidentAt(island, 10.5f, 6.5f, false) == 0u);
    CHECK(tlc::ResidentAt(island, 30.5f, 20.5f) == 2u && !tlc::ResidentAt(island, 20, 15));
    // The small map of a sheet stays on the island.
    const auto corner = tlc::HouseView({0, 0}, 303, 202, 12);
    CHECK(corner.x0 == 0 && corner.y0 == 0 && corner.width == 303 && corner.cell_px == 12);
    const auto far = tlc::HouseView({119, 79}, 303, 202, 12);
    CHECK(std::fabs(far.x0 + 303.f / 12 - 120) < 1e-3f && std::fabs(far.y0 + 202.f / 12 / tlc::MapSquash - 80) < 1e-3f);
    const auto mid = tlc::HouseView({60, 40}, 300, 200, 10);
    CHECK(mid.x0 == 45.5f && std::fabs(mid.y0 + 10 / tlc::MapSquash - 40.5f) < 1e-3f && mid.squash == tlc::MapSquash);
    int lines = 0;
    for (int x = 0; x < 64; ++x)
        lines += tlc::Hatched(x, 0);
    CHECK(lines == 16 && tlc::Hatched(1, 0) == tlc::Hatched(0, 1));
}

void TestSyntheticMap() {
    using tlc::Murmur3;
    int calls = 0;
    const tlc::AstcDecoder eden{&EdenAstc, &calls};
    auto files = FakeGame();
    // A floor: clear above row 60, then (200, 100, 50), with one odd block where it is measured.
    files["Icon/Floor_Grassy.bntx.zs"] = MadeIcon([](int bx, int by) -> std::array<std::uint8_t, 4> {
        if (by < 12)
            return {0, 0, 0, 0};
        return bx == 25 && by == 19 ? std::array<std::uint8_t, 4>{0, 0, 255, 255}
                                    : std::array<std::uint8_t, 4>{200, 100, 50, 255};
    });
    // An object: a green square of 100 x 100 in the middle.
    files["Icon/ObjTest.bntx.zs"] = MadeIcon([](int bx, int by) -> std::array<std::uint8_t, 4> {
        const bool in = bx >= 20 && bx < 40 && by >= 20 && by < 40;
        return in ? std::array<std::uint8_t, 4>{10, 200, 10, 255} : std::array<std::uint8_t, 4>{0, 0, 0, 0};
    });
    // Its texture (the 3D floor's albedo), one colour: brought to the icon's colour.
    files["Tex/GroundTexture_Grassy_Alb.bntx.zs"] = MadeIcon([](int, int) -> std::array<std::uint8_t, 4> {
        return {90, 140, 30, 255};
    });
    const auto read = ReaderOf(files);
    const auto catalog = tlc::Catalog::Load(read, "EUen");
    CHECK(catalog.has_value());
    if (!catalog)
        return;
    tlc::Island island;
    island.floor = std::vector<std::uint32_t>(std::size_t(tlc::MapWidth) * tlc::MapHeight, Murmur3("Grassy"));
    (*island.floor)[3 * tlc::MapHeight + 3] = Murmur3("NoSuchFloor");
    island.placed = std::vector<tlc::PlacedObject>{{Murmur3("ObjTest"), {5, 5}, 0, std::nullopt},
                                                   {Murmur3("ObjWeed"), {7, 2}, 0, std::nullopt}};
    const auto map = tlc::MapArt::Load(read, *catalog, eden, island);
    CHECK(map != nullptr);
    if (!map)
        return;
    const auto& n = map->Stats();
    CHECK(n.floors == 2 && n.floors_measured == 1 && n.actors == 2 && n.sprites == 1 && !n.markers && calls == 3);
    CHECK(n.textures == 1 && n.edges == 0); // no edge masks in this game
    CHECK(map->FloorColour(Murmur3("Grassy")) == 0xC86432u && !map->FloorColour(Murmur3("NoSuchFloor")));
    CHECK(map->HasGaps(island) && map->Covers(island));
    auto more = island;
    more.placed->push_back({Murmur3("ObjOther"), {9, 9}, 0, std::nullopt});
    CHECK(!map->Covers(more));

    tlc::MapView view;
    view.cell_px = 10, view.width = 100, view.height = 80;
    const auto pic = map->Draw(island, {}, view);
    CHECK(pic.width == 100 && pic.height == 80 && pic.rgba.size() == 100u * 80 * 4);
    CHECK(Near(pic, 15, 15, 200, 100, 50) && Near(pic, 25, 65, 200, 100, 50));
    bool hatched = true; // the unknown floor: our hatching, never a colour that looks like a floor
    for (int y = 30; y < 40; ++y)
        for (int x = 30; x < 40; ++x) {
            const auto* c = tlc::Hatched(x, y) ? tlc::HatchLine : tlc::HatchBack;
            hatched = hatched && PixelAt(pic, x, y) == std::array<std::uint8_t, 3>{c[0], c[1], c[2]};
        }
    CHECK(hatched);
    // The object, 1.3 cells (13 px) centred on its cell: 49 to 61; nothing where the weed is.
    CHECK(Near(pic, 55, 55, 10, 200, 10) && Near(pic, 49, 49, 10, 200, 10) && Near(pic, 61, 61, 10, 200, 10));
    CHECK(Near(pic, 55, 47, 200, 100, 50) && Near(pic, 63, 55, 200, 100, 50));
    CHECK(Near(pic, 75, 25, 200, 100, 50));
    // Beyond the island's grid: open water, far from the land (the deep colour of the capture), and
    // the wall of the land's edge, its coping on the land.
    view.x0 = -2;
    const auto left = map->Draw(island, {}, view);
    CHECK(Near(left, 1, 1, 0x3D, 0x6E, 0xA0) && Near(left, 35, 15, 200, 100, 50));
    CHECK(Near(left, 19, 45, 0xB1, 0xBD, 0xCF) && Near(left, 20, 45, 0xCE, 0xD3, 0xDF) && Near(left, 21, 45, 200, 100, 50));

    // No decoder: nothing measured, nothing cut out, and still no colour of our own.
    const auto blind = tlc::MapArt::Load(read, *catalog, {}, island);
    CHECK(blind && blind->Stats().floors_measured == 0 && blind->Stats().sprites == 0 &&
          blind->Stats().textures == 0 && !blind->FloorColour(Murmur3("Grassy")));
    const auto unseen = blind->Draw(island, {}, view);
    CHECK((PixelAt(unseen, 35, 15) == std::array<std::uint8_t, 3>{tlc::HatchBack[0], tlc::HatchBack[1], tlc::HatchBack[2]}) ||
          (PixelAt(unseen, 35, 15) == std::array<std::uint8_t, 3>{tlc::HatchLine[0], tlc::HatchLine[1], tlc::HatchLine[2]}));
    // A catalogue without floors or objects: no map.
    files.erase("RSDB/FloorModel.Product.100.rstbl.byml.zs");
    files.erase("RSDB/Actor.Product.100.rstbl.byml.zs");
    if (const auto bare = tlc::Catalog::Load(ReaderOf(files), "EUen"))
        CHECK(!tlc::MapArt::Load(ReaderOf(files), *bare, eden, island));
}

// The real island: colours of carte.md §3.3 (measured by the research with its own decoder),
// counts and times. Prints no name.
void TestRealMap(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
    const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
    const auto p = tlc::SaveContainer::Parse(files[0]), m = tlc::SaveContainer::Parse(files[1]),
               a = tlc::SaveContainer::Parse(files[2]);
    CHECK(p && m && a);
    if (!p || !m || !a)
        return;
    const auto island = tlc::DecodeIsland(&*p, &*m, &*a);
    const tlc::CatalogReader read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        std::string_view name = path;
        if (name.starts_with("base:"))
            name.remove_prefix(5);
        if (!std::filesystem::is_regular_file(romfs / name))
            return std::nullopt;
        return Slurp(romfs / name);
    };
    const auto catalog = tlc::Catalog::Load(read, island.language);
    CHECK(catalog.has_value());
    if (!catalog)
        return;
    const auto t0 = std::chrono::steady_clock::now();
    const auto map = tlc::MapArt::Load(read, *catalog, {&EdenAstc, nullptr}, island);
    const auto t1 = std::chrono::steady_clock::now();
    CHECK(map != nullptr);
    if (!map)
        return;
    const auto pic = map->Draw(island, {}, {});
    const auto t2 = std::chrono::steady_clock::now();
    CHECK(pic.width == std::uint32_t(tlc::MapPictureWidth) && pic.height == std::uint32_t(tlc::MapPictureHeight));
    using tlc::Murmur3;
    const std::pair<const char*, std::uint32_t> expected[]{
        {"Water", 0x9DD6CB}, {"Grass", 0x9BB63B}, {"Concrete", 0xEAE4DD},     {"Beach", 0xFFDC93},
        {"Clover", 0xBDD34B}, {"Soil", 0xF5D675}, {"Asphalt_Road", 0x626267}};
    for (const auto& [floor, rgb] : expected) {
        const auto c = map->FloorColour(Murmur3(floor));
        bool close = c.has_value();
        for (int shift = 0; c && shift < 24; shift += 8)
            close = close && std::abs(int(*c >> shift & 0xFF) - int(rgb >> shift & 0xFF)) <= 2;
        CHECK(close);
    }
    // Water and Seaside are drawn (sea and shore), UGC and RoomInvalid are not on this island.
    CHECK(!map->FloorColour(Murmur3("Seaside")) && !map->HasGaps(island) && map->Covers(island));
    const auto& n = map->Stats();
    CHECK(n.markers && n.sprites > 0 && n.textures >= 6 && n.edges >= 2);
    std::size_t hatched = 0;
    for (std::size_t i = 0; i < island.floor->size(); ++i)
        hatched += !map->FloorColour((*island.floor)[i]);
    const auto ms = [](auto from, auto to) { return std::chrono::duration<double, std::milli>(to - from).count(); };
    std::printf("real map: %d of %d floors measured, %d textures, %d edge sets (%zu cells without icon), icons for "
                "%d of %d objects, markers %d; loaded in %.0f ms, drawn in %.0f ms\n",
                n.floors_measured, n.floors, n.textures, n.edges, hatched, n.sprites, n.actors, int(n.markers),
                ms(t0, t1), ms(t1, t2));
    // TLC_MAP_OUT: a folder outside the repository where the pictures are written, to look at them.
    if (const char* folder = std::getenv("TLC_MAP_OUT")) {
        const auto write = [&](const tlc::Picture& p, const char* name) {
            std::ofstream f{std::filesystem::path{folder} / name, std::ios::binary};
            f << "P6 " << p.width << ' ' << p.height << " 255\n";
            for (std::size_t i = 0; i < p.rgba.size(); i += 4)
                f.write(reinterpret_cast<const char*>(p.rgba.data() + i), 3);
        };
        write(pic, "map.ppm");
        if (const auto area = tlc::HousesArea(island))
            write(map->Draw(island, {}, tlc::HouseView({area->x0, area->y0}, 303, 156, 12)),
                  "home.ppm");
    }
    for (const auto& r : island.residents.value_or(std::vector<tlc::Resident>{})) { // each house, on the island
        if (!r.house)
            continue;
        const auto v = tlc::HouseView(*r.house, 303, 202, 12);
        CHECK(v.x0 >= 0 && v.y0 >= 0 && v.x0 + 303.f / 12 <= 120.01f && v.y0 + 202.f / 12 <= 80.01f);
        CHECK(tlc::ResidentAt(island, float(r.house->x) + 0.5f, float(r.house->y) + 0.5f).has_value());
    }
}

void TestIslandMap(const char* save_dir, const char* romfs) {
    TestMapGeometry();
    TestSyntheticMap();
    if (save_dir && romfs)
        TestRealMap(save_dir, romfs);
}
