// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace, after test_island_map.inc (MadeIcon,
// PixelAt, Near). save_dir and romfs may be null. A resident's sheet: foods behind the spoiler rule,
// stomach, outfit, age, icons. Our own items only; the real part prints counts, never a name.

void TestSyntheticProfile() {
    using tlc::Murmur3;
    using FL = tlc::FoodLine::State;
    // Our own catalogue: three foods, two clothes, one outfit.
    std::vector<tlc::CatalogItem> items(6);
    const auto item = [&](std::size_t i, tlc::Shelf shelf, const char* key, std::optional<std::uint32_t> index,
                          std::optional<std::string> name, const char* icon, bool by_color) {
        auto& it = items[i];
        it.shelf = shelf, it.key = key, it.hash = Murmur3(key), it.save_index = index, it.name = std::move(name);
        it.icon = icon, it.by_color = by_color;
    };
    item(0, tlc::Shelf::Food, "Bread", 3, " pain grillé", "Food012", false);
    item(1, tlc::Shelf::Food, "Soup", 7, "Soupe \x01", "Food020", false);
    item(2, tlc::Shelf::Food, "Cake", std::nullopt, "gâteau", "Food030", false); // no TemporaryId
    item(3, tlc::Shelf::Cloth, "ClothTopsTest", 5, "haut", "ClothTopsTest", true);
    item(4, tlc::Shelf::Cloth, "ClothShoesTest", 6, std::nullopt, "ClothShoesTest", true);
    item(5, tlc::Shelf::Coordinate, "Coordinate0007", 9, "Tenue", "Coordinate0007", true);
    const tlc::ItemFinder find = [&](tlc::Shelf shelf, std::uint32_t hash) -> const tlc::CatalogItem* {
        for (const auto& it : items)
            if (it.shelf == shelf && it.hash == hash)
                return &it;
        return nullptr;
    };

    tlc::Resident r;
    r.food.ultra_best = Murmur3("Bread");
    r.food.best = Murmur3("Soup");
    r.food.ranked = std::array<std::uint32_t, 3>{Murmur3("Bread"), 0, Murmur3("NotAFood")};
    r.food.worst = Murmur3("Cake");
    r.given_food = std::vector<bool>(16);
    (*r.given_food)[3] = true; // Bread only
    r.fullness = 0;
    auto facts = tlc::FactsOf(r, std::nullopt, find);
    const auto& mega = facts.favourite[0];
    CHECK(mega.state == FL::Shown && mega.name == "Pain grillé" && mega.icon == "Icon/Food012.bntx.zs");
    // Not given: nothing of it leaves FactsOf, neither its word nor its icon.
    CHECK(facts.favourite[1].state == FL::Hidden && !facts.favourite[1].name && facts.favourite[1].icon.empty());
    CHECK(facts.liked[0].state == FL::Shown && facts.liked[1].state == FL::Empty && facts.liked[2].state == FL::Unavailable);
    CHECK(facts.disliked[0].state == FL::Hidden && !facts.disliked[0].name); // no TemporaryId to check
    CHECK(facts.disliked[1].state == FL::Unavailable); // the save has no value
    CHECK(facts.fullness == 0 && !facts.age && !facts.outfit); // a real empty stomach; nothing else known
    // Without the bits, or with too few of them, every food stays hidden; without a catalogue, unknown.
    r.given_food.reset();
    CHECK(tlc::FactsOf(r, std::nullopt, find).favourite[0].state == FL::Hidden);
    r.given_food = std::vector<bool>(3, true);
    CHECK(tlc::FactsOf(r, std::nullopt, find).favourite[0].state == FL::Hidden);
    r.given_food = std::vector<bool>(8, true);
    facts = tlc::FactsOf(r, std::nullopt, find);
    CHECK(facts.favourite[1].state == FL::Shown && !facts.favourite[1].name && facts.favourite[1].icon == "Icon/Food020.bntx.zs"); // a hole in its name
    CHECK(tlc::FactsOf(r, std::nullopt, {}).favourite[0].state == FL::Unavailable);
    CHECK(tlc::FactsOf(r, std::nullopt, find).liked[1].state == FL::Empty);

    // Age, on the game's calendar: the birthday counts from its own day.
    const tlc::Birthday spring{19, 3};
    CHECK(tlc::AgeOn(spring, 2001, {2026, 12, 14}) == 25 && tlc::AgeOn(spring, 2001, {2026, 3, 18}) == 24 &&
          tlc::AgeOn(spring, 2001, {2026, 3, 19}) == 25 && tlc::AgeOn({29, 2}, 2000, {2026, 2, 28}) == 25);
    CHECK(!tlc::AgeOn({1, 13}, 2001, {2026, 1, 1}) && !tlc::AgeOn(spring, 2001, {2026, 0, 1}) &&
          !tlc::AgeOn(spring, 2030, {2026, 12, 14}) && !tlc::AgeOn({0, 3}, 2001, {2026, 12, 14}));
    r.birthday = spring;
    CHECK(!tlc::FactsOf(r, tlc::GameDate{2026, 12, 14}, find).age); // no year
    r.birth_year = 2001;
    CHECK(!tlc::FactsOf(r, std::nullopt, find).age && tlc::FactsOf(r, tlc::GameDate{2026, 12, 14}, find).age == 25);

    // The outfit: main piece first, then the others in the order of the body; an unknown piece
    // keeps its place without a word or an icon, a piece without colour has no icon.
    r.outfit = std::vector<tlc::Garment>{{tlc::ClothPart::Shoes, Murmur3("ClothShoesTest"), std::nullopt},
                                         {tlc::ClothPart::BottomsA, Murmur3("Nothing"), 2},
                                         {tlc::ClothPart::Tops, Murmur3("ClothTopsTest"), 1}};
    facts = tlc::FactsOf(r, std::nullopt, find);
    CHECK(facts.outfit && facts.outfit->size() == 3);
    if (facts.outfit && facts.outfit->size() == 3) {
        const auto& o = *facts.outfit;
        CHECK(o[0].part == tlc::ClothPart::Tops && o[0].name == "Haut" && o[0].icon == "Icon/ClothTopsTest_01.bntx.zs");
        CHECK(o[1].part == tlc::ClothPart::BottomsA && !o[1].name && o[1].icon.empty());
        CHECK(o[2].part == tlc::ClothPart::Shoes && !o[2].name && o[2].icon.empty());
    }
    r.outfit = std::vector<tlc::Garment>{{tlc::ClothPart::Coordinate, Murmur3("Coordinate0007"), 4}};
    facts = tlc::FactsOf(r, std::nullopt, find);
    CHECK(facts.outfit && facts.outfit->size() == 1 && facts.outfit->front().name == "Tenue" &&
          facts.outfit->front().icon == "Icon/Coordinate0007_04.bntx.zs");
    r.outfit = std::vector<tlc::Garment>{{tlc::ClothPart::Coordinate, Murmur3("Coordinate0007"), 140}};
    CHECK(tlc::FactsOf(r, std::nullopt, find).outfit->front().icon.empty()); // no colour of two digits

    CHECK(tlc::PlainWord("\x01 Pain \x01") == "Pain" && tlc::PlainWord("\x01").empty() &&
          tlc::PlainWord("a\x01" "b") == "ab");

    // Icons: our own ASTC icon, a green square on nothing, made 55 px wide.
    int calls = 0;
    const tlc::AstcDecoder eden{&EdenAstc, &calls};
    std::map<std::string, Bytes> files;
    files["Icon/Food012.bntx.zs"] = MadeIcon([](int bx, int by) -> std::array<std::uint8_t, 4> {
        const bool in = bx >= 15 && bx < 45 && by >= 15 && by < 45;
        return in ? std::array<std::uint8_t, 4>{10, 200, 10, 255} : std::array<std::uint8_t, 4>{0, 0, 0, 0};
    });
    const auto read = catalog_test::ReaderOf(files);
    const auto icon = tlc::IconPicture(read, "Icon/Food012.bntx.zs", eden, tlc::FoodIconSide);
    CHECK(icon && icon->width == 55 && icon->height == 55 && icon->rgba.size() == 55u * 55 * 4 && calls == 1);
    if (icon) {
        CHECK(Near(*icon, 27, 27, 10, 200, 10) && icon->rgba[(27 * 55 + 27) * 4 + 3] == 255);
        CHECK(icon->rgba[3] == 0 && icon->rgba[(54 * 55 + 54) * 4 + 3] == 0); // corners: nothing
    }
    CHECK(!tlc::IconPicture(read, "Icon/Food999.bntx.zs", eden, 55) && !tlc::IconPicture(read, "", eden, 55));
    CHECK(!tlc::IconPicture(read, "Icon/Food012.bntx.zs", {}, 55) && !tlc::IconPicture(read, "Icon/Food012.bntx.zs", eden, 0));
}

// The real residents: what their sheets may show. The counts of fiche_complements.md (checked
// twice): no favourite or dislike given yet, 2/1/0/1/1 foods ranked, stomachs 30/30/0/30/80,
// ages 25/21/64/34/22, outfits of 4/1/4/1/1 pieces.
void TestRealProfile(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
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
    CHECK(catalog.has_value() && island.residents && island.today);
    if (!catalog || !island.residents)
        return;
    const tlc::ItemFinder find = [&](tlc::Shelf shelf, std::uint32_t hash) { return catalog->Find(shelf, hash); };
    using FL = tlc::FoodLine::State;
    std::map<std::uint32_t, std::array<std::int32_t, 4>> per_slot; // ranked shown, fullness, age, pieces
    int special_shown = 0, special_hidden = 0, named = 0, icons = 0, wanted = 0, outfit_named = 0;
    const tlc::AstcDecoder eden{&EdenAstc, nullptr};
    for (const auto& r : *island.residents) {
        const auto facts = tlc::FactsOf(r, island.today, find);
        int ranked = 0;
        for (const auto& line : facts.liked)
            ranked += line.state == FL::Shown;
        for (const auto* line : {&facts.favourite[0], &facts.favourite[1], &facts.disliked[0], &facts.disliked[1]}) {
            special_shown += line->state == FL::Shown;
            special_hidden += line->state == FL::Hidden;
            CHECK(line->state != FL::Hidden || (!line->name && line->icon.empty()));
        }
        std::vector<std::string> paths;
        for (const auto& line : facts.liked) {
            if (line.state != FL::Shown)
                continue;
            named += line.name.has_value();
            paths.push_back(line.icon);
        }
        for (const auto& piece : facts.outfit.value_or(std::vector<tlc::OutfitLine>{})) {
            outfit_named += piece.name.has_value();
            paths.push_back(piece.icon);
        }
        for (const auto& path : paths) {
            ++wanted;
            icons += tlc::IconPicture(read, path, eden, tlc::FoodIconSide).has_value();
        }
        per_slot[r.slot] = {ranked, facts.fullness.value_or(-1), facts.age.value_or(-1),
                            facts.outfit ? std::int32_t(facts.outfit->size()) : -1};
    }
    const std::map<std::uint32_t, std::array<std::int32_t, 4>> expected{
        {0, {2, 30, 25, 4}}, {1, {1, 30, 21, 1}}, {2, {0, 0, 64, 4}}, {3, {1, 30, 34, 1}}, {4, {1, 80, 22, 1}}};
    CHECK(per_slot == expected);
    CHECK(special_shown == 0 && special_hidden == 20 && named == 5 && outfit_named == 11);
    std::printf("real sheets: %d of 20 favourites and dislikes given, %d foods ranked with a name, "
                "%d outfit pieces named, %d of %d icons decoded\n",
                special_shown, named, outfit_named, icons, wanted);
    CHECK(icons == wanted);
}

void TestProfile(const char* save_dir, const char* romfs) {
    TestSyntheticProfile();
    if (save_dir && romfs)
        TestRealProfile(save_dir, romfs);
}
