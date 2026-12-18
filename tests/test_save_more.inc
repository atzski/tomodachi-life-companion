// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. save_dir and romfs may be null.
// 64-bit fields, binaries, the profile sheet's extras, the history, placed objects, the inventory.

// Writer plus the field types it does not know. Same container layout, for tests only.
std::uint32_t Bits(float f) {
    std::uint32_t u;
    std::memcpy(&u, &f, 4);
    return u;
}

float FromBits(std::uint32_t u) {
    float f;
    std::memcpy(&f, &u, 4);
    return f;
}

struct MoreWriter : Writer {
    void Heap(FieldType t, const char* n, Bytes h) {
        entries.push_back({std::uint32_t(t), tlc::Murmur3(n), 0, std::move(h)});
    }
    static void Put64(Bytes& b, std::uint64_t v) {
        Put32(b, std::uint32_t(v));
        Put32(b, std::uint32_t(v >> 32));
    }
    void Scalar64(FieldType t, const char* n, std::uint64_t v) {
        Bytes h;
        Put64(h, v);
        Heap(t, n, h);
    }
    void Words64(FieldType t, const char* n, const std::vector<std::uint64_t>& v) {
        Bytes h;
        Put32(h, std::uint32_t(v.size()));
        for (auto x : v)
            Put64(h, x);
        Heap(t, n, h);
    }
    void Floats(const char* n, const std::vector<float>& v) {
        Bytes h;
        Put32(h, std::uint32_t(v.size()));
        for (auto x : v)
            Put32(h, Bits(x));
        Heap(FieldType::FloatArray, n, h);
    }
    void Blob(const char* n, const Bytes& v) {
        Bytes h;
        Put32(h, std::uint32_t(v.size()));
        h.insert(h.end(), v.begin(), v.end());
        Heap(FieldType::Binary, n, h);
    }
    void Blobs(const char* n, const std::vector<Bytes>& v) {
        Bytes h;
        Put32(h, std::uint32_t(v.size()));
        for (const auto& e : v) {
            Put32(h, std::uint32_t(e.size()));
            h.insert(h.end(), e.begin(), e.end());
        }
        Heap(FieldType::BinaryArray, n, h);
    }
};

void TestContainerMore() {
    MoreWriter w;
    w.Scalar(FieldType::Bool, "B.Yes", 1);
    w.Scalar(FieldType::Bool, "B.Odd", 2);
    w.Scalar64(FieldType::Int64, "I64", std::uint64_t(-5));
    w.Scalar64(FieldType::UInt64, "U64", 0x123456789abcdef0ull);
    w.Words64(FieldType::Int64Array, "I64s", {std::uint64_t(-1), 7});
    w.Words64(FieldType::UInt64Array, "U64s", {});
    w.Floats("Fs", {0.0f, 270.0f});
    w.Blob("Bin", {1, 2, 3});
    w.Blobs("Bins", {{9, 8}, {}, {7}});
    Bytes big; // a size that runs past the end of the file
    Put32(big, 1000);
    Put32(big, 0);
    w.Heap(FieldType::Binary, "BinBad", big);
    Bytes many; // more elements than bytes can hold
    Put32(many, 1000);
    w.Heap(FieldType::BinaryArray, "BinsBad", many);
    Bytes long_element; // one element larger than the rest of the file
    Put32(long_element, 1);
    Put32(long_element, 5000);
    w.Heap(FieldType::BinaryArray, "BinsLong", long_element);
    w.Heap(FieldType::Int64, "I64Cut", {1, 2, 3}); // last field: only 3 bytes left
    const auto bytes = w.Build();
    const auto s = tlc::SaveContainer::Parse(bytes);
    CHECK(s);
    if (!s)
        return;
    CHECK(s->Bool("B.Yes") == true && !s->Bool("B.Odd") && !s->Bool("I64"));
    CHECK(s->Int64("I64") == -5 && !s->UInt64("I64") && !s->Int64("U64"));
    CHECK(s->UInt64("U64") == 0x123456789abcdef0ull && !s->Int("U64") && !s->UInt("U64"));
    CHECK(!s->Int64("I64Cut"));
    const auto i64s = s->Words64("I64s");
    CHECK(i64s && i64s->size() == 2 && std::int64_t((*i64s)[0]) == -1 && (*i64s)[1] == 7);
    const auto empty = s->Words64("U64s");
    CHECK(empty && empty->empty()); // empty, not unavailable
    CHECK(!s->Words64("Fs") && !s->Words("I64s") && !s->Words64("Nothing"));
    const auto fs = s->Floats("Fs");
    CHECK(fs && fs->size() == 2 && (*fs)[1] == 270.0f && !s->Floats("I64s"));
    CHECK((s->Blob("Bin") == Bytes{1, 2, 3}) && !s->Blob("Bins") && !s->Blob("BinBad"));
    const auto bins = s->Blobs("Bins");
    CHECK((bins && bins->size() == 3 && (*bins)[0] == Bytes{9, 8} && (*bins)[1].empty() && (*bins)[2] == Bytes{7}));
    CHECK(!s->Blobs("BinsBad") && !s->Blobs("BinsLong") && !s->Blobs("Bin"));
    // Every cut of the file: no read may go past the end (AddressSanitizer watches).
    for (std::size_t n = 0; n < bytes.size(); ++n) {
        const auto cut = tlc::SaveContainer::Parse(Bytes(bytes.begin(), bytes.begin() + std::ptrdiff_t(n)));
        if (!cut)
            continue;
        for (const char* name : {"I64", "U64", "I64Cut"})
            (void)cut->Int64(name), (void)cut->UInt64(name);
        for (const char* name : {"I64s", "U64s"})
            (void)cut->Words64(name);
        (void)cut->Floats("Fs");
        for (const char* name : {"Bin", "BinBad"})
            (void)cut->Blob(name);
        for (const char* name : {"Bins", "BinsBad", "BinsLong"})
            (void)cut->Blobs(name);
    }
}

std::map<std::string, Bytes> SyntheticMore(bool complete) {
    const auto none = std::uint32_t(-1);
    MoreWriter p, m, a;
    p.Scalar(FieldType::UInt, "DailyLog.CurrentPlayYear", 2030);
    p.Scalar(FieldType::UInt, "DailyLog.CurrentPlayMonth", complete ? 2 : 13);
    p.Scalar(FieldType::UInt, "DailyLog.CurrentPlayDay", 28);
    p.Words64(FieldType::Int64Array, "MiiHistory.Info.MiiHistoryId", {1, std::uint64_t(-1), 0});
    p.Words(FieldType::UIntArray, "MiiHistory.Info.DataStringId", {10, 11, 12});
    p.Words(FieldType::IntArray, "MiiHistory.Info.MiiIndexArray",
            {0, 2, none, none, none, none, none, none, 2, none, none, none});
    p.Words64(FieldType::UInt64Array, "MiiHistory.Info.Time", {200, 0, 100});
    p.Words(FieldType::UIntArray, "MiiHistory.Info.ItemRawId", {5, 0}); // too short on purpose
    // Inventory. States are Murmur3 of their names.
    const auto lock = tlc::Murmur3("Lock"), obtained = tlc::Murmur3("Obtained"), opened = tlc::Murmur3("Opened");
    p.Words(FieldType::IntArray, "Player.FoodInfo.OwnNum", {0, 3, 0, 0, 2});
    p.Words(FieldType::EnumArray, "Player.FoodInfo.State", {lock, obtained, opened, 12345, lock});
    p.Flags("Player.FoodInfo.IsNewlyOwned", {false, true, false, false, false});
    p.Words64(FieldType::UInt64Array, "Player.FoodInfo.LastObtainedSec", {0, 99, 0, 0, 0});
    std::vector<std::uint32_t> cloth_own(32, 0), cloth_state(32, lock);
    cloth_own[19] = 1;
    cloth_state[19] = obtained;
    p.Words(FieldType::IntArray, "Player.ClothInfo.OwnInfoArray.OwnNum", cloth_own);
    p.Words(FieldType::EnumArray, "Player.ClothInfo.OwnInfoArray.State", cloth_state);
    p.Words(FieldType::UIntArray, "Player.FloorInfo.KeyHash", {0, tlc::Murmur3("Grass"), tlc::Murmur3("Soil")});
    p.Words(FieldType::IntArray, "Player.FloorInfo.OwnNum", {std::uint32_t(-2), 1, 0});
    p.Words(FieldType::EnumArray, "Player.FloorInfo.State", {lock, obtained, lock});
    p.Words(FieldType::IntArray, "Player.BuildingInfo2.OwnNum", {1}); // no KeyHash, no State
    p.Scalar(FieldType::Int, "Player.GoodsInfo2.ItemA.OwnNum", 2);
    p.Scalar(FieldType::Enum, "Player.GoodsInfo2.ItemA.State", obtained);
    p.Scalar(FieldType::Bool, "Player.GoodsInfo2.ItemA.IsNewlyOwned", 1);
    p.Scalar64(FieldType::UInt64, "Player.GoodsInfo2.ItemA.LastObtainedSec", 5);
    p.Scalar(FieldType::Int, "Player.GoodsInfo2.ItemB.OwnNum", 0);
    p.Scalar(FieldType::Enum, "Player.GoodsInfo2.ItemB.State", lock);

    m.Strings(FieldType::WString32Array, "Mii.Name.Name", {u"Alpha", u"", u"Gamma"}, 32, true);
    m.Words(FieldType::IntArray, "Mii.MiiMisc.BirthdayInfo.Year", {1990, 0, 0});
    m.Words(FieldType::UIntArray, "Mii.MiiMisc.EatInfo.UltraBestId", {111, 0, 0});
    m.Words(FieldType::UIntArray, "Mii.MiiMisc.EatInfo.WorstId", {222}); // too short on purpose
    m.Words(FieldType::UIntArray, "Mii.MiiMisc.EatInfo.RankedFoodId.Id", {7, 8, 0, 0, 0, 0, 9});
    Bytes given(128, 0);
    given[72 / 8] = 1 << (72 % 8);
    m.Blobs("Mii.MiiMisc.EatInfo.GivenFlag", {given, {}, {}});
    m.Words(FieldType::IntArray, "Mii.MiiMisc.EatInfo.EatFullness", {0, 0, 101});
    const char* parts[]{"Headwear", "Accessory", "All", "Tops", "Topslong", "BottomsA", "BottomsB", "Shoes",
                        "Coordinate"};
    for (const char* part : parts) {
        const std::string name = std::string("Mii.MiiMisc.ClothInfo.") + part + ".KeyHash";
        const bool tops = std::string_view(part) == "Tops", coord = std::string_view(part) == "Coordinate";
        if (complete || !coord)
            m.Words(FieldType::UIntArray, name.c_str(), {tops ? 31u : 0u, 0, coord ? 32u : 0u});
    }
    m.Words(FieldType::IntArray, "Mii.MiiMisc.ClothInfo.Tops.ColorIndex", {4, 0, 0});
    m.Words(FieldType::IntArray, "Mii.Trouble.Info.TargetMiiIndex",
            {none, none, none, none, none, none, none, none, 0, none, none, none});
    Bytes look(152, 0);
    look[3] = 0x40; // a non-null createId
    m.Blobs("Mii.CharInfoEx", {look, {}, Bytes(152, 0)});
    m.Words(FieldType::IntArray, "Mii.Location.HouseMapId", {2, none, none});

    a.Words(FieldType::UIntArray, "MapObject.ActorKey", {0, 42, 43, 44});
    a.Words(FieldType::IntArray, "MapObject.Location.GridPosX", {0, 10, 11, 12});
    a.Words(FieldType::IntArray, "MapObject.Location.GridPosY", {0, 20, 21, 22});
    a.Words(FieldType::IntArray, "MapObject.MapLink.LinkedMapId", {2, 2, none, 0});
    if (complete)
        a.Floats("MapObject.MapObjectMisc.RotY", {0.0f, 270.0f, FromBits(0x7fc00000), 1e9f});
    return {{"Player.sav", p.Build()}, {"Mii.sav", m.Build()}, {"Map.sav", a.Build()}};
}

void TestIslandMore() {
    auto files = SyntheticMore(true);
    const auto p = tlc::SaveContainer::Parse(files["Player.sav"]);
    const auto m = tlc::SaveContainer::Parse(files["Mii.sav"]);
    const auto a = tlc::SaveContainer::Parse(files["Map.sav"]);
    CHECK(p && m && a);
    if (!p || !m || !a)
        return;
    const auto island = tlc::DecodeIsland(&*p, &*m, &*a);
    CHECK(island.today && island.today->year == 2030 && island.today->month == 2 && island.today->day == 28);
    CHECK(island.history && island.history->size() == 2);
    if (island.history && island.history->size() == 2) {
        const auto& h = *island.history;
        CHECK(h[0].id == 0 && h[0].text == 12 && h[0].time == 100u && h[0].mii[0] == 2 && h[0].mii[1] == -1);
        CHECK(h[1].id == 1 && h[1].text == 10 && h[1].time == 200u && h[1].mii[1] == 2);
        CHECK(!h[0].item && h[1].item == 5u && !h[1].item_kind && !h[1].ugc_text);
    }
    CHECK(island.residents && island.residents->size() == 2);
    if (island.residents && island.residents->size() == 2) {
        const auto& r = (*island.residents)[0];
        const auto& g = (*island.residents)[1];
        CHECK(r.birth_year == 1990 && !g.birth_year);
        CHECK(r.food.ultra_best == 111u && g.food.ultra_best == 0u && !r.food.best);
        CHECK(r.food.worst == 222u && !g.food.worst);
        CHECK(r.food.ranked && (*r.food.ranked)[0] == 7 && (*r.food.ranked)[1] == 8 && (*r.food.ranked)[2] == 0);
        CHECK(!g.food.ranked); // 7 values cannot hold the third resident's three
        CHECK(r.given_food && r.given_food->size() == 1024 && (*r.given_food)[72] && !(*r.given_food)[71]);
        CHECK(!g.given_food); // size 0: unknown, not "nothing given"
        CHECK(r.fullness == 0 && !g.fullness); // 0 is real, 101 is not trusted
        CHECK(r.outfit && r.outfit->size() == 1 && g.outfit && g.outfit->size() == 1);
        if (r.outfit && g.outfit && r.outfit->size() == 1 && g.outfit->size() == 1) {
            const auto &top = (*r.outfit)[0], &suit = (*g.outfit)[0];
            CHECK(top.part == tlc::ClothPart::Tops && top.key == 31 && top.color == 4);
            CHECK(suit.part == tlc::ClothPart::Coordinate && suit.key == 32 && !suit.color);
        }
        CHECK(r.trouble_targets && (*r.trouble_targets)[0] == -1);
        CHECK(g.trouble_targets && (*g.trouble_targets)[0] == 0 && (*g.trouble_targets)[3] == -1);
        CHECK(r.char_info && r.char_info->size() == 152 && (*r.char_info)[3] == 0x40);
        CHECK(!g.char_info); // a null createId is an empty slot
        CHECK(r.house && r.house->x == 10 && r.house->y == 20); // the first linked object, as before
    }
    CHECK(island.objects.size() == 3 && island.placed && island.placed->size() == 3);
    if (island.placed && island.placed->size() == 3) {
        const auto& o = *island.placed;
        CHECK(o[0].actor == 42 && o[0].cell.x == 10 && o[0].cell.y == 20 && o[0].rot_y == 270 && o[0].link == 2);
        CHECK(o[1].actor == 43 && !o[1].rot_y && !o[1].link); // NaN and -1
        CHECK(o[2].link == 0 && !o[2].rot_y);                // 0 is a real id; 1e9 degrees is not
    }

    files = SyntheticMore(false);
    const auto p2 = tlc::SaveContainer::Parse(files["Player.sav"]);
    const auto m2 = tlc::SaveContainer::Parse(files["Mii.sav"]);
    const auto a2 = tlc::SaveContainer::Parse(files["Map.sav"]);
    CHECK(p2 && m2 && a2);
    if (!p2 || !m2 || !a2)
        return;
    const auto partial = tlc::DecodeIsland(&*p2, &*m2, &*a2);
    CHECK(!partial.today); // month 13
    CHECK(partial.residents && !partial.residents->empty() && !partial.residents->front().outfit);
    CHECK(partial.placed && !partial.placed->empty() && !partial.placed->front().rot_y);
    const auto none = tlc::DecodeIsland(nullptr, nullptr, nullptr);
    CHECK(!none.today && !none.history && !none.placed);
}

void TestInventory() {
    using tlc::InventoryShelf;
    auto files = SyntheticMore(true);
    const auto p = tlc::SaveContainer::Parse(files["Player.sav"]);
    CHECK(p);
    if (!p)
        return;
    const auto food = tlc::ReadInventory(*p, InventoryShelf::Food);
    CHECK(food && food->size() == 4); // a Lock slot with nothing in stock is left out
    if (food && food->size() == 4) {
        const auto& f = *food;
        CHECK(f[0].index == 1 && f[0].key == 1 && f[0].color == 0 && f[0].count == 3);
        CHECK(f[0].state == tlc::ItemState::Obtained && f[0].fresh == true && f[0].last_obtained == 99u);
        CHECK(f[1].key == 2 && f[1].count == 0 && f[1].state == tlc::ItemState::Opened);
        CHECK(f[2].key == 3 && !f[2].state); // an unknown state is not guessed
        CHECK(f[3].key == 4 && f[3].state == tlc::ItemState::Lock && f[3].count == 2); // odd, kept raw
    }
    const auto cloth = tlc::ReadInventory(*p, InventoryShelf::Cloth);
    CHECK(cloth && cloth->size() == 1 && cloth->front().key == 1 && cloth->front().color == 3);
    CHECK(cloth && !cloth->front().fresh && !cloth->front().last_obtained);
    const auto floor = tlc::ReadInventory(*p, InventoryShelf::MapFloor);
    CHECK(floor && floor->size() == 1 && floor->front().key == tlc::Murmur3("Grass") && floor->front().count == 1);
    CHECK(!tlc::ReadInventory(*p, InventoryShelf::MapObject)); // no KeyHash: unavailable
    CHECK(!tlc::ReadInventory(*p, InventoryShelf::Coordinate));
    CHECK(!tlc::ReadInventory(*p, InventoryShelf::Goods)); // one field per name
    const std::vector<std::string> names{"ItemA", "ItemB", "ItemC"};
    const auto goods = tlc::ReadNamedInventory(*p, InventoryShelf::Goods, names);
    CHECK(goods && goods->size() == 1);
    if (goods && goods->size() == 1) {
        const auto& g = goods->front();
        CHECK(g.index == 0 && g.key == 0 && g.count == 2 && g.state == tlc::ItemState::Obtained);
        CHECK(g.fresh == true && g.last_obtained == 5u);
    }
    CHECK(!tlc::ReadNamedInventory(*p, InventoryShelf::RoomStyle, names)); // none of the names is there
    CHECK(!tlc::ReadNamedInventory(*p, InventoryShelf::Food, names));
}

// Counts measured on the real save by the research notes (fiche_complements, objets, carte).
void CheckRealMore(const std::filesystem::path& dir) {
    const auto p = tlc::SaveContainer::Parse(Slurp(dir / "Player.sav"));
    const auto m = tlc::SaveContainer::Parse(Slurp(dir / "Mii.sav"));
    const auto a = tlc::SaveContainer::Parse(Slurp(dir / "Map.sav"));
    CHECK(p && m && a);
    if (!p || !m || !a)
        return;
    CHECK(p->Int64("MiiHistory.NextId") == 27 && p->UInt64("DailyLog.CurrentSumDay") == 20801u);
    const auto island = tlc::DecodeIsland(&*p, &*m, &*a);
    CHECK(island.today && island.today->year == 2026 && island.today->month == 12 && island.today->day == 14);
    CHECK(island.history && island.history->size() == 27);
    std::size_t goods_lines = 0;
    if (island.history) {
        std::uint64_t previous = 0;
        for (std::size_t i = 0; i < island.history->size(); ++i) {
            const auto& h = (*island.history)[i];
            CHECK(h.id == std::int64_t(i) && h.time && *h.time >= previous);
            previous = h.time.value_or(previous);
            goods_lines += h.item_kind == tlc::Murmur3("Goods");
        }
    }
    CHECK(goods_lines == 2);
    CHECK(island.residents && island.residents->size() == 5);
    std::size_t given = 0, ranked = 0, special = 0, targets = 0, looks = 0;
    std::vector<std::int32_t> fullness;
    std::vector<std::size_t> worn;
    for (const auto& r : island.residents.value_or(std::vector<tlc::Resident>{})) {
        CHECK(r.birth_year && *r.birth_year >= 1962 && *r.birth_year <= 2005);
        CHECK(r.given_food && r.given_food->size() == 1024);
        given += r.given_food ? std::size_t(std::ranges::count(*r.given_food, true)) : 0;
        for (const auto id : r.food.ranked.value_or(std::array<std::uint32_t, 3>{}))
            ranked += id != 0;
        for (const auto& id : {r.food.ultra_best, r.food.best, r.food.worst, r.food.ultra_worst})
            special += id.value_or(0) != 0;
        fullness.push_back(r.fullness.value_or(-1));
        worn.push_back(r.outfit ? r.outfit->size() : 99);
        for (const auto t : r.trouble_targets.value_or(std::array{-2, -2, -2, -2}))
            targets += t != -1;
        looks += r.char_info.has_value();
    }
    CHECK(given == 5 && ranked == 5 && special == 20 && targets == 1 && looks == 5);
    CHECK((fullness == std::vector<std::int32_t>{30, 30, 0, 30, 80}));
    CHECK((worn == std::vector<std::size_t>{4, 1, 4, 1, 1}));
    CHECK(island.placed && island.placed->size() == 173 && island.objects.size() == 173);
    std::map<std::int32_t, int> turns;
    std::vector<std::int32_t> links;
    for (const auto& o : island.placed.value_or(std::vector<tlc::PlacedObject>{})) {
        ++turns[o.rot_y.value_or(-1)];
        if (o.link)
            links.push_back(*o.link);
    }
    CHECK((turns == std::map<std::int32_t, int>{{0, 101}, {90, 20}, {180, 25}, {270, 27}}));
    std::ranges::sort(links);
    CHECK((links == std::vector<std::int32_t>{1, 2, 3, 4, 5}));

    struct Expect {
        tlc::InventoryShelf shelf;
        std::size_t entries, obtained, stocked;
        std::int64_t total;
    };
    for (const auto& e : {Expect{tlc::InventoryShelf::Food, 8, 7, 6, 21}, Expect{tlc::InventoryShelf::Cloth, 627, 25, 5, 6},
                          Expect{tlc::InventoryShelf::Coordinate, 165, 5, 1, 1},
                          Expect{tlc::InventoryShelf::MapObject, 58, 5, 2, 5},
                          Expect{tlc::InventoryShelf::MapFloor, 12, 12, 12, 12}}) {
        const auto shelf = tlc::ReadInventory(*p, e.shelf);
        CHECK(shelf);
        if (!shelf)
            continue;
        std::size_t obtained = 0, stocked = 0;
        std::int64_t total = 0;
        for (const auto& s : *shelf) {
            obtained += s.state == tlc::ItemState::Obtained;
            if (s.count.value_or(0) > 0)
                ++stocked, total += *s.count;
        }
        CHECK(shelf->size() == e.entries && obtained == e.obtained && stocked == e.stocked && total == e.total);
        std::printf("real inventory shelf %d: %zu entries, %zu obtained, %zu in stock (%lld)\n", int(e.shelf),
                    shelf->size(), obtained, stocked, static_cast<long long>(total));
    }
    std::printf("real save more: %zu history lines, %zu placed objects, %zu food bits given\n",
                island.history ? island.history->size() : 0, island.placed ? island.placed->size() : 0, given);
}

void TestSaveMore(const char* save_dir, const char* romfs) {
    (void)romfs; // names come from the game's tables, read elsewhere
    TestContainerMore();
    TestIslandMore();
    TestInventory();
    if (save_dir)
        CheckRealMore(save_dir);
}
