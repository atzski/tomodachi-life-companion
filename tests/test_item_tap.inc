// SPDX-License-Identifier: GPL-3.0-or-later
// D2: the card of a thing on the page "Objets", through the module, on the real save and the user's
// game: a tile opens it in the order shown, the arrows step, the veil, an order, another category
// or another page close it; the order's button turns the game's orders (Common_Footer_00, Sort_*).
// No picture is written here unless `out` is given (outside the repository).

namespace item_tap_test {

void TestModuleCard(const std::filesystem::path& dir, const std::filesystem::path& romfs, const char* out) {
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
    const auto tick = [&] {
        host.ints.clear();
        host.texts.clear();
        api->sample(inst, &host.api);
    };
    host.page = "ile";
    CHECK(TickUntil(*api, inst, host, 10, [&] {
        load_all();
        return host.ints["ui.ready"] == 1;
    }));
    CHECK(!ext->on_action(inst, "item_open", 0)); // not on the page of things
    host.page = "objets";
    CHECK(ext->on_action(inst, "items_shelf", 0)); // foods: 6 on the real save (research/objets.md)
    const auto tiles = [&] {
        std::vector<std::string> keys;
        for (int i = 0; i < host.ints["inv.count"]; ++i)
            keys.push_back(host.texts["inv.t" + std::to_string(i)]);
        return keys;
    };
    CHECK(TickUntil(*api, inst, host, 10, [&] {
        load_all();
        return host.ints["inv.count"] == 6 && host.ints["inv.sort"] == 0 &&
               std::ranges::all_of(ShownPictures(host), [&](const std::string& n) { return pictures.contains(n); });
    }));
    const auto saved = tiles();
    CHECK(saved.size() == 6);
    // The order's button: the game's word for each order, the arrows of Common_ArrowPage_00.
    CHECK(pictures.contains("module:tlc:sort:0" + FrenchTag));
    for (int k = 0; k < int(tlc::ItemsSortCount); ++k) {
        Received pic;
        CHECK(ext->load_image(inst, &host.api, ("module:tlc:sort:" + std::to_string(k) + FrenchTag).c_str(), &pic, &Sink));
        CHECK(pic.w == std::uint32_t(tlc::SortButtonWidth) && pic.h == std::uint32_t(tlc::SortButtonHeight));
    }
    for (int k = 0; k < 2; ++k) {
        Received pic;
        CHECK(ext->load_image(inst, &host.api, ("module:tlc:arrow:" + std::to_string(k)).c_str(), &pic, &Sink));
        CHECK(pic.w == std::uint32_t(tlc::PageArrowWidth) && pic.h == std::uint32_t(tlc::PageArrowHeight));
    }
    for (const char* wrong : {"module:tlc:sort:7:6", "module:tlc:sort:0", "module:tlc:arrow:2", "module:tlc:card:", "module:tlc:card:zz",
                              "module:tlc:card:0123456789abcdef"}) {
        Received pic;
        CHECK(!ext->load_image(inst, &host.api, wrong, &pic, &Sink));
    }
    const auto plain = [&](const char* name) { // without its epoch (module.cpp, EpochTag)
        const auto key = host.texts[name];
        return key.substr(0, key.find('#'));
    };
    const auto card_of = [](const std::string& tile) { return "module:tlc:card:" + tile.substr(std::strlen("module:tlc:item:")); };
    // A tile opens its card: the veil at once, the card once its picture is here (its motion: test_cards.inc).
    CHECK(!ext->on_action(inst, "item_open", 6) && !ext->on_action(inst, "item_open", -1));
    CHECK(!ext->on_action(inst, "item_step", 1)); // nothing open
    CHECK(ext->on_action(inst, "item_open", 0));
    tick();
    CHECK(host.ints["inv.has_card"] == 1 && host.ints["inv.card_live"] == 1 && plain("inv.card_want") == card_of(saved[0]) &&
          !host.texts.contains("inv.card") && host.ints["inv.card_fx"] == 0);
    CHECK(!host.texts.contains("inv.arrow_left") && host.texts.contains("inv.arrow_right"));
    CHECK(plain("inv.card_next") == card_of(saved[1]));
    CHECK(TickUntil(*api, inst, host, 5, [&] {
        load_all();
        return host.ints["inv.card_fx"] == 255 && plain("inv.card") == card_of(saved[0]);
    }));
    const auto& card = pictures[host.texts["inv.card"]];
    CHECK(card.w == std::uint32_t(tlc::ItemCardWidth) && card.h == std::uint32_t(tlc::ItemCardHeight));
    if (out) { // width, height, then RGBA: the user's game, outside the repository
        for (const auto& [file, key] : {std::pair{"item_card.rgba", host.texts["inv.card"]},
                                        std::pair{"item_sort.rgba", "module:tlc:sort:0" + FrenchTag}}) {
            const auto& pic = pictures[key];
            std::ofstream f{std::filesystem::path{out} / file, std::ios::binary};
            f.write(reinterpret_cast<const char*>(&pic.w), 4).write(reinterpret_cast<const char*>(&pic.h), 4);
            f.write(reinterpret_cast<const char*>(pic.px.data()), std::streamsize(pic.px.size()));
        }
    }
    // The arrows, up to the ends of the list.
    CHECK(!ext->on_action(inst, "item_step", -1) && !ext->on_action(inst, "item_step", 2));
    for (std::size_t i = 1; i < saved.size(); ++i) {
        CHECK(ext->on_action(inst, "item_step", 1));
        tick();
        CHECK(plain("inv.card_want") == card_of(saved[i]) && plain("inv.card_prev") == card_of(saved[i - 1]));
        CHECK(host.ints["inv.card_fx"] == 255 && host.ints["inv.veil"] == 200);
        CHECK(TickUntil(*api, inst, host, 3, [&] {
            load_all();
            return plain("inv.card") == card_of(saved[i]) && host.ints["inv.body_fx"] == 255 &&
                   host.texts.contains("inv.arrow_right") == (i + 1 < saved.size());
        }));
        CHECK(host.texts.contains("inv.arrow_left") && host.ints["inv.card_dx"] == 0);
    }
    CHECK(!ext->on_action(inst, "item_step", 1));
    CHECK(ext->on_action(inst, "item_step", -1));
    // The veil closes it: the card goes out (Menu_ItemBookInfo_00 Out), and takes no tap meanwhile.
    const auto closes = [&] {
        tick();
        CHECK(host.ints["inv.card_live"] == 0 && !host.texts.contains("inv.card_want") && !host.texts.contains("inv.card_next"));
        CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["inv.has_card"] == 0; }));
        CHECK(!host.texts.contains("inv.card") && host.ints["inv.veil"] == 0);
    };
    CHECK(ext->on_action(inst, "item_close", 0));
    closes();
    // Another page, another category and another order close it.
    CHECK(ext->on_action(inst, "item_open", 2));
    host.page = "habitants";
    tick();
    host.page = "objets";
    tick();
    CHECK(host.ints["inv.has_card"] == 0);
    // C2: the category changes once its tiles have faded out (inv.fx), then they fade in.
    CHECK(ext->on_action(inst, "item_open", 2) && ext->on_action(inst, "items_shelf", 1));
    tick();
    CHECK(host.ints["inv.card_live"] == 0 && host.ints["inv.shelf"] == 0 && host.texts["shelf1.src"] == "module:tlc:shelf:1:off");
    CHECK(TickUntil(*api, inst, host, 1, [&] {
        return host.ints["inv.shelf"] == 1 && host.ints["inv.fx"] == tlc::fx::FxOpaque;
    }));
    CHECK(host.ints["inv.has_card"] == 0);
    CHECK(ext->on_action(inst, "items_shelf", 0));
    CHECK(TickUntil(*api, inst, host, 1, [&] {
        return host.ints["inv.shelf"] == 0 && host.ints["inv.fx"] == tlc::fx::FxOpaque;
    }));
    CHECK(ext->on_action(inst, "item_open", 2) && ext->on_action(inst, "items_sort", 0));
    tick();
    CHECK(host.ints["inv.card_live"] == 0 && host.ints["inv.sort"] == 1); // the word at once, the things once faded
    const auto turned = [&] {
        bool gone = false;
        return TickUntil(*api, inst, host, 1, [&] {
            gone |= host.ints["inv.fx"] < tlc::fx::FxOpaque;
            return gone && host.ints["inv.fx"] == tlc::fx::FxOpaque;
        });
    };
    CHECK(turned());
    // Each order shows the same things, and the card follows the order shown.
    auto sorted_saved = saved;
    std::ranges::sort(sorted_saved);
    for (int k = 1; k <= int(tlc::ItemsSortCount); ++k) {
        CHECK(host.ints["inv.sort"] == k % int(tlc::ItemsSortCount));
        auto shown = tiles();
        CHECK(shown.size() == saved.size());
        if (k % int(tlc::ItemsSortCount) == 0)
            CHECK(shown == saved);
        if (!shown.empty()) {
            CHECK(ext->on_action(inst, "item_open", std::int64_t(shown.size() - 1)));
            tick();
            CHECK(plain("inv.card_want") == card_of(shown.back()));
            CHECK(ext->on_action(inst, "item_close", 0));
        }
        std::ranges::sort(shown);
        CHECK(shown == sorted_saved);
        CHECK(ext->on_action(inst, "items_sort", 0));
        tick();
        CHECK(turned());
    }
    api->destroy(inst);
}

} // namespace item_tap_test

void TestItemTap(const char* save_dir, const char* romfs, const char* out) {
    if (save_dir && romfs)
        item_tap_test::TestModuleCard(save_dir, romfs, out);
}
