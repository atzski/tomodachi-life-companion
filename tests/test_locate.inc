// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. Package F: a house or a thing shown on the
// map, and taps on what the models draw. Made-up islands, then the module on the player's own save and
// RomFS when given. No name is printed.

namespace locate_test {

using places_test::Placed;
using Hit = std::optional<std::size_t>;

bool Near(double a, double b) {
    return std::abs(a - b) < 1e-9;
}

void TestView() {
    // In the middle where there is room; at the corners the window stops at the border of the map.
    const auto middle = tlc::ViewOf({60, 40}, 3);
    CHECK(middle[0] == 3 && Near(middle[1], 60.5 / 120) && Near(middle[2], tlc::MapV(40.5)));
    for (const int x : {-5, 0, 119, 500})
        for (const int y : {-5, 0, 79, 500}) {
            const auto v = tlc::ViewOf({x, y}, 3);
            CHECK(Near(v[1], x < 60 ? 1 / 6. : 5 / 6.) && Near(v[2], y < 40 ? tlc::MapV(0) + 1 / 6. : tlc::MapV(80) - 1 / 6.));
        }
    const auto whole = tlc::ViewOf({0, 79}, 1);
    CHECK(Near(whole[1], 0.5) && Near(whole[2], 0.5));

    tlc::Island island;
    CHECK(tlc::CopiesOf(island, 1).empty());
    island.placed = std::vector{Placed(1, 10, 10), Placed(2, 20, 10), Placed(1, 5, 5)};
    CHECK((tlc::CopiesOf(island, 1) == std::vector<std::size_t>{0, 2}) && tlc::CopiesOf(island, 3).empty());
}

// What the models show there: after what stands right there, before the nearest.
void TestSeen() {
    tlc::Island island;
    island.placed = std::vector{Placed(taps_test::Shop, 10, 10),          // 0: cells 9 to 12
                                Placed(taps_test::Post, 10, 8),           // 1: just behind it
                                Placed(tlc::Murmur3("ObjWeed"), 30, 10),  // 2
                                Placed(taps_test::Unknown, 40, 10),       // 3
                                Placed(tlc::Murmur3("HouseOneRoom"), 50, 10)}; // 4
    island.residents = std::vector{taps_test::At(50, 10)};
    const auto at = [&](float x, float y, float tolerance, Hit seen) {
        return tlc::WhatIsAt(island, tlc::FootprintOf{taps_test::Footprint}, x, y, tolerance, seen);
    };
    CHECK(at(10.5f, 6.5f, 0, 0).object == Hit{0} && !at(10.5f, 6.5f, 0, {}).object); // the shop's roof
    CHECK(at(10.5f, 7.6f, 1, 0).object == Hit{0} && at(10.5f, 7.6f, 1, {}).object == Hit{1});
    CHECK(at(10.5f, 8.5f, 1, 0).object == Hit{1}); // right on the post
    CHECK(!at(30.5f, 6, 0, 2).object && !at(40.5f, 6, 0, 3).object && !at(10.5f, 6, 0, 99).object);
    const auto house = at(50.5f, 5, 0, 4); // above its marker
    CHECK(house.resident == Hit{0} && !house.object);
    const auto blind = tlc::WhatIsAt(island, static_cast<const tlc::Catalog*>(nullptr), 10.5f, 6.5f, 1, 0);
    CHECK(!blind.object && !blind.resident);
}

using cards_test::Stage;

// A locate that was accepted: nothing changes before the page has turned, then the view is asked for once.
void Arrives(Stage& s, const std::array<double, 3>& view) {
    const auto before = s.I("map.reset");
    const std::string from = s.host.page;
    int late = 0;
    CHECK(s.Until(4, [&] {
        CHECK(s.I("map.reset") == before && s.host.page == from);
        return s.I("nav.tab") == 0 && ++late > 3; // the host takes its time
    }));
    s.host.page = "ile";
    s.Tick();
    for (int i = 0; i < 30; ++i) {
        CHECK(s.I("map.reset") == before + 1);
        CHECK(Near(s.host.floats["map.zoom"], view[0]) && Near(s.host.floats["map.cx"], view[1]) &&
              Near(s.host.floats["map.cy"], view[2]));
        s.Tick(), s.Load();
    }
}

void TestModuleLocate(const std::filesystem::path& dir, const std::filesystem::path& romfs, const char* out) {
    const auto island = places_test::RealIsland(dir);
    const auto catalog = island ? tlc::Catalog::Load(places_test::RomReaderAt(romfs), island->language) : std::nullopt;
    CHECK(island && catalog && island->residents && island->placed);
    if (!island || !catalog || !island->residents || !island->placed)
        return;
    Stage s{dir, romfs, out};
    s.host.api.log = [](void* u, std::uint32_t, const char* m) {
        std::scoped_lock lock{FakeHost::Me(u).mutex};
        FakeHost::Me(u).log.emplace_back(m);
    };
    CHECK(s.Until(60, [&] { return s.I("ui.ready") == 1 && s.Has(s.T("tlc.map")); }));
    CHECK(s.I("map.reset") == 0 && !s.Act("locate_home") && !s.Act("locate_item")); // nothing is shown there

    // The house of a sheet.
    const auto& residents = *island->residents;
    const auto who = std::size_t(std::ranges::find_if(residents, [](const auto& r) { return r.house.has_value(); }) -
                                 residents.begin());
    CHECK(who < residents.size());
    if (who == residents.size())
        return;
    const auto sheet = [&](std::size_t i) {
        s.host.page = "habitants";
        s.Rest(3);
        s.Act("resident_open", std::int64_t(i));
        CHECK(s.Until(20, [&] { return s.I("sel.slot") == residents[i].slot && s.I("sel.fx") == 255; }));
        s.Rest();
    };
    sheet(who);
    CHECK(s.I("sel.has_house") == 1 && s.Act("locate_home"));
    const auto home = tlc::ViewOf(*residents[who].house, 3);
    Arrives(s, home);
    // A save must not take the player away from it.
    CHECK(s.NewSave([] {}));
    CHECK(s.I("map.reset") == 1 && Near(s.host.floats["map.cx"], home[1]) && Near(s.host.floats["map.cy"], home[2]));
    // Another tab before the page has turned: the map stays where it was.
    sheet(who);
    CHECK(s.Act("locate_home") && s.Act("tab", 3));
    s.Rest();
    CHECK(s.I("nav.tab") == 3);
    s.host.page = "objets";
    s.Rest();
    CHECK(s.Act("tab", 0) && s.Until(4, [&] { return s.I("nav.tab") == 0; }));
    s.host.page = "ile";
    s.Rest();
    CHECK(s.I("map.reset") == 1);

    // The things in stock that also stand on the island: their card has the button, the others' has not.
    const auto player = tlc::SaveContainer::Parse(s.files["Player.sav"]);
    const auto owned = player ? tlc::Owned(*player, &*catalog, tlc::ItemsShelf::MapObject) : std::nullopt;
    CHECK(owned.has_value());
    const auto shelf = [&] {
        s.host.page = "objets";
        s.Act("items_shelf", std::int64_t(tlc::ItemsShelf::MapObject));
        CHECK(s.Until(10, [&] { return s.I("inv.count") == std::int64_t(owned->size()) && s.I("inv.fx") == 255; }));
        s.Rest();
    };
    const auto open = [&](std::size_t i) {
        CHECK(s.Act("item_open", std::int64_t(i)));
        CHECK(s.Until(10, [&] { return s.I("inv.card_fx") == 255; }));
    };
    Hit one, several, none;
    for (std::size_t i = 0; owned && i < owned->size(); ++i) {
        CHECK((*owned)[i].actor != 0);
        const auto copies = tlc::CopiesOf(*island, (*owned)[i].actor).size();
        auto& kind = copies > 1 ? several : copies ? one : none;
        kind = kind ? kind : Hit{i};
    }
    std::printf("locate: %zu outdoor things in stock, one placed %d, several %d, none %d\n", owned ? owned->size() : 0,
                int(one.has_value()), int(several.has_value()), int(none.has_value()));
    if (none) {
        shelf();
        open(*none);
        CHECK(s.I("inv.can_locate") == 0 && s.I("inv.locate_live") == 0 && !s.Act("locate_item"));
    }
    if (const auto thing = several ? several : one) {
        const auto actor = (*owned)[*thing].actor;
        const auto copies = tlc::CopiesOf(*island, actor);
        for (std::size_t k = 0; k <= std::min<std::size_t>(copies.size(), 3); ++k) { // each in turn, then the first
            shelf();
            CHECK(!s.Act("locate_item")); // no card
            open(*thing);
            CHECK(s.I("inv.can_locate") == 1 && s.I("inv.locate_live") == 1);
            if (out && k == 0) {
                s.Save();
                std::ofstream{std::filesystem::path{out} / "locate_card.txt"} << s.T("inv.card") << '\n';
            }
            if (k == 0) { // closing: drawn, no longer taken
                s.Act("item_close");
                s.Tick();
                CHECK(s.I("inv.can_locate") == 1 && s.I("inv.locate_live") == 0 && !s.Act("locate_item"));
                s.Rest();
                open(*thing);
            }
            CHECK(s.Act("locate_item"));
            Arrives(s, tlc::ViewOf((*island->placed)[copies[k % copies.size()]].cell, 3));
        }
        // Taken away by the player: the button goes with the next save.
        shelf();
        open(*thing);
        const std::uint32_t weed = tlc::Murmur3("ObjWeed");
        auto& map = s.files["Map.sav"];
        std::uint8_t was[4], now[4];
        std::memcpy(was, &actor, 4), std::memcpy(now, &weed, 4);
        for (auto it = std::ranges::search(map, was).begin(); it != map.end();
             it = std::search(it, map.end(), std::begin(was), std::end(was)))
            it = std::copy(std::begin(now), std::end(now), it);
        CHECK(s.NewSave([] {}) && s.I("inv.can_locate") == 0 && !s.Act("locate_item"));
    }
    // The line of a minute: what is held by now. Scraped faces are the only thing this run does not have.
    const auto held = [&] {
        std::scoped_lock lock{s.host.mutex};
        std::string last;
        for (const auto& l : s.host.log)
            if (l.starts_with("TLC memory:"))
                last = l;
        return last;
    };
    std::size_t models = 0, ground = 0, words = 0, art = 0, icons = 0;
    CHECK(s.Until(150, [&] {
        return std::sscanf(held().c_str(),
                           "TLC memory: map models %zu KB, map art %zu KB, catalogue %zu KB, art %zu KB, icons %zu KB",
                           &models, &ground, &words, &art, &icons) == 5 &&
               models && ground && words && art && icons;
    }));
    std::puts(held().c_str());
}

// A tap on a roof that stands over the cells behind: once the map of models is on screen, what it shows.
void TestRoofs(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
    const auto island = places_test::RealIsland(dir);
    const auto read = places_test::RomReaderAt(romfs);
    const auto catalog = island ? tlc::Catalog::Load(read, island->language) : std::nullopt;
    const tlc::AstcDecoder eden{&EdenAstc, nullptr};
    const std::atomic<bool> stop{false};
    const auto ground = catalog ? tlc::RenderGround(*island, *catalog, read, eden, stop) : std::nullopt;
    CHECK(ground.has_value());
    if (!ground)
        return;
    int agree = 0, other = 0, roofs = 0;
    std::vector<std::pair<std::int64_t, tlc::MapHit>> taps; // widget pixels at zoom 1, what is seen there
    for (int y = 1; y < 800; y += 2) {
        for (int x = 1; x < 1200; x += 2) {
            const float cx = float(x) / 10, cy = float(tlc::MapRow(y / 800.));
            if (cy < 0 || cy >= 80)
                continue;
            const auto seen = ground->ObjectSeen(cx, cy);
            const auto right = tlc::WhatIsAt(*island, &*catalog, cx, cy);
            if (!seen || right.resident)
                continue;
            if (right.object) {
                (right.object == seen ? agree : other) += 1;
                continue;
            }
            const auto hit = tlc::WhatIsAt(*island, &*catalog, cx, cy, 0, seen);
            if (!hit.object && !hit.resident)
                continue; // a weed
            ++roofs;
            if (hit.object && roofs % 97 == 1)
                taps.push_back({std::int64_t(x) << 32 | y, hit});
        }
    }
    std::printf("roofs: %d places of 2 px seen out of any footprint, %d on their own cells, %d over another's\n", roofs,
                agree, other);
    CHECK(!taps.empty());
    Stage s{dir, romfs, nullptr};
    s.host.views = {{"@view_zoom:terrain", 1}, {"@view_pan_x:terrain", 0}, {"@view_pan_y:terrain", 0}};
    CHECK(s.Until(120, [&] { return s.T("tlc.map").find("#m") != std::string::npos && s.Has(s.T("tlc.map")); }));
    s.Rest();
    // Since 0.9.1 the marker of a house, and 8 pixels around, is the resident's (D34): it stands over the roofs behind.
    const auto homes = tlc::MarkerSpots(*island, &*ground, {});
    const auto marker = [&](std::int64_t at) { return tlc::living::HomeAt({}, homes, {}, double(at >> 32), double(std::int32_t(at)), 8); };
    const auto all = taps.size();
    std::vector<std::int64_t> marked;
    std::erase_if(taps, [&](const auto& t) { return marker(t.first) && (marked.push_back(t.first), true); });
    CHECK(taps.size() > all * 9 / 10);
    int right = 0;
    for (const auto& [at, hit] : taps) {
        CHECK(!s.Act("map_tap", at)); // a card: not felt
        s.Tick();
        char key[48];
        std::snprintf(key, sizeof key, "module:tlc:place:%08x", unsigned((*island->placed)[*hit.object].actor));
        right += s.T("map.card_next").starts_with(key);
    }
    std::printf("roofs: %zu taps, %d with the card of what is seen, %zu on a marker\n", taps.size(), right, marked.size());
    CHECK(right == int(taps.size()));
    s.Act("place_close", 0);
    s.Rest();
    // The host shows the map where the module asks, and says so: without it a visit ends, as if a finger had moved it.
    const auto follow = [&](int live) {
        return [&s, live, told = std::int64_t{-1}]() mutable {
            if (std::exchange(told, s.host.ints["map.reset"]) != s.host.ints["map.reset"] && s.host.floats.contains("map.zoom")) {
                const double zoom = s.host.floats["map.zoom"];
                s.host.views["@view_zoom:terrain"] = zoom;
                s.host.views["@view_pan_x:terrain"] = (s.host.floats["map.cx"] - .5 / zoom) * 1200;
                s.host.views["@view_pan_y:terrain"] = (s.host.floats["map.cy"] - .5 / zoom) * 800;
            }
            return s.host.ints["map.mii_live"] == live;
        };
    };
    for (const auto at : marked) {
        CHECK(s.Act("map_tap", at) && s.Until(5, follow(1)));
        s.Act("map_tap", std::int64_t{1190} << 32 | 790); // the sea: the map goes back where it was
        CHECK(s.Until(5, follow(0)));
        s.Until(1, [back = follow(0)]() mutable { return back(), false; });
    }
}

} // namespace locate_test

void TestLocate(const char* save_dir, const char* romfs, const char* out) {
    locate_test::TestView();
    locate_test::TestSeen();
    if (save_dir && romfs) {
        locate_test::TestModuleLocate(save_dir, romfs, out);
        locate_test::TestRoofs(save_dir, romfs);
    }
}
