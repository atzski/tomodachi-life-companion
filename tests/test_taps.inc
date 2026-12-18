// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. Package E: taps near a thing. Made-up
// islands, then the module on the player's own save and RomFS when given. No name is printed.

namespace taps_test {

using places_test::Placed;
using Hit = std::optional<std::size_t>;

constexpr std::uint32_t Shop = 1, Post = 2, Unknown = 3;

std::optional<std::uint16_t> Footprint(std::uint32_t actor) {
    if (actor == Shop)
        return places_test::Full;
    if (actor == Post || actor == tlc::Murmur3("ObjWeed"))
        return places_test::Centre;
    return std::nullopt;
}

tlc::Resident At(int x, int y) {
    tlc::Resident r{};
    r.house = tlc::Position{x, y};
    return r;
}

void TestTolerance() {
    tlc::Island island;
    island.placed = std::vector<tlc::PlacedObject>{
        Placed(Shop, 10, 10),                    // 0: cells 9 to 12
        Placed(Shop, 14, 10),                    // 1: cells 13 to 16
        Placed(Post, 30, 10),                    // 2
        Placed(tlc::Murmur3("ObjWeed"), 40, 10), // 3
        Placed(Unknown, 50, 10),                 // 4
        Placed(Shop, 0, 30),                     // 5: half out of the map
        Placed(Shop, 62, 10),                    // 6: cells 61 to 64
        Placed(Post, 12, 12),                    // 7: touches the corner of 0
    };
    const auto at = [&](float x, float y, float tolerance) {
        return tlc::WhatIsAt(island, tlc::FootprintOf{Footprint}, x, y, tolerance);
    };
    const auto object = [&](float x, float y, float tolerance) {
        const auto hit = at(x, y, tolerance);
        CHECK(!hit.resident);
        return hit.object;
    };
    CHECK(object(10.5f, 8.55f, 0.6f) == Hit{0} && !object(10.5f, 8.55f, 0) && !object(10.5f, 8.55f, 0.4f));
    CHECK(object(8.5f, 8.5f, 0.75f) == Hit{0} && !object(8.5f, 8.5f, 0.7f)); // a corner: the real distance
    CHECK(object(12.4f, 10.5f, 1) == Hit{0} && object(12.6f, 10.5f, 1) == Hit{1}); // the nearer edge
    CHECK(object(12.1f, 12.1f, 1) == Hit{7}); // right on it, whatever is near
    CHECK(object(12.25f, 11.5f, 1) == Hit{0}); // 0 at 0.25, 7 at 0.5, 1 at 0.75
    CHECK(!object(40.5f, 10.5f, 1) && !object(50.5f, 10.5f, 1) && !object(51.2f, 10.5f, 1));
    CHECK(object(31.5f, 10.5f, 1) == Hit{2} && !object(32.1f, 10.5f, 1));
    // The borders of the map, and what is not a place.
    CHECK(object(2.5f, 30.5f, 1) == Hit{5} && object(0, 28.5f, 1) == Hit{5} && !object(119.9f, 79.9f, 1));
    for (const float bad : {std::nanf(""), INFINITY, -INFINITY}) {
        CHECK(!object(bad, 10.5f, 1) && !object(10.5f, bad, 1));
        CHECK(!object(12.4f, 10.5f, bad) && object(10.5f, 10.5f, bad) == Hit{0});
    }
    CHECK(!object(12.4f, 10.5f, -1));

    // A house and an object together: the nearer edge, then the nearer centre, then the house.
    island.residents = std::vector<tlc::Resident>{At(58, 10), At(34, 10), At(80, 10), tlc::Resident{}};
    const auto house = at(60.25f, 10.5f, 1); // cells 57 to 60, the shop's from 61
    CHECK(house.resident == Hit{0} && !house.object);
    CHECK(object(60.75f, 10.5f, 1) == Hit{6});
    CHECK(at(60.5f, 10.5f, 1).resident == Hit{0}); // the same edge, the same centre
    CHECK(object(32.f, 10.5f, 1) == Hit{2}); // as far from both edges: the post's centre is nearer
    CHECK(at(80.5f, 12.8f, 1).resident == Hit{2} && !at(80.5f, 12.8f, 0.5f).resident);
    // A tap right on an object is never a house's, nor the other way round.
    CHECK(object(61.1f, 10.5f, 1) == Hit{6} && at(59.9f, 10.5f, 1).resident == Hit{0});
    // Without the game's tables, only what is right there.
    const auto blind = tlc::WhatIsAt(island, static_cast<const tlc::Catalog*>(nullptr), 60.25f, 10.5f, 1);
    CHECK(!blind.resident && !blind.object);
    CHECK(tlc::WhatIsAt(island, static_cast<const tlc::Catalog*>(nullptr), 58.5f, 10.5f, 1).resident == Hit{0});
    CHECK(!tlc::WhatIsAt(tlc::Island{}, tlc::FootprintOf{Footprint}, 5, 5, 1).object);
}

// The seven taps the log of 0.6.0 shows refused, as distances from the first of the four shops they
// fell beside, at zoom 2: 1 to 9 px outside a building.
void TestRefused() {
    tlc::Island island;
    for (const int dx : {0, 4, 18, 22})
        island.placed ? island.placed->push_back(Placed(Shop, 40 + dx, 40))
                      : void(island.placed = std::vector{Placed(Shop, 40 + dx, 40)});
    island.placed->push_back(Placed(tlc::Murmur3("ObjWeed"), 42, 38));
    const struct {
        float dx, dy;
        std::size_t shop;
    } taps[]{{2.5f, -1.9f, 1}, {0, 1.55f, 0}, {1.8f, -0.3f, 0}, {2.1f, -0.5f, 1},
             {23.85f, 0, 3},   {19.7f, -0.9f, 2}, {19.95f, 0.8f, 2}};
    for (const auto& t : taps) {
        const float x = 40.5f + t.dx, y = 40.5f + t.dy;
        CHECK(tlc::WhatIsAt(island, tlc::FootprintOf{Footprint}, x, y, 0.6f).object == Hit{t.shop});
        CHECK(!tlc::WhatIsAt(island, tlc::FootprintOf{Footprint}, x, y).object);
    }
}

// Through the module, at the zoom the host tells: beside a thing the tap takes it, further it is refused.
void TestModuleTaps(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
    const auto island = places_test::RealIsland(dir);
    const auto catalog = island ? tlc::Catalog::Load(places_test::RomReaderAt(romfs), island->language) : std::nullopt;
    CHECK(island && catalog);
    if (!island || !catalog)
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
    std::set<std::string> seen;
    host.no_models = true; // footprints only: under a roof of the models, what is far by its cells is not
    host.page = "ile";
    const auto load_all = [&] {
        for (const auto& name : ShownPictures(host)) {
            Received pic;
            if (!name.empty() && !seen.contains(name) && ext->load_image(inst, &host.api, name.c_str(), &pic, &Sink))
                seen.insert(name);
        }
    };
    CHECK(TickUntil(*api, inst, host, 40, [&] { // the map drawn, and the game's tables read
        load_all();
        return host.ints["ui.ready"] == 1 && seen.contains(host.texts["tlc.map"]) && host.Logged("TLC catalogue read");
    }));
    (void)TickUntil(*api, inst, host, 1, [&] { load_all(); return false; }); // the map on screen: PictureSettle (module.cpp)
    for (const double zoom : {1.0, 2.0, 3.0}) {
        const double reach = std::min(1.0, 12 / (10 * zoom)), px = 10 * zoom; // 1200 px for 120 cells
        int near = 0, far = 0, right = 0;
        for (int step = 0; step < 4000 && (near < 12 || far < 12); ++step) {
            // Our own walk over the widget, the view in a corner of the map then in the other.
            const double pan_x = step % 2 ? 1200 * (1 - 1 / zoom) : 0, pan_y = step % 2 ? 800 * (1 - 1 / zoom) : 0;
            const std::int64_t wx = step * 37 % 1200, wy = step * 91 % 800;
            const float x = float((pan_x + wx / zoom) / 10), y = float(tlc::MapRow((pan_y + wy / zoom) / 800));
            const auto exact = tlc::WhatIsAt(*island, &*catalog, x, y);
            if (exact.resident || exact.object)
                continue;
            // Clear of the limit, so that no rounding decides.
            const auto inside = tlc::WhatIsAt(*island, &*catalog, x, y, float(reach - 0.5 / px));
            const auto outside = tlc::WhatIsAt(*island, &*catalog, x, y, float(reach + 0.5 / px));
            const bool is_near = inside.object.has_value(), is_far = !outside.object && !outside.resident;
            if ((!is_near && !is_far) || (is_near ? near : far) >= 12)
                continue;
            host.views = {{"@view_zoom:terrain", zoom}, {"@view_pan_x:terrain", pan_x}, {"@view_pan_y:terrain", pan_y}};
            host.texts.clear();
            api->sample(inst, &host.api);
            CHECK(MapOpens(*api, *ext, inst, host, wx << 32 | wy) == is_near);
            (is_near ? near : far) += 1;
            if (!is_near)
                continue;
            host.texts.clear();
            api->sample(inst, &host.api);
            char key[48];
            std::snprintf(key, sizeof key, "module:tlc:place:%08x", unsigned((*island->placed)[*inside.object].actor));
            right += host.texts["map.card_next"].starts_with(key); // asked for; shown once its picture is there
            host.page = "objets"; // another page shuts the card at once
            api->sample(inst, &host.api);
            host.page = "ile";
            api->sample(inst, &host.api);
        }
        std::printf("taps at zoom %.0f: %d beside a thing, %d with its card, %d far from all\n", zoom, near, right, far);
        CHECK(near > 0 && far > 0 && right == near);
    }
    api->destroy(inst);
}

} // namespace taps_test

void TestTaps(const char* save_dir, const char* romfs, const char*) {
    taps_test::TestTolerance();
    taps_test::TestRefused();
    if (save_dir && romfs)
        taps_test::TestModuleTaps(save_dir, romfs);
}
