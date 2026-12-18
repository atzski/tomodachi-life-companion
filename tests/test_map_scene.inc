// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. The models of the map and their materials.
namespace map_scene_test {

void TestStore() {
    using catalog_test::Zstd;
    // 4 x 4 of one red value (BC4), and columns of 4 x 4 blocks of one 565 colour (BC1).
    const auto red = [&](std::uint8_t v) {
        return Zstd(OneTexture(0x1D01, 4, 4, 0, SwizzleCells({v, v, 0, 0, 0, 0, 0, 0}, 8, 1, 0)));
    };
    const auto color = [](std::initializer_list<std::uint32_t> blocks) {
        Bytes cells;
        for (const auto c : blocks)
            for (const std::uint32_t v : {c & 255, c >> 8, c & 255, c >> 8, 0u, 0u, 0u, 0u})
                cells.push_back(std::uint8_t(v));
        const auto rows = std::uint32_t(blocks.size());
        return Zstd(OneTexture(0x1A06, 4, rows * 4, 0, SwizzleCells(cells, 8, rows, 0)));
    };
    std::map<std::string, Bytes> files;
    const auto model = [&](const char* name, bfres_test::Material material) {
        auto p = bfres_test::TwoBones(1);
        p.shapes.resize(1);
        p.materials = {std::move(material)};
        files[std::string("Model/") + name + ".bfres.zs"] = Zstd(bfres_test::Writer{}.Write({{name, p}}));
    };
    model("Wall", {"mt", {{"_a0", "Wall_Alb.00"}}, {}});
    model("Leaf", {"mt", {{"_a0", "Leaf_Alb"}, {"_alp0", "Leaf_Msk"}}, {{"gsys_render_state_mode", "mask"}}});
    model("House", {"mt", {{"user0", "House_Mct"}, {"user1", "House_Cgr"}}, {}});
    model("Lost", {"mt", {{"_a0", "Nowhere_Alb"}}, {}});
    model("Photo", {"mt", {{"_a0", "Dummy_Alb"}}, {}});
    model("Glass", {"mt", {}, {{"gsys_render_state_mode", "translucent"}, {"gsys_dynamic_depth_shadow", "1"}}});
    model("Shade", {"mt", {}, {{"gsys_dynamic_depth_shadow_only", "1"}}});
    files["Tex/Wall_Alb.00.bntx.zs"] = color({0xF800});
    files["Tex/Wall_Alb.02.bntx.zs"] = color({0x001F});
    files["Tex/Leaf_Alb.bntx.zs"] = color({0x07E0});
    files["Tex/Leaf_Msk.bntx.zs"] = red(90);
    files["Tex/House_Mct.bntx.zs"] = red(255);
    files["Tex/House_Cgr.bntx.zs"] = color({0xF800, 0x07E0, 0x001F, 0xFFFF}); // 16 lines: four per colour
    int reads = 0;
    const auto inner = catalog_test::ReaderOf(files);
    tlc::ModelStore store(
        [&](const std::string& path) {
            ++reads;
            return inner(path);
        },
        {}, 128);
    const auto first = [&](const char* name, tlc::ModelLook look = {}) -> const tlc::ScenePart* {
        const auto* parts = store.Get({name, name}, look);
        return parts && parts->size() == 1 ? &parts->front() : nullptr;
    };
    using Texel = std::array<int, 4>;
    const auto texel = [](const tlc::ScenePart* p) {
        const auto* t = p ? p->paint.texture : nullptr;
        return t ? Texel{t->pixels[0], t->pixels[1], t->pixels[2], t->pixels[3]} : Texel{-1};
    };
    const auto* wall = first("Wall");
    CHECK(wall && wall->seen && !wall->blend && !wall->casts && !wall->paint.cut_out && wall->paint.color[2] == 0.75f);
    CHECK((texel(wall) == Texel{255, 0, 0, 255}));
    CHECK((texel(first("Wall", {0, 2, {}})) == Texel{0, 0, 255, 255})); // the variation "Wall_Alb.02"
    const int before = reads;
    CHECK(first("Wall") == wall && reads == before); // read and painted once
    const auto* leaf = first("Leaf");
    CHECK(leaf && leaf->paint.cut_out && (texel(leaf) == Texel{0, 255, 0, 90}));
    // A house: the line of its resident's personality; unknown, a grey that is nobody's.
    CHECK((texel(first("House", {0, 0, std::uint8_t(5)})) == Texel{0, 255, 0, 255}));
    CHECK((texel(first("House", {0, 0, std::uint8_t(15)})) == Texel{255, 255, 255, 255}));
    const auto grey = texel(first("House"));
    CHECK(grey[0] == grey[1] && grey[1] == grey[2] && grey[0] > 128 && grey[0] < 255);
    CHECK(!store.Get({"House", "House"}, {0, 0, std::uint8_t(16)}));
    CHECK(!store.Get({"Lost", "Lost"}) && !store.Get({"None", "None"}) && !store.Get({"Wall", "Other"}));
    CHECK(store.Get({"Photo", "Photo"}) && store.Get({"Photo", "Photo"})->empty());
    const auto *glass = first("Glass"), *shade = first("Shade");
    CHECK(glass && glass->blend && glass->seen && !glass->casts && shade && !shade->seen && shade->casts);
    const auto* shape = store.Shape({"Wall", "Wall"});
    CHECK(shape && shape->high.y == 3 && store.Names("Wall") == std::vector<std::string>{"Wall"} && store.Bytes() > 0);
}

// What the player's island holds can be dressed; nothing but counts and times is printed.
void TestReal(const tlc::CatalogReader& read, const char* save_dir) {
    using tlc::Shelf;
    const auto catalog = tlc::Catalog::Load(read, "EUfr");
    CHECK(catalog.has_value());
    if (!catalog)
        return;
    const auto start = std::chrono::steady_clock::now();
    tlc::ModelStore store(read, {&EdenAstc, nullptr}, 64);
    std::set<std::string> keys{"HouseOneRoom", "FacilityFountainPark", "ObjTreePalm", "ObjWeed", "ObjStreetLamp"};
    if (save_dir)
        if (const auto map = tlc::SaveContainer::Parse(Slurp(std::filesystem::path(save_dir) / "Map.sav")))
            for (const auto key : map->Words("MapObject.ActorKey").value_or(std::vector<std::uint32_t>{}))
                if (const auto* item = catalog->Find(Shelf::MapObject, key))
                    keys.insert(item->key);
    int dressed = 0, bare = 0;
    const auto dress = [&](const tlc::CatalogItem* item, tlc::ModelLook look) {
        const auto* parts = item && item->model ? store.Get(*item->model, look) : nullptr;
        (parts && !parts->empty() ? dressed : bare) += 1;
    };
    for (const auto& key : keys) {
        const auto* item = catalog->Find(Shelf::MapObject, key);
        const auto more = item ? tlc::PartsOf(read, *catalog, *item) : std::nullopt;
        if (item && item->model)
            dress(item, {0, 0, more ? more->color_row[5] : std::nullopt});
        else
            CHECK(more && !more->parts.empty()); // the park: only its parts have a model
    }
    const auto* house = catalog->Find(Shelf::MapObject, "HouseOneRoom");
    const auto rooms = house ? tlc::PartsOf(read, *catalog, *house) : std::nullopt;
    CHECK(rooms && rooms->parts.size() == 3);
    if (rooms && !rooms->parts.empty()) { // the door has a model; the game picks the deck and the decoration
        const auto& door = rooms->parts[0];
        dress(catalog->Find(Shelf::MapObject, door.actor), {});
        CHECK(door.fixed && !door.hidden && std::abs(door.x + 0.1f) < 1e-4f && std::abs(door.z - 1.53f) < 1e-4f);
        std::set<int> rows;
        for (const auto& row : rooms->color_row)
            rows.insert(row ? *row : -1);
        CHECK(rows.size() == 16 && *rows.begin() == 0 && *rows.rbegin() == 15); // each personality its own line
    }
    const auto* park = catalog->Find(Shelf::MapObject, "FacilityFountainPark");
    const auto two = park ? tlc::PartsOf(read, *catalog, *park) : std::nullopt;
    CHECK(two && two->parts.size() == 2);
    for (const auto& part : two ? two->parts : std::vector<tlc::SubActor>{}) {
        dress(catalog->Find(Shelf::MapObject, part.actor), {});
        CHECK(part.fixed && part.x == 0 && (part.z == 0 || part.z == -5));
    }
    const auto style = tlc::LoadMapStyle(read);
    CHECK(style.cliffs.size() == 3 && style.curb_file == "CurbStone" && style.ground_repeat == 4.f &&
          style.ground_turn == 7.f);
    for (const auto& c : style.cliffs)
        for (const auto& name : store.Names(c.file))
            CHECK(store.Get({c.file, name}, {0, c.variation, {}}));
    for (const auto& file : {std::string("Seashore"), style.curb_file})
        for (const auto& name : store.Names(file))
            CHECK(store.Get({file, name}));
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    std::printf("map models: %d kinds dressed, %d not, %d models, %d textures, %zu KB, %lld ms\n", dressed, bare,
                store.Models(), store.Textures(), store.Bytes() / 1024, static_cast<long long>(ms.count()));
    CHECK(bare == 0 && dressed >= 7);
    // Sizes of the study, in units (half a cell).
    const auto* palm = store.Shape({"TreePalm", "TreePalm"});
    CHECK(palm && std::abs(palm->high.y - 8.07f) < 0.02f && std::abs(palm->low.y) < 0.02f);
}

// Every coast: the piece, turned back, joins the same neighbours. And the kerbs of every crossing.
void TestCoasts() {
    std::set<int> shapes;
    int fitted = 0;
    for (int mask = 0; mask < 256; ++mask) {
        bool joined = true; // a corner only with both its sides
        for (int corner = 1; corner < 8; corner += 2)
            joined = joined && (!(mask >> corner & 1) || ((mask >> (corner - 1) & 1) && (mask >> ((corner + 1) % 8) & 1)));
        const auto piece = tlc::CoastOf(mask);
        CHECK(piece.has_value() == (joined && mask != 255));
        if (!piece)
            continue;
        ++fitted;
        shapes.insert(piece->shape);
        const int q = piece->turn / -90;
        CHECK(piece->turn % 90 == 0 && q >= 0 && q < 4 && ((piece->shape << 2 * q | piece->shape >> (8 - 2 * q)) & 255) == mask);
    }
    CHECK(fitted == 46 && shapes.size() == 14); // the 47 usual tiles, without the full one

    using Pieces = std::vector<tlc::CurbPiece>;
    const std::array<bool, 4> land{true, true, true, true}; // NW, NE, SE, SW
    const auto curbs = [&](std::array<bool, 4> road, bool flip = false) { return tlc::CurbsOf(road, land, flip); };
    CHECK(curbs({false, false, false, false}).empty() && curbs({true, true, true, true}).empty());
    CHECK((curbs({true, false, true, false}) == Pieces{{"Cross", 0}}));
    CHECK((curbs({true, true, false, false}) == Pieces{{"All", 0}}) && (curbs({true, false, false, true}) == Pieces{{"All", 90}}));
    CHECK((curbs({true, false, false, false}) == Pieces{{"RightAngle", 0}})); // the road's own corner
    CHECK((curbs({true, true, false, true}, true) == Pieces{{"RightAngleCurbFlip", -180}})); // the corner of the pavement
    // The end of a road on the sea: one arm only, and none between a road and water.
    CHECK((tlc::CurbsOf({true, false, false, false}, {true, true, false, false}, false) == Pieces{{"Half", -90}}));
    CHECK(tlc::CurbsOf({true, false, false, false}, {true, false, false, false}, false).empty());
}

// The whole island from the player's game: its colours are those measured on a capture of the game.
void TestGround(const tlc::CatalogReader& read, const std::filesystem::path& dir, const char* out) {
    const auto p = tlc::SaveContainer::Parse(Slurp(dir / "Player.sav")), m = tlc::SaveContainer::Parse(Slurp(dir / "Mii.sav")),
               a = tlc::SaveContainer::Parse(Slurp(dir / "Map.sav"));
    CHECK(p && m && a);
    const auto catalog = tlc::Catalog::Load(read, "EUfr");
    if (!p || !m || !a || !catalog)
        return;
    const auto island = tlc::DecodeIsland(&*p, &*m, &*a);
    const tlc::AstcDecoder eden{&EdenAstc, nullptr};
    std::atomic<bool> stop{false};
    // Stopped while it reads, or without what the coasts and the floors are made of: no map.
    int reads = 0;
    CHECK(!tlc::RenderGround(island, *catalog, [&](const std::string& path) {
        if (++reads == 30)
            stop = true;
        return read(path);
    }, eden, stop));
    CHECK(reads >= 30 && reads < 40);
    stop = false;
    for (const std::string_view lost : {"Model/Cliff00", "Model/Seashore", "Tex/GroundTexture_Grass"})
        CHECK(!tlc::RenderGround(island, *catalog, [&](const std::string& path) {
            return path.starts_with(lost) ? std::nullopt : read(path);
        }, eden, stop));
    auto ground = tlc::RenderGround(island, *catalog, read, eden, stop);
    CHECK(ground && ground->picture.width == 2400 && ground->picture.height == 1600 && ground->id.size() == 600u * 400);
    if (!ground)
        return;
    const auto& n = ground->counts;
    const auto drawn = std::ranges::count_if(ground->placed, &tlc::MapGround::Place::drawn);
    std::printf("map of models: %d of %zu objects, %d models, %zu triangles, load %d ms, light %d ms, draw %d ms, peak %zu KB\n",
                int(drawn), ground->placed.size(), n.models, n.triangles, n.load_ms, n.shadow_ms, n.draw_ms, n.peak_bytes / 1024);
    CHECK(ground->placed.size() == island.placed->size() && n.peak_bytes < 80u << 20);
    // Medians of what is bare in each floor's cells, against the capture (docs/ASSETS.md), within 12.
    const std::pair<const char*, std::array<int, 3>> wanted[]{
        {"Grass", {170, 191, 105}}, {"Concrete", {238, 232, 229}}, {"Asphalt_Road", {119, 130, 146}}};
    for (const auto& [floor, rgb] : wanted) {
        std::array<std::vector<std::uint8_t>, 3> seen;
        for (int x = 0; x < 120; ++x)
            for (int y = 0; y < 80; ++y) {
                if ((*island.floor)[std::size_t(x) * 80 + std::size_t(y)] != tlc::Murmur3(floor))
                    continue;
                for (int k = 0; k < 9; ++k) {
                    const int px = x * 20 + 6 + 4 * (k % 3), py = y * 20 + 6 + 4 * (k / 3);
                    if (ground->ObjectSeen(float(px) / 20, float(py) / 20))
                        continue;
                    for (std::size_t c = 0; c < 3; ++c)
                        seen[c].push_back(ground->picture.rgba[(std::size_t(py) * 2400 + std::size_t(px)) * 4 + c]);
                }
            }
        CHECK(!seen[0].empty());
        std::printf("  %s:", floor);
        for (std::size_t c = 0; c < 3 && !seen[c].empty(); ++c) {
            auto& v = seen[c];
            std::ranges::nth_element(v, v.begin() + std::ptrdiff_t(v.size() / 2));
            const int median = v[v.size() / 2];
            std::printf(" %d", median);
            CHECK(std::abs(median - rgb[c]) <= 12);
        }
        std::puts("");
    }
    // A house is seen where it stands, its top as far up as a tap reaches; none out of the map.
    for (std::size_t i = 0; i < island.placed->size(); ++i) {
        const auto& o = (*island.placed)[i];
        if (o.actor != tlc::Murmur3("HouseOneRoom"))
            continue;
        const float x = float(o.cell.x) + 0.5f, y = float(o.cell.y) + 0.5f;
        CHECK(ground->placed[i].drawn && std::abs(y - ground->placed[i].top - 3.4f) < 0.1f); // island_map.cpp HouseTop
        CHECK(ground->ObjectSeen(x, y) == i && ground->ObjectSeen(x, y - 2) == i);
    }
    CHECK(!ground->ObjectSeen(0.5f, 0.5f) && !ground->ObjectSeen(-1, 5) && !ground->ObjectSeen(120, 5) &&
          !ground->ObjectSeen(std::nanf(""), 5));
    // The balloons over it; the part around a house; an object without a model gets its icon.
    const auto art = tlc::MapArt::Load(read, *catalog, eden, island);
    CHECK(art != nullptr);
    if (!art)
        return;
    const auto whole = art->Draw(island, {}, {}, &*ground);
    std::size_t changed = 0, balloons = 0;
    for (std::size_t i = 0; i < whole.rgba.size(); i += 4)
        changed += !std::equal(whole.rgba.data() + i, whole.rgba.data() + i + 4, ground->picture.rgba.data() + i);
    for (const auto& r : *island.residents)
        balloons += r.house.has_value();
    CHECK(changed > 800 * balloons && changed < 4000 * balloons);
    const auto area = tlc::HousesArea(island);
    if (area) {
        const auto part = art->Draw(island, {}, tlc::HouseView({area->x0, area->y0}, 303, 156, 12), &*ground);
        CHECK(part.width == 303 && part.height == 156);
        // The same scale: cut without a change.
        tlc::MapView view{float(area->x0), float(area->y0), 20, 100, 80};
        const auto same = art->Draw(island, {}, view, &*ground);
        int worst = 0;
        for (int y = 0; y < 80; ++y)
            for (int x = 0; x < 100; ++x)
                for (int c = 0; c < 3; ++c)
                    worst = std::max(worst, std::abs(int(same.rgba[std::size_t((y * 100 + x) * 4 + c)]) -
                                                     int(whole.rgba[std::size_t(((y + area->y0 * 20) * 2400 + x + area->x0 * 20) * 4 + c)])));
        CHECK(worst <= 1);
    }
    const auto palm = std::ranges::find(*island.placed, tlc::Murmur3("ObjTreePalm"), &tlc::PlacedObject::actor);
    if (palm != island.placed->end()) {
        ground->placed[std::size_t(palm - island.placed->begin())].drawn = false;
        CHECK(art->Draw(island, {}, {}, &*ground).rgba != whole.rgba);
    }
    if (out) { // for the eyes only: the player's game, never in the repository
        std::ofstream f{std::filesystem::path(out) / "map_models.ppm", std::ios::binary};
        f << "P6 2400 1600 255\n";
        for (std::size_t i = 0; i < whole.rgba.size(); i += 4)
            f.write(reinterpret_cast<const char*>(whole.rgba.data() + i), 3);
        std::ofstream page{std::filesystem::path(out) / "map_page.ppm", std::ios::binary};
        page << "P6 2400 1600 255\n";
        const auto seen = art->Draw(island, {}, tlc::PageView(), &*ground);
        for (std::size_t i = 0; i < seen.rgba.size(); i += 4)
            page.write(reinterpret_cast<const char*>(seen.rgba.data() + i), 3);
    }
}

// The thread of the models in the module: saves of one cell of grass.
void TestThread(const char* romfs) {
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    const auto* save = eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH);
    const auto island = [](std::uint32_t money, const char* floor) { // the cell of grass becomes `floor`
        auto files = SyntheticSave(money);
        auto& map = files["Map.sav"];
        const auto bytes = [](std::uint32_t v) {
            return std::array{std::uint8_t(v), std::uint8_t(v >> 8), std::uint8_t(v >> 16), std::uint8_t(v >> 24)};
        };
        const auto from = bytes(tlc::Murmur3("Grass")), to = bytes(tlc::Murmur3(floor));
        std::ranges::copy(to, std::ranges::search(map, from).begin());
        return files;
    };
    FakeHost host;
    host.UseRomfs(romfs);
    host.Put(island(1, "Grass"));
    void* inst = api->create(&host.api, "{}");
    save->configure(inst, &host.save);
    EdenDsmodHostExtensions base{};
    base.struct_size = sizeof base;
    base.decode_astc = &EdenAstc;
    ext->configure(inst, &base);
    std::set<std::string> loaded;
    std::vector<std::string> keys; // of the map, in the order shown
    const auto until = [&](int seconds, auto done) {
        return TickUntil(*api, inst, host, seconds, [&] {
            const auto key = host.texts["tlc.map"];
            if (!key.empty() && (keys.empty() || keys.back() != key))
                keys.push_back(key);
            Received pic;
            if (!key.empty() && !loaded.contains(key) && ext->load_image(inst, &host.api, key.c_str(), &pic, &Sink))
                loaded.insert(key);
            return done(key);
        });
    };
    const auto models = [](const std::string& key) { return key.find("#m") != std::string::npos; };
    // Models that cannot be read at first: the quick map stays, and they are asked for again.
    host.no_models = true;
    CHECK(until(120, [&](const std::string&) {
        std::scoped_lock lock{host.mutex};
        return std::ranges::any_of(host.log, [](const auto& l) { return l.starts_with("TLC map models: not drawn"); });
    }) && keys.size() == 1 && !models(keys[0]));
    host.no_models = false;
    // The quick map first, then that of the models, under the same key and a number.
    CHECK(until(120, models) && keys.size() == 2 && keys[1] == keys[0] + "#m1.1"); // .1: the cast that came with it
    // Money changes nothing on the ground: no other render.
    host.Put(island(2, "Grass"));
    CHECK(until(10, [&](const std::string&) { return host.ints["tlc.generation"] == 2; }) && keys.size() == 2);
    // Two other grounds in turn, the second while the first is drawn: the old map stays until the last
    // one is there, and the one in between is never shown.
    host.Put(island(2, "Clover"));
    CHECK(until(10, [&](const std::string&) { return host.ints["tlc.generation"] == 3; }));
    host.Put(island(2, "Concrete"));
    CHECK(until(10, [&](const std::string&) { return host.ints["tlc.generation"] == 4; }));
    const auto before = keys.size(); // 3 when the first one had the time to be drawn
    CHECK(before <= 3 && until(120, [&](const std::string&) { return keys.size() > before; }) && models(keys.back()));
    CHECK(std::ranges::count_if(keys, [&](const std::string& k) { return !models(k); }) == 1);
    // Destroyed while it draws: it stops, and says nothing more.
    host.Put(island(2, "Clover"));
    CHECK(until(10, [&](const std::string&) { return host.ints["tlc.generation"] == 5; }));
    const auto start = std::chrono::steady_clock::now();
    api->destroy(inst);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    std::printf("map thread: %zu keys, stopped in %lld ms\n", keys.size(), static_cast<long long>(ms.count()));
    CHECK(ms.count() < 10000);
}

} // namespace map_scene_test

void TestMapScene(const char* save_dir, const char* romfs, const char* out) {
    map_scene_test::TestStore();
    map_scene_test::TestCoasts();
    if (!romfs)
        return;
    const auto read = catalog_test::FolderReader(romfs);
    map_scene_test::TestReal(read, save_dir);
    if (save_dir)
        map_scene_test::TestGround(read, save_dir, out);
    map_scene_test::TestThread(romfs);
}
