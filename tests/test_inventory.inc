// SPDX-License-Identifier: GPL-3.0-or-later
// The page of things: what the player has in stock, named by the game's tables. Made-up save and
// tables here (test_save_more.inc, test_catalog.inc); counts only on the real ones.

void TestOwnedSynthetic() {
    using tlc::ItemsShelf;
    const auto lock = tlc::Murmur3("Lock"), obtained = tlc::Murmur3("Obtained"), opened = tlc::Murmur3("Opened");
    MoreWriter w;
    // Foods: TemporaryId 3 is the catalogue's bread; 4 is in no table; 1 was eaten (Opened, 0 left).
    w.Words(FieldType::IntArray, "Player.FoodInfo.OwnNum", {0, 0, 0, 4, 1});
    w.Words(FieldType::EnumArray, "Player.FoodInfo.State", {lock, opened, lock, obtained, obtained});
    w.Flags("Player.FoodInfo.IsNewlyOwned", {false, false, false, true, false});
    w.Words64(FieldType::UInt64Array, "Player.FoodInfo.LastObtainedSec", {0, 0, 0, 77, 0});
    // Clothes: ClothIndex 5 in colour 3, one slot per colour.
    std::vector<std::uint32_t> cloth_own(96, 0), cloth_state(96, lock);
    cloth_own[5 * 16 + 3] = 2;
    cloth_state[5 * 16 + 3] = obtained;
    w.Words(FieldType::IntArray, "Player.ClothInfo.OwnInfoArray.OwnNum", cloth_own);
    w.Words(FieldType::EnumArray, "Player.ClothInfo.OwnInfoArray.State", cloth_state);
    w.Scalar(FieldType::Int, "Player.GoodsInfo2.TestRock.OwnNum", 1);
    w.Scalar(FieldType::Enum, "Player.GoodsInfo2.TestRock.State", obtained);
    // Floors: known, and none left. Room styles: seen in the shop only.
    w.Words(FieldType::UIntArray, "Player.FloorInfo.KeyHash", {tlc::Murmur3("Grassy")});
    w.Words(FieldType::IntArray, "Player.FloorInfo.OwnNum", {0});
    w.Words(FieldType::EnumArray, "Player.FloorInfo.State", {opened});
    w.Scalar(FieldType::Int, "Player.InteriorRoomStyleInfo.Testroom01.OwnNum", 0);
    w.Scalar(FieldType::Enum, "Player.InteriorRoomStyleInfo.Testroom01.State", lock);
    const auto player = tlc::SaveContainer::Parse(w.Build());
    auto files = FakeGame();
    const auto catalog = tlc::Catalog::Load(ReaderOf(files), "EUen");
    CHECK(player && catalog);
    if (!player || !catalog)
        return;

    const auto food = tlc::Owned(*player, &*catalog, ItemsShelf::Food);
    CHECK(food && food->size() == 2); // the eaten one and the locked ones are not shown
    if (food && food->size() == 2) {
        const auto& bread = (*food)[0];
        CHECK(bread.name == "Pain grillé" && bread.icon == "Icon/Food012.bntx.zs" && bread.count == 4 && bread.fresh);
        CHECK(bread.shelf == ItemsShelf::Food && bread.caption == "Croustillant" && bread.last_obtained == 77u);
        CHECK(!tlc::ShownPrice(bread)); // the catalogue has a price; this save says no currency
        const auto& unknown = (*food)[1];
        CHECK(!unknown.name && unknown.icon.empty() && unknown.count == 1 && !unknown.fresh); // not guessed
        CHECK(!unknown.caption && !unknown.last_obtained); // 0: never written, not a date
    }
    const auto cloth = tlc::Owned(*player, &*catalog, ItemsShelf::Cloth);
    CHECK(cloth && cloth->size() == 1 && cloth->front().name == "Haut" &&
          cloth->front().icon == "Icon/ClothTopsTest_03.bntx.zs" && cloth->front().count == 2);
    CHECK(cloth && cloth->size() == 1 && cloth->front().color == 3 && cloth->front().shelf == ItemsShelf::Cloth &&
          !cloth->front().caption && !cloth->front().last_obtained); // clothes have no description
    const auto goods = tlc::Owned(*player, &*catalog, ItemsShelf::Goods);
    CHECK(goods && goods->size() == 1 && goods->front().name == "Caillou" &&
          goods->front().icon == "Icon/Treasure_TestRock.bntx.zs" && goods->front().count == 1);
    // Nothing in stock is empty; a table the save does not have is unavailable.
    const auto floors = tlc::Owned(*player, &*catalog, ItemsShelf::MapFloor);
    CHECK(floors && floors->empty());
    const auto rooms = tlc::Owned(*player, &*catalog, ItemsShelf::RoomStyle);
    CHECK(rooms && rooms->empty());
    CHECK(!tlc::Owned(*player, &*catalog, ItemsShelf::MapObject));
    CHECK(!tlc::Owned(*player, &*catalog, ItemsShelf::Coordinate));
    CHECK(!tlc::Owned(*player, &*catalog, ItemsShelf::Creations));
    // Without the game's tables nothing can be named, so nothing is shown.
    for (std::size_t s = 0; s < tlc::ItemsShelfCount; ++s)
        CHECK(!tlc::Owned(*player, nullptr, ItemsShelf(s)));
    // A shelf whose table could not be read is unavailable, not empty.
    files.erase("RSDB/Cloth.Product.100.rstbl.byml.zs");
    const auto partial = tlc::Catalog::Load(ReaderOf(files), "EUen");
    CHECK(partial && !tlc::Owned(*player, &*partial, ItemsShelf::Cloth) && tlc::Owned(*player, &*partial, ItemsShelf::Food));
}

// Counts only: the real save as measured by research/objets.md.
void TestOwnedReal(const char* save_dir, const char* romfs) {
    const auto bytes = Slurp(std::filesystem::path{save_dir} / "Player.sav");
    const auto player = tlc::SaveContainer::Parse(bytes);
    const auto catalog = tlc::Catalog::Load(
        [&](const std::string& path) -> std::optional<tlc::ByteVector> {
            const auto file = Slurp(std::filesystem::path{romfs} / path);
            return file.empty() ? std::nullopt : std::optional{file};
        },
        "EUfr");
    CHECK(player && catalog);
    if (!player || !catalog)
        return;
    const std::array<std::size_t, 7> expected{6, 5, 1, 1, 2, 12, 0};
    std::size_t named = 0, drawn = 0, total = 0;
    for (std::size_t s = 0; s < expected.size(); ++s) {
        const auto owned = tlc::Owned(*player, &*catalog, tlc::ItemsShelf(s));
        CHECK(owned && owned->size() == expected[s]);
        for (const auto& item : owned.value_or(std::vector<tlc::OwnedItem>{})) {
            CHECK(item.count > 0);
            named += item.name.has_value();
            drawn += !item.icon.empty();
            ++total;
        }
    }
    CHECK(!tlc::Owned(*player, &*catalog, tlc::ItemsShelf::Creations));
    std::printf("real inventory: %zu in stock, %zu named, %zu with an icon\n", total, named, drawn);
}

void TestOwned(const char* save_dir, const char* romfs) {
    TestOwnedSynthetic();
    if (save_dir && romfs)
        TestOwnedReal(save_dir, romfs);
}

// --- D1 : tri et fiche d'un objet ---
void TestItemsSort() {
    using tlc::ItemsSort;
    const auto thing = [](std::optional<std::string> name, std::int32_t count, bool fresh,
                          std::optional<std::uint64_t> when) {
        tlc::OwnedItem t;
        t.name = std::move(name);
        t.count = count;
        t.fresh = fresh;
        t.last_obtained = when;
        return t;
    };
    // Made-up words: accents and case must not change the place of a word.
    const std::vector<tlc::OwnedItem> items{
        thing("Zèbre", 1, false, 30),   // 0
        thing("écharpe", 3, true, std::nullopt), // 1
        thing(std::nullopt, 9, false, 50),      // 2
        thing("Eau", 3, false, 10),     // 3
        thing("Œuf", 1, true, 40),      // 4
        thing("echarpe", 2, false, 20), // 5
        thing("abricot", 1, false, std::nullopt), // 6
    };
    using Order = std::vector<std::size_t>;
    CHECK(tlc::SortedOrder(items, ItemsSort::Save) == (Order{0, 1, 2, 3, 4, 5, 6}));
    // a, Eau, echarpe = écharpe (unaccented first), Œuf as "oe", Zèbre; the unnamed last.
    CHECK(tlc::SortedOrder(items, ItemsSort::Dictionary) == (Order{6, 3, 5, 1, 4, 0, 2}));
    // Most first; equal counts keep the save's order (stable).
    CHECK(tlc::SortedOrder(items, ItemsSort::StockNumDec) == (Order{2, 1, 3, 5, 0, 4, 6}));
    CHECK(tlc::SortedOrder(items, ItemsSort::Arrival) == (Order{1, 4, 0, 2, 3, 5, 6}));
    // Latest first; no date last, in the save's order.
    CHECK(tlc::SortedOrder(items, ItemsSort::RecentObtained) == (Order{2, 4, 0, 5, 3, 1, 6}));
    // By price: both ways, without a price last and in the save's order.
    auto priced = items;
    priced[1].price = 300, priced[3].price = 150, priced[4].price = 300, priced[6].price = 900;
    CHECK(tlc::SortedOrder(priced, ItemsSort::PriceHighToLow) == (Order{6, 1, 4, 3, 0, 2, 5}));
    CHECK(tlc::SortedOrder(priced, ItemsSort::PriceLowToHigh) == (Order{3, 1, 4, 6, 0, 2, 5}));
    CHECK(std::string(tlc::SortLabel(ItemsSort::PriceHighToLow)) == "Sort_PriceHighToLow" &&
          std::string(tlc::SortLabel(ItemsSort::PriceLowToHigh)) == "Sort_PriceLowToHigh");
    for (std::size_t s = 0; s < tlc::ItemsSortCount; ++s)
        CHECK(tlc::SortedOrder({}, ItemsSort(s)).empty());
    CHECK(std::string(tlc::SortLabel(ItemsSort::Dictionary)) == "Sort_Dictionary" &&
          std::string(tlc::SortLabel(ItemsSort::StockNumDec)) == "Sort_StockNumDec" &&
          std::string(tlc::SortLabel(ItemsSort::Arrival)) == "Sort_Arrival" &&
          std::string(tlc::SortLabel(ItemsSort::RecentObtained)) == "Sort_RecentObtained" &&
          std::string(tlc::SortLabel(ItemsSort::Save)).empty());
    // A description with a tag of the game is not shown with a hole in it; line breaks become spaces.
    CHECK(tlc::ShownCaption("Bon\npour  la santé ") == "Bon pour  la santé");
    CHECK(!tlc::ShownCaption("Offert par \x01 !") && !tlc::ShownCaption("") && !tlc::ShownCaption(" \n"));
    // A price that was not found is not a price, whatever the item; one that was is written as the money.
    CHECK(tlc::PriceText(150) == "1,50 \u20ac" && tlc::PriceText(5) == "0,05 \u20ac" && tlc::PriceText(300000) == "3000,00 \u20ac");
    for (std::size_t s = 0; s < tlc::ItemsShelfCount; ++s) {
        tlc::OwnedItem t;
        t.shelf = tlc::ItemsShelf(s);
        t.count = 1;
        CHECK(!tlc::ShownPrice(t));
    }
}

// The card of each thing in stock, with the real game; written to `out` when given (outside the repo).
void TestItemCard(const char* save_dir, const char* romfs, const char* out) {
    TestItemsSort();
    if (!save_dir || !romfs)
        return;
    const auto read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        const auto file = Slurp(std::filesystem::path{romfs} / path);
        return file.empty() ? std::nullopt : std::optional{file};
    };
    const auto player = tlc::SaveContainer::Parse(Slurp(std::filesystem::path{save_dir} / "Player.sav"));
    const auto catalog = tlc::Catalog::Load(read, "EUfr");
    const auto art = tlc::GameArt::Load(read);
    CHECK(player && catalog && art);
    if (!player || !catalog || !art)
        return;
    const tlc::AstcDecoder eden{&EdenAstc, nullptr};
    const tlc::IconSource icons = [&](const std::string& path, int side) -> std::shared_ptr<const tlc::Picture> {
        auto p = tlc::IconPicture(read, path, eden, side);
        return p ? std::make_shared<const tlc::Picture>(std::move(*p)) : nullptr;
    };
    std::size_t cards = 0, captions = 0, hidden = 0;
    for (std::size_t s = 0; s < tlc::ItemsShelfCount; ++s) {
        const auto owned = tlc::Owned(*player, &*catalog, tlc::ItemsShelf(s));
        if (!owned)
            continue;
        const auto order = tlc::SortedOrder(*owned, tlc::ItemsSort::Dictionary);
        CHECK(order.size() == owned->size());
        for (std::size_t i = 0; i < owned->size(); ++i) {
            const auto& item = (*owned)[order[i]];
            CHECK(item.shelf == tlc::ItemsShelf(s) && (!tlc::ShownPrice(item) || (*tlc::ShownPrice(item) > 0 &&
                  item.shelf != tlc::ItemsShelf::Goods && item.shelf != tlc::ItemsShelf::Coordinate)));
            captions += item.caption.has_value();
            for (const auto& c : catalog->Items()) // a description the card leaves out, because of a tag
                if (item.name && c.name && tlc::ShownName(*c.name) == item.name && c.caption &&
                    !item.caption && c.caption->find('\x01') != std::string::npos) {
                    ++hidden;
                    break;
                }
            const auto card = art->ItemCard(item, icons, {});
            CHECK(card && card->width == tlc::ItemCardWidth && card->height == tlc::ItemCardHeight &&
                  card->rgba.size() == std::size_t(card->width) * card->height * 4);
            if (card && out && i == 0) {
                std::ofstream f{std::filesystem::path{out} / ("item_card_" + std::to_string(s) + ".rgba"),
                                std::ios::binary};
                f.write(reinterpret_cast<const char*>(&card->width), 4).write(reinterpret_cast<const char*>(&card->height), 4);
                f.write(reinterpret_cast<const char*>(card->rgba.data()), std::streamsize(card->rgba.size()));
            }
            ++cards;
        }
    }
    // Without an icon, a name or a description, the card still has its size; faces fit or are left out.
    tlc::OwnedItem bare;
    bare.count = 1;
    const std::vector<const tlc::Picture*> fans(20, nullptr);
    const auto empty = art->ItemCard(bare, {}, fans);
    CHECK(empty && empty->width == tlc::ItemCardWidth && empty->height == tlc::ItemCardHeight);
    std::printf("item cards: %zu drawn, %zu with a description, %zu left out for a tag\n", cards, captions, hidden);
}
// --- fin D1 ---
