// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. B2: a tap on a piece of the outfit
// shows its name in a balloon (sel.piece, sel.has_piece) and changes nothing else. Made-up values
// only; with a save and the game's files, the module is driven as the host does.

void TestPieceTap(const char* save_dir, const char* romfs, const char* out) {
    using tlc::OutfitPieceAt;
    // The zone of the manifest (canvas 897, 454, 319 x 124) holds every icon and its margin.
    static_assert(tlc::PieceZoneLeft + 300 == 897 && tlc::PieceZoneTop + 8 == 454);
    static_assert(tlc::PieceBubbleWidth == 319 && tlc::PieceBubbleHeight == 76);
    static_assert(OutfitPieceAt(1, tlc::OutfitLeft + 150, tlc::OutfitTop + 62) == 0); // usable at compile time
    for (std::size_t n = 1; n <= 6; ++n) {
        for (std::size_t i = 0; i < n; ++i) {
            const auto a = tlc::OutfitIconRect(n, i);
            CHECK(a.x - 5 >= tlc::PieceZoneLeft && a.x + a.side + 5 <= tlc::PieceZoneLeft + 319);
            CHECK(a.y - 5 >= tlc::PieceZoneTop - 5 && a.y + a.side + 5 <= tlc::PieceZoneTop + 124 + 5);
            CHECK(OutfitPieceAt(n, a.x + a.side / 2, a.y + a.side / 2) == i);           // the middle
            CHECK(OutfitPieceAt(n, a.x, a.y) == i && OutfitPieceAt(n, a.x + a.side - 1, a.y + a.side - 1) == i);
            CHECK(OutfitPieceAt(n, a.x - 5, a.y) == i && OutfitPieceAt(n, a.x + a.side + 4, a.y) == i); // half the gap
        }
        // The corners of the zone: no piece.
        CHECK(OutfitPieceAt(n, tlc::PieceZoneLeft, tlc::PieceZoneTop) == SIZE_MAX);
        CHECK(OutfitPieceAt(n, tlc::PieceZoneLeft + 318, tlc::PieceZoneTop + 123) == SIZE_MAX);
    }
    // Nothing worn, or nothing known: nothing to tap. Past 6 pieces, only the 6 drawn.
    CHECK(OutfitPieceAt(0, tlc::OutfitLeft + 150, tlc::OutfitTop + 62) == SIZE_MAX);
    const auto sixth = tlc::OutfitIconRect(6, 5);
    CHECK(OutfitPieceAt(9, sixth.x + 1, sixth.y + 1) == 5);
    CHECK(OutfitPieceAt(1, tlc::OutfitLeft + 2, tlc::OutfitTop + 62) == SIZE_MAX); // left of the one icon

    // The module without a sheet open: refused, nothing published.
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    const auto* save = eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH);
    CHECK(api && ext && save);
    if (!api || !ext || !save)
        return;
    {
        FakeHost host;
        void* inst = api->create(&host.api, "{}");
        save->configure(inst, &host.save);
        host.Put(SyntheticSave(1234));
        CHECK(TickUntil(*api, inst, host, 8, [&] { return host.ints["tlc.ready"] == 1; }));
        CHECK(!ext->on_action(inst, "sheet_piece", 0) && !ext->on_action(inst, "sheet_piece", -1));
        CHECK(host.ints["sel.has_piece"] == 0 && !host.texts.contains("sel.piece"));
        api->destroy(inst);
    }

    if (!save_dir || !romfs)
        return;
    const std::filesystem::path dir{save_dir};
    // The balloon alone: its size, a name in it, and "Nom indisponible" for a piece with no word.
    {
        const auto read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
            auto data = Slurp(std::filesystem::path{romfs} / path);
            return data.empty() ? std::nullopt : std::optional{tlc::ByteVector(data.begin(), data.end())};
        };
        const auto art = tlc::GameArt::Load(read);
        CHECK(art != nullptr);
        if (art) {
            const auto named = art->PieceBubble(std::string("Abc")), unknown = art->PieceBubble(std::nullopt);
            CHECK(named.width == tlc::PieceBubbleWidth && named.height == tlc::PieceBubbleHeight);
            CHECK(named.rgba.size() == std::size_t(named.width) * named.height * 4 && named.rgba != unknown.rgba);
            CHECK(named.rgba[(38 * std::size_t(named.width) + 20) * 4 + 3] > 200); // the balloon is opaque inside
            CHECK(named.rgba[3] == 0);                                             // the corner is not
        }
    }

    // The real module: each piece of each outfit gives its own balloon; the same piece again, a tap
    // beside the icons, another resident and the end of the sheet close it. The sheet stays.
    FakeHost host;
    host.UseRomfs(romfs);
    host.Put({{"Player.sav", Slurp(dir / "Player.sav")}, {"Mii.sav", Slurp(dir / "Mii.sav")}, {"Map.sav", Slurp(dir / "Map.sav")}});
    void* inst = api->create(&host.api, "{}");
    save->configure(inst, &host.save);
    EdenDsmodHostExtensions base{};
    base.struct_size = sizeof base;
    base.decode_astc = &EdenAstc;
    ext->configure(inst, &base);
    std::map<std::string, Received> pictures;
    const auto load_all = [&] {
        for (const auto& name : ShownPictures(host)) {
            if (pictures.contains(name))
                continue;
            Received pic;
            CHECK(ext->load_image(inst, &host.api, name.c_str(), &pic, &Sink));
            pictures[name] = std::move(pic);
        }
    };
    std::vector<std::size_t> worn; // pieces of each resident, as decoded
    {
        const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
        const auto p = tlc::SaveContainer::Parse(files[0]), m = tlc::SaveContainer::Parse(files[1]),
                   a = tlc::SaveContainer::Parse(files[2]);
        if (p && m && a)
            for (const auto& r : tlc::DecodeIsland(&*p, &*m, &*a).residents.value_or(std::vector<tlc::Resident>{}))
                worn.push_back(r.outfit ? std::min(r.outfit->size(), tlc::OutfitIconMax) : 0);
    }
    CHECK(TickUntil(*api, inst, host, 8, [&] { return host.ints["tlc.ready"] == 1; }));
    CHECK(TickUntil(*api, inst, host, 10, [&] {
        load_all();
        return host.ints["ui.ready"] == 1;
    }));
    host.page = "habitants";
    const auto packed = [](int x, int y) { return std::int64_t(x) << 32 | std::int64_t(std::uint32_t(y)); };
    const auto middle = [&](std::size_t n, std::size_t k) {
        const auto at = tlc::OutfitIconRect(n, k);
        return packed(at.x + at.side / 2 - tlc::PieceZoneLeft, at.y + at.side / 2 - tlc::PieceZoneTop);
    };
    // It goes out with its curve (Balloon_Message_00 Out), then it is not published any more.
    const auto gone = [&] {
        return TickUntil(*api, inst, host, 1, [&] { return host.ints["sel.has_piece"] == 0; }) && !host.texts.contains("sel.piece") &&
               !host.texts.contains("sel.piece_next");
    };
    std::size_t balloons = 0, residents = 0;
    std::vector<std::string> keys;
    for (std::size_t i = 0; i < worn.size(); ++i) {
        if (worn[i] == 0)
            continue;
        const auto before = host.ints["sel.open"] == 1 ? host.texts["sel.sheet"] : std::string{};
        CHECK(ext->on_action(inst, "resident_open", std::int64_t(i)));
        CHECK(TickUntil(*api, inst, host, 3, [&] {
            load_all();
            return host.ints["sel.open"] == 1 && host.texts["sel.sheet"] != before && host.ints["sel.fx"] == 255;
        }));
        if (residents > 0) // the balloon of the previous resident is gone
            CHECK(host.ints["sel.has_piece"] == 0);
        ++residents;
        const auto sheet = host.texts["sel.sheet"];
        for (std::size_t k = 0; k < worn[i]; ++k) {
            CHECK(ext->on_action(inst, "sheet_piece", middle(worn[i], k)));
            api->sample(inst, &host.api);
            const auto key = host.texts["sel.piece_next"]; // asked for, then shown in the balloon
            CHECK(TickUntil(*api, inst, host, 2, [&] {
                load_all();
                return host.ints["sel.has_piece"] == 1 && host.texts["sel.piece"] == key && host.ints["sel.piece_fx"] == 255;
            }));
            CHECK(host.texts["sel.sheet"] == sheet);
            const auto name = key.substr(0, key.find('#'));
            CHECK(pictures.contains(key) && std::ranges::find(keys, name) == keys.end());
            keys.push_back(name);
            const auto& pic = pictures[key];
            CHECK(pic.w == tlc::PieceBubbleWidth && pic.h == tlc::PieceBubbleHeight);
            if (out && balloons == 0) {
                std::ofstream f{std::filesystem::path{out} / "piece_balloon.rgba", std::ios::binary};
                f.write(reinterpret_cast<const char*>(&pic.w), 4).write(reinterpret_cast<const char*>(&pic.h), 4);
                f.write(reinterpret_cast<const char*>(pic.px.data()), std::streamsize(pic.px.size()));
            }
            ++balloons;
        }
        // The same piece again: closed. A piece, then beside the icons: closed.
        CHECK(ext->on_action(inst, "sheet_piece", middle(worn[i], worn[i] - 1)));
        CHECK(gone());
        CHECK(ext->on_action(inst, "sheet_piece", middle(worn[i], 0)) && ext->on_action(inst, "sheet_piece", packed(0, 0)));
        CHECK(gone() && host.texts["sel.sheet"] == sheet);
        CHECK(ext->on_action(inst, "sheet_piece", middle(worn[i], 0))); // left open for the next resident
    }
    // The end of the sheet: no balloon, and no tap taken.
    CHECK(ext->on_action(inst, "resident_close", 0));
    CHECK(TickUntil(*api, inst, host, 2, [&] { return host.ints["sel.open"] == 0; }));
    CHECK(host.ints["sel.has_piece"] == 0 && !ext->on_action(inst, "sheet_piece", middle(1, 0)));
    std::printf("piece balloons: %zu for %zu residents, %zu keys\n", balloons, residents, keys.size());
    api->destroy(inst);
}
