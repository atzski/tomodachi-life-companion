// SPDX-License-Identifier: GPL-3.0-or-later
// E: what a tap on the island's map finds (src/places.h), and the card of a placed object.
// Included by test_main.cpp. Synthetic data, then the player's own save and RomFS when given:
// nothing of the game is written here, and no name is printed.

namespace places_test {

constexpr std::uint16_t Full = 0x1FF, Centre = 1u << 4, East = 1u << 5, West = 1u << 3, North = 1u << 1,
                        South = 1u << 7;

tlc::PlacedObject Placed(std::uint32_t actor, int x, int y, std::optional<std::int32_t> rot = 0) {
    return {actor, {x, y}, rot, std::nullopt};
}

void TestSynthetic() {
    // Turns: 180 is unambiguous; a quarter turn takes both directions; unknown, all four.
    CHECK(tlc::TurnedFootprint(Centre | East, 0) == (Centre | East));
    CHECK(tlc::TurnedFootprint(Centre | East, 360) == (Centre | East));
    CHECK(tlc::TurnedFootprint(Centre | East, 180) == (Centre | West));
    CHECK(tlc::TurnedFootprint(Centre | East, -180) == (Centre | West));
    CHECK(tlc::TurnedFootprint(Centre | East, 90) == (Centre | North | South));
    CHECK(tlc::TurnedFootprint(Centre | East, 270) == (Centre | North | South));
    CHECK(tlc::TurnedFootprint(Centre | East, std::nullopt) == (Centre | East | West | North | South));
    CHECK(tlc::TurnedFootprint(Full, 90) == Full && tlc::TurnedFootprint(0, 180) == 0);
    CHECK(tlc::TurnedFootprint(0xFFFF, 0) == Full);

    const std::uint32_t big = 1, side = 2, unknown = 3, small = 4, nothing = 5;
    const tlc::FootprintOf footprint = [&](std::uint32_t actor) -> std::optional<std::uint16_t> {
        if (actor == big)
            return Full;
        if (actor == side)
            return std::uint16_t(Centre | East);
        if (actor == small || actor == tlc::Murmur3("ObjWeed"))
            return Centre;
        if (actor == nothing)
            return std::uint16_t(0); // a row without cells: its own cell
        return std::nullopt;
    };
    tlc::Island island;
    island.placed = std::vector<tlc::PlacedObject>{
        Placed(big, 10, 10),       // 0
        Placed(side, 20, 20),      // 1
        Placed(side, 30, 20, 180), // 2
        Placed(unknown, 40, 20),   // 3
        Placed(tlc::Murmur3("ObjWeed"), 50, 20), // 4
        Placed(small, 11, 10),     // 5: inside the big one's cells
        Placed(nothing, 70, 20),   // 6
        Placed(side, 0, 0),        // 7: at the corner of the map
    };
    using Hit = std::optional<std::size_t>;
    const auto at = [&](float x, float y) { return tlc::ObjectAt(island, footprint, x, y); };
    CHECK(at(10.5f, 10.5f) == Hit{0} && at(9.1f, 11.9f) == Hit{0} && at(10.5f, 9.0f) == Hit{0});
    CHECK(at(8.9f, 10.5f) == std::nullopt && at(10.5f, 12.0f) == std::nullopt);
    CHECK(at(11.5f, 10.5f) == Hit{5}); // two hold the cell: the nearest centre
    CHECK(at(20.5f, 20.5f) == Hit{1} && at(21.5f, 20.5f) == Hit{1} && at(19.5f, 20.5f) == std::nullopt);
    CHECK(at(29.5f, 20.5f) == Hit{2} && at(31.5f, 20.5f) == std::nullopt); // turned around
    CHECK(at(40.5f, 20.5f) == std::nullopt); // the game's tables do not know it
    CHECK(at(50.5f, 20.5f) == std::nullopt); // weeds are not drawn
    CHECK(at(70.5f, 20.5f) == Hit{6} && at(71.5f, 20.5f) == std::nullopt);
    CHECK(at(0.5f, 0.5f) == Hit{7} && at(1.5f, 0.5f) == Hit{7});
    CHECK(at(-0.5f, 0.5f) == std::nullopt && at(120.f, 5.f) == std::nullopt && at(5.f, 80.f) == std::nullopt);
    CHECK(at(std::nanf(""), 5.f) == std::nullopt && at(5.f, INFINITY) == std::nullopt);
    CHECK(tlc::ObjectAt(island, tlc::FootprintOf{}, 10.5f, 10.5f) == std::nullopt);
    CHECK(tlc::ObjectAt(tlc::Island{}, footprint, 10.5f, 10.5f) == std::nullopt);

    // A house first: its resident, never the object under it; beside it, the object.
    tlc::Resident r{};
    r.name = "Habitant";
    r.house = tlc::Position{60, 40};
    island.residents = std::vector<tlc::Resident>{r};
    island.placed->push_back(Placed(big, 60, 40));   // 8: under the house
    island.placed->push_back(Placed(small, 63, 40)); // 9: beside it
    for (const auto& [x, y] : {std::pair{60.5f, 40.5f}, std::pair{59.1f, 41.9f}, std::pair{61.9f, 39.1f}}) {
        const auto hit = tlc::WhatIsAt(island, footprint, x, y);
        CHECK(hit.resident == Hit{0} && !hit.object);
    }
    const auto beside = tlc::WhatIsAt(island, footprint, 63.5f, 40.5f);
    CHECK(!beside.resident && beside.object == Hit{9});
    const auto sea = tlc::WhatIsAt(island, footprint, 100.5f, 70.5f);
    CHECK(!sea.resident && !sea.object);
    const auto blind = tlc::WhatIsAt(island, static_cast<const tlc::Catalog*>(nullptr), 63.5f, 40.5f);
    CHECK(!blind.resident && !blind.object); // no tables yet: only the houses answer
}

std::optional<tlc::Island> RealIsland(const std::filesystem::path& dir) {
    const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
    const auto p = tlc::SaveContainer::Parse(files[0]), m = tlc::SaveContainer::Parse(files[1]),
               a = tlc::SaveContainer::Parse(files[2]);
    if (!p || !m || !a)
        return std::nullopt;
    return tlc::DecodeIsland(&*p, &*m, &*a);
}

tlc::CatalogReader RomReaderAt(const std::filesystem::path& romfs) {
    return [romfs](const std::string& path) -> std::optional<tlc::ByteVector> {
        std::string_view name = path;
        if (name.starts_with("base:"))
            name.remove_prefix(5);
        if (!std::filesystem::is_regular_file(romfs / name))
            return std::nullopt;
        return Slurp(romfs / name);
    };
}

void TestReal(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
    const auto island = RealIsland(dir);
    CHECK(island && island->placed);
    if (!island || !island->placed)
        return;
    const auto read = RomReaderAt(romfs);
    const auto catalog = tlc::Catalog::Load(read, island->language);
    CHECK(catalog.has_value());
    if (!catalog)
        return;
    // Every object the tables know is found on its own cell (itself, or one nearer that shares it).
    int known = 0, found = 0, named = 0, described = 0, iconed = 0;
    const tlc::PlacedObject* example = nullptr;
    for (const auto& o : *island->placed) {
        const auto facts = tlc::PlaceOf(*catalog, o.actor);
        if (!facts || o.actor == tlc::Murmur3("ObjWeed"))
            continue;
        ++known;
        named += facts->name.has_value();
        described += facts->caption.has_value();
        iconed += !facts->icon.empty();
        const auto hit = tlc::ObjectAt(*island, *catalog, float(o.cell.x) + 0.5f, float(o.cell.y) + 0.5f);
        found += hit.has_value();
        if (hit && (*island->placed)[*hit].actor == o.actor && facts->name && !example)
            example = &o;
    }
    CHECK(known > 0 && found == known && named > 0 && example);
    std::printf("real places: %d known objects, %d found by a tap on their cell, %d named, %d described, %d with an icon\n",
                known, found, named, described, iconed);
    // A tap on a house gives its resident, never the object.
    for (std::size_t i = 0; island->residents && i < island->residents->size(); ++i) {
        const auto& h = (*island->residents)[i].house;
        if (!h)
            continue;
        const auto hit = tlc::WhatIsAt(*island, &*catalog, float(h->x) + 0.5f, float(h->y) + 0.5f);
        CHECK(hit.resident.has_value() && !hit.object);
    }
    // The card, with and without the icon.
    const auto art = tlc::GameArt::Load([&](const std::string& p) { return read(p); });
    CHECK(art != nullptr);
    if (art && example) {
        const auto facts = tlc::PlaceOf(*catalog, example->actor);
        const tlc::IconSource icons = [&](const std::string& path, int side) -> std::shared_ptr<const tlc::Picture> {
            auto pic = tlc::IconPicture(read, path, {&EdenAstc, nullptr}, side);
            return pic ? std::make_shared<const tlc::Picture>(std::move(*pic)) : nullptr;
        };
        for (const auto& source : {icons, tlc::IconSource{}}) {
            const auto card = art->PlaceCard(facts->name, facts->caption, facts->icon, source);
            CHECK(card.width == std::uint32_t(tlc::PlaceCardWidth) && card.height == std::uint32_t(tlc::PlaceCardHeight) &&
                  card.rgba.size() == std::size_t(card.width) * card.height * 4);
        }
        const auto bare = art->PlaceCard(std::nullopt, std::nullopt, "", {});
        CHECK(bare.width == std::uint32_t(tlc::PlaceCardWidth) && bare.height == std::uint32_t(tlc::PlaceCardHeight));
    }
}

// Through the module: a tap off the houses opens the card under the veil, with the sheet's fade;
// the veil, another page or a house close or skip it.
void TestModuleCard(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
    const auto island = RealIsland(dir);
    const auto catalog = island ? tlc::Catalog::Load(RomReaderAt(romfs), island->language) : std::nullopt;
    CHECK(island && catalog);
    if (!island || !catalog || !island->placed)
        return;
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    const auto* save = eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH);
    FakeHost host;
    host.UseRomfs(romfs);
    host.Put({{"Player.sav", Slurp(dir / "Player.sav")},
              {"Mii.sav", Slurp(dir / "Mii.sav")},
              {"Map.sav", Slurp(dir / "Map.sav")}});
    void* inst = api->create(&host.api, "{}");
    save->configure(inst, &host.save);
    EdenDsmodHostExtensions base{};
    base.struct_size = sizeof base;
    base.decode_astc = &EdenAstc;
    ext->configure(inst, &base);
    std::map<std::string, Received> pictures;
    const auto load_all = [&] {
        for (const auto& name : ShownPictures(host)) {
            if (name.empty() || pictures.contains(name))
                continue;
            Received pic;
            if (ext->load_image(inst, &host.api, name.c_str(), &pic, &Sink))
                pictures[name] = std::move(pic);
        }
    };
    host.page = "ile";
    CHECK(TickUntil(*api, inst, host, 40, [&] {
        load_all();
        return host.ints["ui.ready"] == 1 && pictures.contains(host.texts["tlc.map"]) &&
               host.Logged("TLC catalogue read"); // the tables, which may come after the map
    }));
    const auto tick = [&] {
        host.ints.clear();
        host.texts.clear();
        api->sample(inst, &host.api);
    };
    (void)TickUntil(*api, inst, host, 1, [&] { load_all(); return false; }); // the map on screen: PictureSettle (module.cpp)
    tick();
    const double zoom = host.floats["map.zoom"];
    const auto pan = [&](double centre, double size) {
        return std::clamp((centre - 0.5 / zoom) * size, 0.0, size * (1 - 1 / zoom));
    };
    const double pan_x = pan(host.floats["map.cx"], 1200), pan_y = pan(host.floats["map.cy"], 800);
    host.views = {{"@view_zoom:terrain", zoom}, {"@view_pan_x:terrain", pan_x}, {"@view_pan_y:terrain", pan_y}};
    tick();
    const auto widget = [&](double cell_x, double cell_y) {
        return std::pair{std::int64_t(std::lround((cell_x / tlc::MapWidth * 1200 - pan_x) * zoom)),
                         std::int64_t(std::lround((tlc::MapV(cell_y) * 800 - pan_y) * zoom))};
    };
    const auto tap = [&](std::pair<std::int64_t, std::int64_t> at) {
        return ext->on_action(inst, "map_tap", at.first << 32 | (at.second & 0xFFFFFFFF));
    };
    // An object on screen, off the houses, that the tables name.
    std::optional<std::pair<std::int64_t, std::int64_t>> spot;
    for (const auto& o : *island->placed) {
        const double cx = o.cell.x + 0.5, cy = o.cell.y + 0.5;
        const auto at = widget(cx, cy);
        const auto hit = tlc::WhatIsAt(*island, &*catalog, float(cx), float(cy));
        const auto facts = hit.object ? tlc::PlaceOf(*catalog, (*island->placed)[*hit.object].actor) : std::nullopt;
        if (at.first >= 0 && at.second >= 0 && at.first < 1200 && at.second < 800 && facts && facts->name) {
            spot = at;
            break;
        }
    }
    CHECK(spot.has_value());
    if (spot) {
        CHECK(!tap(*spot)); // a card: not felt
        tick();
        const auto key = host.texts["map.card_next"];
        CHECK(key.starts_with("module:tlc:place:") && host.ints["map.has_card"] == 0 && !host.texts.contains("map.card"));
        CHECK(host.ints["map.card_fx"] == 0 && host.ints["map.veil"] == 0);
        CHECK(std::ranges::count(ShownPictures(host), key) == 1); // asked for before it is shown
        CHECK(TickUntil(*api, inst, host, 5, [&] {
            load_all();
            return host.ints["map.has_card"] == 1 && host.texts["map.card"] == key;
        }));
        const auto& card = pictures[key];
        CHECK(card.w == std::uint32_t(tlc::PlaceCardWidth) && card.h == std::uint32_t(tlc::PlaceCardHeight));
        CHECK(TickUntil(*api, inst, host, 2, [&] { return host.ints["map.card_fx"] == 255; }));
        CHECK(host.ints["map.veil"] == 200 && host.ints["map.card_s"] == 1000 && host.ints["map.card_live"] == 1);
        CHECK(ext->on_action(inst, "place_close", 0));
        CHECK(!ext->on_action(inst, "place_close", 0)); // already closing
        tick();
        CHECK(host.ints["map.has_card"] == 1 && host.ints["map.card_live"] == 0 && host.texts["map.card"] == key);
        CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["map.has_card"] == 0; }));
        CHECK(!host.texts.contains("map.card") && host.ints["map.veil"] == 0);
        // Another page closes it.
        CHECK(!tap(*spot)); // a card: not felt
        tick();
        CHECK(host.texts.contains("map.card") || host.texts.contains("map.card_next"));
        host.page = "objets";
        tick();
        host.page = "ile";
        tick();
        CHECK(host.ints["map.has_card"] == 0 && !host.texts.contains("map.card"));
    }
    // A house still opens its resident's sheet, and no card.
    for (std::size_t i = 0; island->residents && i < island->residents->size(); ++i) {
        const auto& h = (*island->residents)[i].house;
        if (!h)
            continue;
        const auto at = widget(h->x + 0.5, h->y + 0.5);
        if (at.first < 0 || at.second < 0 || at.first >= 1200 || at.second >= 800)
            continue;
        CHECK(tap(at));
        tick();
        CHECK(!host.texts.contains("map.card") && !host.texts.contains("map.card_next"));
        CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == 1; })); // C2: after the fade out
        break;
    }
    for (const char* wrong : {"module:tlc:place:", "module:tlc:place:12", "module:tlc:place:ffffffff",
                              "module:tlc:place:0000000g", "module:tlc:place:000000000"}) {
        Received pic;
        CHECK(!ext->load_image(inst, &host.api, wrong, &pic, &Sink));
    }
    api->destroy(inst);
}

// Every object of the island has a picture: where it comes from, and the few that have none. `out`: lieux.ppm, the
// cards of what stands on the player's map (never in the repository).
void TestPictures(const char* save_dir, const char* romfs, const char* out) {
    const std::filesystem::path dir{save_dir};
    const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
    const auto player = tlc::SaveContainer::Parse(files[0]), mii = tlc::SaveContainer::Parse(files[1]), map = tlc::SaveContainer::Parse(files[2]);
    const auto read = catalog_test::FolderReader(romfs);
    const auto catalog = tlc::Catalog::Load(read, "EUfr");
    const tlc::AstcDecoder astc{&EdenAstc, nullptr};
    if (!player || !mii || !map || !catalog)
        return CHECK(false);
    const auto island = tlc::DecodeIsland(&*player, &*mii, &*map);
    std::set<std::uint32_t> here;
    for (const auto& o : *island.placed)
        here.insert(o.actor);
    const auto art = tlc::GameArt::Load(read, nullptr, tlc::Lang::EUfr);
    CHECK(art != nullptr);
    std::array<int, 3> by{};
    std::vector<tlc::Picture> cards;
    std::string none;
    for (const auto& item : catalog->Items()) {
        if (item.shelf != tlc::Shelf::MapObject)
            continue;
        const auto path = tlc::IconPath(item);
        tlc::PictureFrom from{};
        const auto picture = path ? tlc::ThingPicture(*path, &*catalog, read, astc, 64, &from) : std::nullopt;
        if (!picture) {
            none += " " + item.key;
            // Only what the island never shows by itself: parts, and what waits for a creation of the player.
            CHECK(!here.contains(item.hash) && (!item.name || item.key.find("Ugc") != std::string::npos));
            continue;
        }
        ++by[std::size_t(from)];
        bool seen = false;
        for (std::size_t i = 3; i < picture->rgba.size(); i += 4)
            seen = seen || picture->rgba[i] > 200;
        CHECK(seen);
        if (from != tlc::PictureFrom::Icon && (item.name || here.contains(item.hash)))
            std::printf("  picture of %s: %s\n", item.key.c_str(), from == tlc::PictureFrom::Large ? "large icon" : "model");
        if (item.key == "FacilityFountainPark")
            CHECK(from == tlc::PictureFrom::Large);
        if (item.key == "HouseOneRoom" || item.key.starts_with("ObjSignboardTutorial"))
            CHECK(from == tlc::PictureFrom::Model);
        if (out && art && here.contains(item.hash)) {
            const auto facts = tlc::PlaceOf(*catalog, item.hash);
            cards.push_back(art->PlaceCard(facts->name, facts->caption, facts->icon, [&](const std::string& p, int side) {
                auto pic = tlc::ThingPicture(p, &*catalog, read, astc, side);
                return pic ? std::make_shared<const tlc::Picture>(std::move(*pic)) : nullptr;
            }));
        }
    }
    std::printf("pictures of the island's objects: %d icons, %d large, %d models; none:%s\n", by[0], by[1], by[2], none.c_str());
    if (!art)
        return;
    const auto bare = art->PlaceCard("Nom", "Texte", "", {}); // without a picture: no window
    CHECK(bare.rgba[(std::size_t(280) * bare.width + 200) * 4] == 255 && bare.rgba[(std::size_t(280) * bare.width + 200) * 4 + 3] == 255);
    if (!out || cards.empty())
        return;
    cards.push_back(bare);
    constexpr std::size_t Across = 3;
    const std::size_t w = cards[0].width, h = cards[0].height, wide = Across * w / 2, high = (cards.size() + Across - 1) / Across * h / 2;
    std::ofstream file(std::filesystem::path{out} / "lieux.ppm", std::ios::binary);
    file << "P6\n" << wide << " " << high << "\n255\n";
    for (std::size_t y = 0; y < high; ++y)
        for (std::size_t x = 0; x < wide; ++x) {
            const auto n = y / (h / 2) * Across + x / (w / 2);
            const std::uint8_t back[3]{150, 196, 150};
            for (std::size_t c = 0; c < 3; ++c) {
                int sum = 0;
                for (std::size_t k = 0; k < 4; ++k) {
                    const auto* p = n < cards.size() ? &cards[n].rgba[((y % (h / 2) * 2 + k / 2) * w + x % (w / 2) * 2 + k % 2) * 4] : nullptr;
                    sum += p ? (p[c] * p[3] + back[c] * (255 - p[3])) / 255 : back[c];
                }
                file.put(char(sum / 4));
            }
        }
}

} // namespace places_test

void TestPlaces(const char* save_dir, const char* romfs, const char* out = nullptr) {
    places_test::TestSynthetic();
    if (save_dir && romfs) {
        places_test::TestReal(save_dir, romfs);
        places_test::TestModuleCard(save_dir, romfs);
        places_test::TestPictures(save_dir, romfs, out);
    }
}
