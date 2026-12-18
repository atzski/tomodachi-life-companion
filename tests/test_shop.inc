// SPDX-License-Identifier: GPL-3.0-or-later
// The page "boutique" (src/shop_page.*, shop_stock.*, shop_art.*), through tests/page_test.inc. [SHOP]
// owns this file. Made-up saves and tables first (test_save_more.inc, test_catalog.inc); on the real ones,
// counts and the pictures of every state, written with what the page published.

namespace shop_test {

using namespace catalog_test;

using tlc::Murmur3;
using tlc::Screen;
using tlc::Shelf;
using tlc::shop::Store;

constexpr std::int64_t Monday = 1'797'206'400; // Monday 14 December 2026, 00:00 UTC
std::int64_t device_time = Monday;
std::int64_t DeviceTime() {
    return device_time;
}

std::vector<std::uint8_t> ClockBlob(std::int64_t utc, std::int32_t offset) {
    std::vector<std::uint8_t> out(208, 0);
    for (int i = 0; i < 8; ++i)
        out[std::size_t(0x40 + i)] = std::uint8_t(std::uint64_t(utc) >> (8 * i));
    for (int i = 0; i < 4; ++i)
        out[std::size_t(0x74 + i)] = std::uint8_t(std::uint32_t(offset) >> (8 * i));
    return out;
}

void TestDays() {
    using tlc::shop::GameDay;
    using tlc::shop::GameWeek;
    constexpr int H = 3600;
    // One hour east: local 04:59 and 05:00.
    CHECK(GameDay(Monday + 4 * H - 60, H) + 1 == GameDay(Monday + 4 * H, H));
    CHECK(GameDay(Monday + 4 * H, H) == GameDay(Monday + 28 * H - 1, H));
    CHECK(GameWeek(Monday + 4 * H - 60, H) + 1 == GameWeek(Monday + 4 * H, H)); // Sunday's night is still last week
    CHECK(GameWeek(Monday + 4 * H, H) == GameWeek(Monday + 6 * 86400, H));
    CHECK(GameWeek(Monday + 7 * 86400 + 4 * H - 1, H) == GameWeek(Monday + 4 * H, H));
    CHECK(GameDay(Monday, -11 * H) < GameDay(Monday, 5 * H) && GameDay(-1, 0) == -1 && GameDay(5 * H, 0) == 0);

    tlc::shop::Stock stock;
    stock.offset = H;
    stock.restocked = Monday + 10 * H;
    const auto day = std::size_t(Store::Food), week = std::size_t(Store::Interior);
    stock.offers[day] = stock.offers[week] = {{Shelf::Food, 1}};
    CHECK(tlc::shop::OffersHold(stock, Store::Food, Monday + 28 * H - 1) && !tlc::shop::OffersHold(stock, Store::Food, Monday + 28 * H));
    CHECK(!tlc::shop::OffersHold(stock, Store::Food, Monday + 4 * H - 1)); // the clock went back
    CHECK(tlc::shop::OffersHold(stock, Store::Interior, Monday + 6 * 86400) && !tlc::shop::OffersHold(stock, Store::Interior, Monday + 8 * 86400));
    CHECK(!tlc::shop::OffersHold(stock, Store::Clothes, Monday + 10 * H)); // nothing on offer
    stock.offset.reset();
    CHECK(!tlc::shop::OffersHold(stock, Store::Food, Monday + 10 * H)); // an unknown zone is not UTC
    stock.offset = 0, stock.restocked.reset();
    CHECK(!tlc::shop::OffersHold(stock, Store::Food, Monday + 10 * H));

    const auto good = tlc::shop::ParseGood("1:0000abcd:15:e");
    CHECK(good && good->shelf == Shelf::Cloth && good->hash == 0xabcd && good->color == 15 && good->price == 'e');
    for (const char* bad : {"", "1", "1:2:3", "1:2:3:", "9:2:3:e", "1:2:300:e", "1:zz:3:e", "1:2:3:x", "1:2:3:ee", ":::", "1::3:e"})
        CHECK(!tlc::shop::ParseGood(bad));
    CHECK(tlc::shop::StoreOf(Screen::ShopBuilding) == Store::Building && !tlc::shop::StoreOf(Screen::ShopPaper));
}

// A game with a bread, a second food, a top, an outfit, a stone, a bench and its variant, a room style.
std::map<std::string, Bytes> Game() {
    auto files = FakeGame();
    const auto table = [&](const char* name, std::vector<Value> rows) {
        files[std::string("RSDB/") + name + ".Product.100.rstbl.byml.zs"] = Zstd(BymlWriter(false).Write(List(std::move(rows))));
    };
    files["Mals/EUfr.Product.100.sarc.zs"] = files["Mals/EUen.Product.100.sarc.zs"];
    table("FoodParam", {Dict({{"Name", Str("TestBread")}, {"TemporaryId", I32(3)}, {"TextureId", I32(12)},
                              {"Type", U32(Murmur3("Food"))}, {"Price", I32(250)}}),
                        Dict({{"Name", Str("TestCake")}, {"TemporaryId", I32(1)}, {"TextureId", I32(13)},
                              {"Type", U32(Murmur3("Dessert"))}, {"Price", I32(400)}}),
                        Dict({{"Name", Str("TestTea")}, {"TemporaryId", I32(0)}, {"TextureId", I32(14)},
                              {"Type", U32(Murmur3("Drinks"))}, {"Price", I32(100)}})});
    table("MapObjectListUI", {Dict({{"__RowId", Str(Row("Component/MapObjectListUI", "ObjTest"))},
                                    {"ListSort", I32(3)}, {"ShopTabCategory", U32(1755971393u)}})});
    return files;
}

struct Facts { // of a made-up save
    std::int64_t restocked = Monday + 10 * 3600, saved = Monday + 12 * 3600;
    std::uint32_t bread = 4;
    bool euros = true;
};
tlc::SaveContainer Player(const Facts& f) {
    const auto lock = Murmur3("Lock"), fresh = Murmur3("New"), opened = Murmur3("Opened"), obtained = Murmur3("Obtained");
    MoreWriter w;
    w.Scalar(FieldType::Enum, "Player.Currency", f.euros ? Murmur3("Euro") : Murmur3("Yen"));
    w.Words(FieldType::IntArray, "Player.FoodInfo.OwnNum", {0, 0, 0, f.bread}); // tea, cake, -, bread
    w.Words(FieldType::EnumArray, "Player.FoodInfo.State", {lock, fresh, lock, obtained});
    w.Words(FieldType::UIntArray, "Player.FoodShopDailyItem.DailyFoodStringId",
            {Murmur3("TestCake"), Murmur3("TestBread"), 0, Murmur3("Unknown")});
    std::vector<std::uint32_t> own(96, 0), state(96, lock);
    state[5 * 16 + 3] = opened, state[5 * 16 + 4] = fresh;
    w.Words(FieldType::IntArray, "Player.ClothInfo.OwnInfoArray.OwnNum", own);
    w.Words(FieldType::EnumArray, "Player.ClothInfo.OwnInfoArray.State", state);
    const auto top = Murmur3("ClothTopsTest");
    w.Words(FieldType::UIntArray, "Player.ClothShopDailyItem.DailyClothInfo.ClothStringId", {top, top, 0, 0});
    w.Words(FieldType::UIntArray, "Player.ClothShopDailyItem.DailyClothInfo.Color", {4, 99, 0, 0});
    w.Words(FieldType::UIntArray, "Player.ClothShopDailyItem.DailyCoordinateInfo.CoordinateStringId", {Murmur3("Coordinate0007"), 0});
    w.Words(FieldType::IntArray, "Player.ClothShopDailyItem.DailyCoordinateInfo.Variation", {1, 0});
    w.Words(FieldType::UIntArray, "Player.BuildingInfo2.KeyHash", {Murmur3("ObjTest"), Murmur3("ObjTest_01"), Murmur3("ObjHouse")});
    w.Words(FieldType::IntArray, "Player.BuildingInfo2.OwnNum", {1, 2, 5});
    w.Words(FieldType::EnumArray, "Player.BuildingInfo2.State", {opened, obtained, obtained});
    w.Scalar(FieldType::Int, "Player.GoodsInfo2.TestRock.OwnNum", 2);
    w.Scalar(FieldType::Enum, "Player.GoodsInfo2.TestRock.State", obtained);
    w.Scalar(FieldType::Int, "Player.InteriorRoomStyleInfo.Testroom01.OwnNum", 0);
    w.Scalar(FieldType::Enum, "Player.InteriorRoomStyleInfo.Testroom01.State", lock);
    w.Scalar(FieldType::UInt, "Player.RoomStyleWeeklyItem.RoomStyleVariationGroupStringId", Murmur3("Testroom00"));
    w.Words(FieldType::UIntArray, "Player.ItemShopDisplayItem.ItemShopDisplayUgcGoodsHash", {0, 0, 0, 0, 0});
    w.Scalar64(FieldType::UInt64, "Player.CommonDailyItem.LastUpdateTime", std::uint64_t(f.restocked));
    w.Blob("Player.LastClockSnapshot", ClockBlob(f.saved, 3600));
    return *tlc::SaveContainer::Parse(w.Build());
}

void TestStock() {
    const auto files = Game();
    const auto read = ReaderOf(files);
    const auto tables = tlc::Catalog::Load(read, "EUfr");
    CHECK(tables && tables->Language() == "EUfr");
    if (!tables)
        return;
    const auto stock = tlc::shop::ReadStock(Player({}), *tables, read, 7);
    const auto& food = stock->goods[std::size_t(Store::Food)];
    // The cake is only on offer ("New"): not a discovered food. The tea is locked.
    CHECK(stock->generation == 7 && food.size() == 1 && food[0].hash == Murmur3("TestBread") && food[0].count == 4);
    CHECK(!food.empty() && food[0].key.ends_with(":0:e") && food[0].category == 0);
    const auto& daily = stock->offers[std::size_t(Store::Food)]; // an empty slot and an unknown food are left out
    CHECK(daily.size() == 2 && daily[0].hash == Murmur3("TestCake") && daily[0].fresh && daily[0].count == 0 &&
          daily[0].category == 1 && daily[1].count == 4 && !daily[1].fresh);
    const auto& clothes = stock->goods[std::size_t(Store::Clothes)];
    CHECK(clothes.size() == 1 && clothes[0].color == 3 && clothes[0].category == 1);
    const auto& pieces = stock->offers[std::size_t(Store::Clothes)]; // the outfit first; the colour 99 is refused
    CHECK(pieces.size() == 2 && pieces[0].shelf == Shelf::Coordinate && pieces[0].color == 1 &&
          pieces[0].key.ends_with(":1:n") && pieces[1].color == 4 && pieces[1].fresh);
    const auto& objects = stock->goods[std::size_t(Store::Building)]; // one tile for the bench and its variant
    CHECK(objects.size() == 1 && objects[0].hash == Murmur3("ObjTest") && objects[0].count == 3 && objects[0].category == 2);
    const auto& stones = stock->goods[std::size_t(Store::Treasure)];
    CHECK(stones.size() == 1 && stones[0].count == 2 && stones[0].key.ends_with(":s"));
    CHECK(stock->goods[std::size_t(Store::Interior)].empty()); // locked, and on offer this week
    CHECK(stock->offers[std::size_t(Store::Interior)].size() == 1 && stock->goods[std::size_t(Store::Goods)].empty());
    CHECK(stock->creations == false && stock->offset == 3600 && stock->saved == Monday + 12 * 3600);
    // Another currency: the same goods, no price on anything.
    const auto yen = tlc::shop::ReadStock(Player({.euros = false}), *tables, read, 8);
    for (const auto* lists : {&yen->goods, &yen->offers})
        for (const auto& list : *lists)
            for (const auto& g : list)
                CHECK(g.key.ends_with(":n"));
    // An empty save: nothing, and nothing known.
    MoreWriter empty;
    empty.Scalar(FieldType::Int, "Player.Nothing", 0);
    const auto none = tlc::shop::ReadStock(*tlc::SaveContainer::Parse(empty.Build()), *tables, read, 9);
    CHECK(!none->restocked && !none->saved && !none->offset && !none->creations);
    for (std::size_t s = 0; s < tlc::shop::StoreCount; ++s)
        CHECK(none->goods[s].empty() && none->offers[s].empty());
}

// The module's side of a picture, with the game's files read from a folder or made up.
class Draws final : public tlc::PageDraw {
public:
    std::shared_ptr<const tlc::GameArt> art;
    std::shared_ptr<const tlc::Catalog> tables;
    std::shared_ptr<const tlc::Messages> words;
    tlc::RomReader read;
    mutable std::map<std::string, std::shared_ptr<const tlc::Picture>> icons;
    const tlc::GameArt& Art() const override { return *art; }
    tlc::RomReader Rom() const override { return read; }
    tlc::IconSource Icons() const override {
        return [this](const std::string& path, int side) {
            auto& kept = icons[path + "@" + std::to_string(side)];
            if (!kept)
                if (auto p = tlc::IconPicture(read, path, Astc(), side))
                    kept = std::make_shared<const tlc::Picture>(std::move(*p));
            return kept;
        };
    }
    std::shared_ptr<const tlc::Catalog> Tables() const override { return tables; }
    std::shared_ptr<const tlc::Messages> Words() const override { return words; }
    tlc::Lang Language() const override { return tlc::Lang::EUfr; }
    tlc::AstcDecoder Astc() const override { return {&EdenAstc, nullptr}; }
};

// The page in front of a fake module: ticks, and the stock read when the page asks for it.
struct Scene {
    tlc::ShopPage page;
    page_test::Tick tick;
    Draws& draws;
    tlc::Island island;
    std::uint32_t generation = 0;
    std::function<void()> each; // after every tick
    bool blind = false;         // the game's picture is not read any more
    std::optional<tlc::SaveContainer> mii, map; // the other files of the save, when they say something

    explicit Scene(Draws& d) : draws{d} { page.clock = &DeviceTime; }
    void Save(const tlc::SaveContainer& player, bool watched = true) {
        const std::function<std::optional<tlc::ByteVector>(const std::string&)> file = [](const std::string&) {
            return std::optional<tlc::ByteVector>{};
        };
        page.Save({++generation, island, player, mii ? *mii : player, map ? *map : player, file, watched});
        tick.generation = generation;
    }
    void Look(Screen settled, Screen seen) {
        tick.context.screen = settled;
        tick.context.seen.screen = seen;
        tick.context.seen_at = tick.now + 1; // a reading of its own
        tick.context.can_see = true;
    }
    void Run(int ticks) {
        for (int i = 0; i < ticks; ++i) {
            tick.Next();
            if (tick.context.seen_at && !blind && tick.now - tick.context.seen_at > 600'000)
                tick.context.seen_at = tick.now; // another reading, of the same screen
            page.Publish(tick);
            if (tick.texts.contains("shop.stock"))
                (void)page.Draw(draws, tick.texts["shop.stock"].substr(std::strlen("module:tlc:shop:")));
            if (each)
                each();
        }
    }
    bool Act(const char* action, std::int64_t argument = 0) { return page.Act(tick, action, argument); }
};

void TestPage() {
    const auto files = Game();
    Draws draws;
    draws.read = ReaderOf(files);
    draws.tables = std::make_shared<const tlc::Catalog>(*tlc::Catalog::Load(draws.read, "EUfr"));
    device_time = Monday + 13 * 3600;
    Scene s{draws};
    auto& v = s.tick.ints;
    s.Run(1);
    CHECK(v["shop.live"] == 0 && v["shop.which"] == -1 && v["shop.has_store"] == 0 && v["shop.n1"] == 0);

    // By hand, away from the shop: the discovered goods, no offer, though the day is the right one.
    s.tick.can_build = true;
    s.page.Choose(Screen::ShopFood);
    s.Save(Player({}));
    s.Run(40);
    CHECK(v["shop.list_fx"] == 255 && v["shop.have_fx"] == 0); // nothing seen of the game yet
    s.Look(Screen::Unknown, Screen::Island);
    s.Run(40);
    CHECK(v["shop.live"] == 0 && v["shop.which"] == 0 && v["shop.has_store"] == 1);
    CHECK(v["shop.n1"] == 1 && v["shop.n0"] == 0 && v["shop.n2"] == 0 && v["shop.flyer"] == 0 && v["shop.grid_dy"] == 0);
    CHECK(v["shop.list_fx"] == 255 && v["shop.have_fx"] == 255 && s.tick.texts["shop.h0"] == "module:tlc:shop:have:4#1");
    CHECK(s.tick.texts["shop.t0"].starts_with("module:tlc:shop:tile:0:0:") && !s.tick.texts.contains("shop.sheet"));
    CHECK(v["shop.bars"] == 0 && v["shop.rule"] == 0 && v["shop.guide"] == 0);
    CHECK(!s.Act("shop_offer", 0) && !s.Act("shop_bar", 0) && !s.Act("shop_good", 1) && !s.Act("shop_good", -1));
    CHECK(!s.Act("shop_build") && !s.Act("shop_step", 1) && !s.Act("shop_nothing") && s.tick.opened == -1);

    // Inside the shop: the flyer comes over them, after the list has gone.
    const auto page = v["shop.page"];
    s.Look(Screen::ShopFood, Screen::ShopFood);
    s.Run(2);
    CHECK(v["shop.list_fx"] < 255 && v["shop.paper_fx"] == 255 && v["shop.flyer"] == 0);
    s.Run(20);
    CHECK(v["shop.flyer"] == 2 && v["shop.list_fx"] == 255 && v["shop.grid_dy"] > tlc::shop::FlyerHeight && v["shop.rule"] == 1);
    CHECK(v["shop.page"] == page + 1 && s.tick.texts["shop.on0"] == "module:tlc:shop:new:EUfr#1" && !s.tick.texts.contains("shop.on1"));
    CHECK(!s.tick.texts.contains("shop.oh0") && s.tick.texts["shop.oh1"] == "module:tlc:shop:have:4#1");
    CHECK(s.tick.texts["shop.sheet"].starts_with("module:tlc:shop:flyer:0:"));
    // At 5:00 they leave, and so they do when the clock is of another day.
    device_time = Monday + 28 * 3600 - 1;
    s.Run(20);
    CHECK(v["shop.flyer"] == 2);
    device_time += 1;
    s.Run(20);
    CHECK(v["shop.flyer"] == 0 && v["shop.n1"] == 1 && v["shop.grid_dy"] == 0);
    device_time = Monday + 13 * 3600;
    s.Run(20);
    CHECK(v["shop.flyer"] == 2);

    // The card: the veil at once, the thing once its picture is here, the next one by sliding.
    s.tick.here = false;
    CHECK(s.Act("shop_offer", 0));
    s.Run(3);
    CHECK(v["shop.has_card"] == 1 && v["shop.veil"] > 0 && v["shop.card_fx"] == 0 && !s.tick.texts.contains("shop.card"));
    s.tick.here = true;
    s.Run(12);
    CHECK(v["shop.card_fx"] == 255 && v["shop.card_s"] == 1000 && v["shop.veil"] == tlc::motion::VeilAlpha);
    CHECK(s.tick.texts["shop.card"].starts_with("module:tlc:shop:card:0:0:") && v["shop.left_fx"] == 0 && v["shop.right_fx"] == 255);
    CHECK(!s.Act("shop_step", -1) && s.Act("shop_step", 1));
    s.Run(2);
    CHECK(v["shop.card_dx"] < 0 && v["shop.body_fx"] < 255 && v["shop.card_fx"] == 255);
    s.Run(12);
    CHECK(v["shop.card_dx"] == 0 && v["shop.body_fx"] == 255 && s.tick.texts["shop.card"].starts_with("module:tlc:shop:card:4:0:"));
    CHECK(v["shop.left_fx"] == 255 && v["shop.right_fx"] == 0);
    CHECK(s.Act("shop_close"));
    s.Run(12);
    CHECK(v["shop.has_card"] == 0 && v["shop.veil"] == 0 && !s.tick.texts.contains("shop.card"));

    // The question before buying hides the shop: the counts may be old from now on, until a save written after it.
    s.Look(Screen::ShopFood, Screen::Unknown);
    s.Run(12);
    CHECK(v["shop.have_fx"] == 0 && v["shop.list_fx"] == 255 && !s.tick.texts.contains("shop.oh1") && v["shop.flyer"] == 2);
    s.Look(Screen::ShopFood, Screen::ShopFood);
    s.Run(60);
    s.Save(Player({.bread = 5})); // one second later: perhaps written before it
    s.Run(60);
    CHECK(v["shop.have_fx"] == 0);
    s.Run(6 * 60);
    s.Save(Player({.bread = 6}));
    s.Run(60);
    CHECK(v["shop.have_fx"] == 255 && s.tick.texts["shop.oh1"] == "module:tlc:shop:have:6#1" && v["shop.list_fx"] == 255);
    // [LIVE] Bought under our eyes: the game's own number, question or not, long before a save; without the game, as before.
    {
        const auto more = Player({.bread = 7});
        s.page.Owned(&more, true);
        s.Look(Screen::ShopFood, Screen::Unknown);
        s.Run(60);
        CHECK(v["shop.have_fx"] == 255 && v["shop.list_fx"] == 255);
        s.Look(Screen::ShopFood, Screen::ShopFood);
        s.Run(60);
        CHECK(v["shop.have_fx"] == 255 && s.tick.texts["shop.oh1"] == "module:tlc:shop:have:7#1");
        s.page.Owned(nullptr, false);
        s.Run(60);
        CHECK(v["shop.have_fx"] == 0);
        s.Run(6 * 60);
        s.Save(Player({.bread = 6}));
        s.Run(60);
        CHECK(v["shop.have_fx"] == 255 && s.tick.texts["shop.oh1"] == "module:tlc:shop:have:6#1");
    }
    // Opened while the count is unknown, a card has none.
    s.Look(Screen::ShopFood, Screen::Unknown);
    s.Run(1);
    CHECK(s.Act("shop_good", 0));
    s.Run(12);
    CHECK(s.tick.texts["shop.card"].starts_with("module:tlc:shop:card:0:0:"));
    s.Look(Screen::Unknown, Screen::Island); // out of the shop: the offers and the card go
    s.Run(40);
    CHECK(v["shop.flyer"] == 0 && v["shop.n1"] == 1 && v["shop.has_card"] == 0 && v["shop.which"] == 0 && v["shop.live"] == 0);

    // Another shop, hidden then shown: its paper first, never the old list in it.
    s.Look(Screen::ShopTreasure, Screen::ShopTreasure);
    s.Run(3);
    CHECK(v["shop.which"] == 5 && v["shop.live"] == 1 && v["shop.list_fx"] < 255 && v["shop.paper_fx"] == 255);
    CHECK(v["shop.has_under"] == 1 || v["shop.paper_fx"] == 255); // never the bare ground between two shops
    s.Run(30);
    CHECK(v["shop.has_under"] == 0 && v["shop.paper_fx"] == 255 && v["shop.n2"] == 1 && v["shop.n1"] == 0 && s.tick.texts["shop.t0"].ends_with(":s#1"));
    s.Look(Screen::Unknown, Screen::Island); // what it gives is told inside it only
    s.Run(30);
    CHECK(v["shop.n2"] == 1 && s.tick.texts["shop.t0"].ends_with(":n#1"));
    s.Look(Screen::ShopInterior, Screen::ShopInterior);
    s.Run(40);
    CHECK(v["shop.week"] == 1 && v["shop.n0"] == 0 && v["shop.rule"] == 0 && s.tick.texts["shop.sheet"].starts_with("module:tlc:shop:week:6:"));
    s.Look(Screen::ShopClothes, Screen::ShopClothes);
    s.Run(40);
    CHECK(v["shop.offers"] == 2 && v["shop.n2"] == 1 && v["shop.week"] == 0 && s.tick.texts["shop.o0"].starts_with("module:tlc:shop:offer:2:"));
    s.Look(Screen::ShopGoods, Screen::ShopGoods);
    s.Run(40);
    CHECK(v["shop.guide"] == 1 && v["shop.n2"] == 0 && v["shop.offers"] == 0);
    s.Look(Screen::ShopBuilding, Screen::ShopBuilding);
    s.Run(40);
    CHECK(v["shop.has_build"] == 1 && v["shop.n1"] == 1 && s.Act("shop_build") && s.tick.opened == tlc::nav::Build);
    s.tick.can_build = false; // an island that page cannot show
    s.Run(1);
    CHECK(v["shop.has_build"] == 0 && !s.Act("shop_build"));

    // A save read while we watch tells how far the console's clock is from this device's.
    s.Look(Screen::ShopFood, Screen::ShopFood);
    s.Save(Player({.restocked = Monday + 34 * 3600, .saved = device_time + 86400}));
    s.Run(160);
    CHECK(v["shop.flyer"] == 2);

    // Hidden: nothing moves, nothing is open; shown again, it comes in.
    s.tick.shown = false;
    s.Run(3);
    CHECK(v["shop.paper_fx"] == 0 && !s.tick.texts.contains("shop.stock") && !s.Act("shop_good", 0));
    s.tick.shown = true;
    s.tick.here = false;
    s.Run(10);
    CHECK(v["shop.paper_fx"] == 0);
    s.Run(260); // a paper that never comes does not keep the goods away
    CHECK(v["shop.paper_fx"] == 255 && v["shop.n1"] == 1);
}

// --- What helps to choose ---

using tlc::shop::Mark;
using tlc::shop::Person;
using tlc::shop::Ware;

tlc::Resident Somebody(std::uint32_t slot, std::string name, std::int32_t fullness, std::vector<bool> given) {
    tlc::Resident r{};
    r.slot = slot, r.name = std::move(name), r.fullness = fullness, r.given_food = std::move(given);
    r.personality = 5;
    return r;
}
// Two who share a house and one alone. The save's tables: index 0 tea, 1 cake, 3 bread; the top is 5, the outfit 7.
tlc::Island Trio() {
    tlc::Island island;
    auto a = Somebody(0, "Mii A", 80, {false, true, false, true});
    auto b = Somebody(1, "Mii B", 20, {false, false, false, true});
    auto c = Somebody(2, "Mii C", 50, {false, false, false, false});
    const auto cake = Murmur3("TestCake"), bread = Murmur3("TestBread");
    a.food.best = cake, a.food.ranked = std::array<std::uint32_t, 3>{bread, cake, 0};
    a.food.worst = bread; // ranked and hated at once: hated
    b.food.ultra_best = cake, b.food.ranked = std::array<std::uint32_t, 3>{bread, 0, 0}; // the cake was never given
    c.food.worst = bread;                                                                // nor anything to this one
    a.outfit = std::vector<tlc::Garment>{{tlc::ClothPart::Tops, Murmur3("ClothTopsTest"), 3}};
    c.outfit = std::vector<tlc::Garment>{{tlc::ClothPart::Coordinate, Murmur3("Coordinate0007"), 1}};
    island.residents = {a, b, c};
    return island;
}
tlc::SaveContainer Belongings(std::uint32_t top_colours, bool cut = false) {
    MoreWriter w;
    std::vector<std::uint32_t> clothes(tlc::shop::ClothSlots * 70, 0), outfits(tlc::shop::OutfitSlots * 70, 0);
    clothes[5] = top_colours;
    if (cut)
        clothes.pop_back();
    w.Words(FieldType::UIntArray, "Mii.Belongings.ClothOwnInfo", clothes);
    w.Words(FieldType::UIntArray, "Mii.Belongings.CoordinateOwnInfo", outfits);
    std::vector<std::uint32_t> homes(70, 0xFFFFFFFFu), rooms(70, 0);
    homes[0] = homes[1] = 40, homes[2] = 41, rooms[1] = 2;
    w.Words(FieldType::IntArray, "Mii.Location.HouseMapId", homes);
    w.Words(FieldType::IntArray, "Mii.Location.RoomIndex", rooms);
    return *tlc::SaveContainer::Parse(w.Build());
}
tlc::SaveContainer Houses(std::uint32_t alone = 0) { // `alone`: the style in the house nobody shares
    MoreWriter w;
    std::vector<std::uint32_t> ids(70, 0), styles(70 * 9, 0);
    ids[3] = 40, ids[6] = 41;
    styles[3 * 9 + 0] = 99;                       // the living room: nobody's
    styles[3 * 9 + 3] = Murmur3("Testroom01");    // the third bedroom
    styles[6 * 9 + 1] = alone;
    w.Words(FieldType::IntArray, "House.MapId", ids);
    w.Words(FieldType::UIntArray, "House.RoomSettings.BaseStyleId", styles);
    return *tlc::SaveContainer::Parse(w.Build());
}
// The same player, the top obtained in colour 2, in stock in none; nobody has had its colour 3 ("Opened").
tlc::SaveContainer Dresser() {
    MoreWriter w;
    const auto lock = Murmur3("Lock"), obtained = Murmur3("Obtained");
    std::vector<std::uint32_t> own(96, 0), state(96, lock);
    state[5 * 16 + 2] = obtained;
    w.Words(FieldType::IntArray, "Player.ClothInfo.OwnInfoArray.OwnNum", own);
    w.Words(FieldType::EnumArray, "Player.ClothInfo.OwnInfoArray.State", state);
    std::vector<std::uint32_t> sets(8 * 16, 0), sets_state(8 * 16, lock);
    w.Words(FieldType::IntArray, "Player.CoordinateInfo.OwnInfoArray.OwnNum", sets);
    w.Words(FieldType::EnumArray, "Player.CoordinateInfo.OwnInfoArray.State", sets_state);
    return *tlc::SaveContainer::Parse(w.Build());
}

void TestMarks() {
    const auto files = Game();
    const auto tables = *tlc::Catalog::Load(ReaderOf(files), "EUfr");
    const auto island = Trio();
    const auto player = Dresser();
    const auto raw = tlc::shop::GatherPeople(island, Belongings(1u << 2 | 1u << 3), Houses());
    CHECK(raw.size() == 3 && !raw[0].room && !raw[1].room && raw[2].room == 0u);
    CHECK(!raw[0].facade && !raw[1].facade && raw[2].facade == 5); // a shared house: whose room is which is not known
    CHECK(tlc::shop::GatherPeople(island, Belongings(0), Houses(99))[2].room == 99u);
    auto people = tlc::shop::ReadPeople(raw, player, tables);
    const auto cake = Murmur3("TestCake"), bread = Murmur3("TestBread");
    CHECK(people[0].liked == std::vector{cake} && people[0].hated == std::vector{bread});
    CHECK(people[1].liked == std::vector{bread} && people[1].hated.empty()); // its favourite was never given: not a word
    CHECK(people[2].liked.empty() && people[2].hated.empty());
    const auto food = [&](const char* name, std::uint32_t index) {
        Ware w;
        w.good.shelf = Shelf::Food, w.good.hash = Murmur3(name), w.index = index;
        return w;
    };
    const auto mark = [&](std::size_t who, const Ware& w, Store store) { return tlc::shop::MarkOf(people[who], w, store); };
    CHECK(mark(0, food("TestBread", 3), Store::Food) == Mark::Bad && mark(0, food("TestCake", 1), Store::Food) == Mark::Like);
    CHECK(mark(1, food("TestCake", 1), Store::Food) == Mark::New && mark(1, food("TestBread", 3), Store::Food) == Mark::Like);
    CHECK(mark(2, food("TestBread", 3), Store::Food) == Mark::New); // hated, and not a sign of it
    CHECK(mark(0, food("TestTea", 0), Store::Food) == Mark::New && mark(0, food("TestTea", 900), Store::Food) == Mark::None);
    auto unread = people[0];
    unread.given.reset();
    CHECK(tlc::shop::MarkOf(unread, food("TestCake", 1), Store::Food) == Mark::None);

    // The wardrobe: only what the player has had. Colour 3 is set for that resident, not known to the player: the
    // clothes every resident comes with.
    CHECK(people[0].wardrobe && people[0].wardrobe->size() == 1 && people[0].wardrobe->front().color == 2);
    const auto all = tlc::shop::WardrobeOf(people[0], -1);
    CHECK(all.size() == 1 && all[0].good.key.ends_with(":2:n") && tlc::shop::WardrobeOf(people[0], 4).empty());
    CHECK(tlc::shop::WardrobeOf(people[0], 1).size() == 1 && people[1].wardrobe && people[1].wardrobe->empty());
    auto top = all[0];
    CHECK(mark(0, top, Store::Clothes) == Mark::Has && mark(1, top, Store::Clothes) == Mark::None);
    top.good.color = 4; // the same in a colour they have not: no sign, theirs is shown beside
    CHECK(mark(0, top, Store::Clothes) == Mark::None);
    const auto card = tlc::shop::CardOf(people[0], Store::Clothes, &top, true);
    CHECK(card.pieces.size() == 2 && card.pieces[0].color == 3 && card.pieces[1].color == 2 && !card.fullness);
    CHECK(tlc::shop::CardOf(people[2], Store::Clothes, &top, true).pieces.size() == 1); // an outfit hides the rest
    CHECK(!tlc::shop::ReadPeople(tlc::shop::GatherPeople(island, Belongings(4, true), Houses()), player, tables)[0].wardrobe);
    CHECK(tlc::shop::GatherPeople(island, player, player)[2].room == std::nullopt);

    // The card says nothing else, and its print tells two cards apart.
    const auto a = tlc::shop::CardOf(people[0], Store::Food, nullptr, true), b = tlc::shop::CardOf(people[0], Store::Food, nullptr, false);
    CHECK(a.fullness == 80 && !b.fullness && a.foods == b.foods && tlc::shop::PrintOf(a) != tlc::shop::PrintOf(b));
    CHECK(tlc::shop::CardOf(people[2], Store::Interior, nullptr, true).facade == 5 && !tlc::shop::CardOf(people[0], Store::Interior, nullptr, true).facade);

    // Nothing to show beside the face, if only for now: it takes the middle. Not there for that article alone: it stays.
    const auto blank = tlc::shop::CardOf(people[2], Store::Food, nullptr, false);
    CHECK(!blank.fullness && blank.foods.empty() && blank.alone); // the face takes the middle
    auto shoes = all[0];
    shoes.good.category = 7;
    const auto barefoot = tlc::shop::CardOf(people[0], Store::Clothes, &shoes, true);
    CHECK(!barefoot.alone && tlc::shop::CardOf(people[1], Store::Clothes, nullptr, true).alone && tlc::shop::CardOf(people[0], Store::Interior, nullptr, true).alone);

    // Rooms: the group, whatever its colour.
    people[1].room = Murmur3("Testroom01"), people[0].room = 0;
    Ware room;
    room.good.shelf = Shelf::RoomStyle, room.good.hash = 1, room.family = {1, Murmur3("Testroom01")};
    CHECK(mark(1, room, Store::Interior) == Mark::Has && mark(0, room, Store::Interior) == Mark::None);
    CHECK(tlc::shop::MarkOf(room, Store::Interior) == Mark::None);
    room.owned = true;
    CHECK(tlc::shop::MarkOf(room, Store::Interior) == Mark::Has && tlc::shop::MarkOf(room, Store::Food) == Mark::None);
    CHECK(tlc::shop::WaresFor(people[1], {food("a", 0), room}, Store::Interior)[0].good.hash == Murmur3("Testroom01"));

    // Who comes first: the emptiest; for a dish, who likes it, then who could, then the others.
    const auto rest = tlc::shop::OrderOf(people, Store::Food);
    CHECK(rest == (std::vector<std::size_t>{1, 2, 0}));
    CHECK(tlc::shop::OrderFor(people, rest, food("TestBread", 3), Store::Food) == (std::vector<std::size_t>{1, 2, 0}));
    CHECK(tlc::shop::OrderFor(people, rest, food("TestCake", 1), Store::Food) == (std::vector<std::size_t>{0, 1, 2}));
    CHECK(tlc::shop::OrderOf(people, Store::Clothes) == (std::vector<std::size_t>{0, 1, 2}));

    // Every number of residents stands on the page, or scrolls.
    using tlc::shop::Seat;
    for (std::size_t n = 0; n <= 70; ++n)
        for (const auto store : {Store::Food, Store::Clothes, Store::Interior}) {
            const auto g = tlc::shop::LayOut(n, store);
            const auto& s = tlc::shop::Seats[std::size_t(g.seat)];
            CHECK(g.seat == (n <= 3 ? Seat::Large : n <= 6 ? Seat::Medium : n <= 15 || store == Store::Interior ? Seat::Small : Seat::Tiny));
            CHECK(tlc::shop::Scrolls(n) || g.bottom <= tlc::shop::TipTop);
            CHECK(g.dy >= 0 && s.columns * s.width + (s.columns - 1) * s.gap <= tlc::shop::PageWidth - 40);
            CHECK(g.shift.empty() || (g.shift.size() == n && g.shift.back() > 0));
        }
}

// What the page opens with is asked for while it is coming; turned to, it comes in at once, even when the pictures sent
// meanwhile have changed the end of the keys. By hand and not ready: its paper and its name do not wait for the list.
void TestComing() {
    const auto files = Game();
    Draws draws;
    draws.read = ReaderOf(files);
    draws.tables = std::make_shared<const tlc::Catalog>(*tlc::Catalog::Load(draws.read, "EUfr"));
    device_time = Monday + 13 * 3600;
    const auto asked = [](const Scene& s, std::string_view part) {
        const auto keys = s.page.Opening();
        return std::ranges::any_of(keys, [&](const auto& k) { return k.find(part) != std::string::npos; });
    };
    {
        Scene s{draws};
        s.tick.shown = false, s.tick.lang = tlc::Lang::EUfr;
        s.island = Trio();
        s.Look(Screen::Unknown, Screen::Island);
        s.Save(Player({}));
        s.Run(5);
        CHECK(s.page.Opening().empty() && !s.page.Loaded(s.tick) && !s.tick.texts.contains("shop.stock"));
        s.tick.coming = true;
        s.Look(Screen::ShopFood, Screen::ShopFood);
        s.Run(1);
        CHECK(asked(s, "shop:stock:") && !s.page.Loaded(s.tick));
        s.Run(3);
        CHECK(!asked(s, "shop:stock:") && asked(s, "shop:paper:0#1") && asked(s, "shop:head:0#1") && asked(s, "shop:rise:0#1") && asked(s, "shop:who:0:"));
        CHECK(s.page.Loaded(s.tick) && s.tick.ints["shop.paper_fx"] == 0);
        s.tick.away = "shop:who:";
        CHECK(!s.page.Loaded(s.tick));
        s.tick.away.clear();
        s.tick.tag = "#2"; // the last of them was sent: the next keys are others
        s.tick.away = "#2";
        s.tick.shown = true, s.tick.coming = false;
        s.Run(5);
        CHECK(s.tick.ints["shop.paper_fx"] > 0 && s.tick.ints["shop.people_fx"] > 0 && s.tick.texts["shop.paper"] == "module:tlc:shop:paper:0#1");
        s.tick.away.clear();
        s.Run(20);
        CHECK(s.tick.ints["shop.people_fx"] == 255 && s.tick.texts["shop.paper"] == "module:tlc:shop:paper:0#2" && s.page.Opening().empty());
    }
    Scene s{draws};
    s.Look(Screen::Unknown, Screen::Island);
    s.page.Choose(Screen::ShopFood);
    s.Save(Player({}));
    s.tick.away = "shop:tile:";
    s.Run(20);
    CHECK(s.tick.ints["shop.paper_fx"] == 255 && s.tick.ints["shop.list_fx"] == 0);
    s.tick.away.clear();
    s.Run(5);
    CHECK(s.tick.ints["shop.paper_fx"] == 255 && s.tick.ints["shop.list_fx"] > 0 && s.tick.ints["shop.list_fx"] < 255);
}

void TestChoice() {
    const auto files = Game();
    Draws draws;
    draws.read = ReaderOf(files);
    draws.tables = std::make_shared<const tlc::Catalog>(*tlc::Catalog::Load(draws.read, "EUfr"));
    device_time = Monday + 13 * 3600;
    Scene s{draws};
    auto& v = s.tick.ints;
    auto& t = s.tick.texts;
    s.each = [&] { // anti-spoiler: never a taste, a thing or a mark that the player could not know
        for (const auto& [name, key] : t)
            CHECK(!key.starts_with("module:tlc:shop:mark:") || name.starts_with("shop.mark") || name.starts_with("shop.wm"));
    };
    CHECK(!s.page.Helps(Screen::ShopFood) && !s.page.Helps(Screen::ShopClothes));
    s.Look(Screen::Unknown, Screen::Island);
    s.page.Choose(Screen::ShopFood);
    s.island = Trio();
    for (auto& r : *s.island.residents) // nothing known of them that helps with food
        r.fullness.reset(), r.given_food = std::vector<bool>(4, false);
    s.Save(Player({}));
    CHECK(!s.page.Helps(Screen::ShopFood) && s.page.Helps(Screen::ShopClothes) && !s.page.Helps(Screen::ShopInterior)); // no house is read
    s.mii = Belongings(0), s.map = Houses();
    s.Save(Player({}));
    CHECK(s.page.Helps(Screen::ShopInterior));
    CHECK(!s.page.Helps(Screen::ShopBuilding) && !s.page.Helps(Screen::ShopGoods) && !s.page.Helps(Screen::ShopTreasure));
    // Nothing was ever given: the stomachs alone help, as long as they may be shown.
    for (auto& r : *s.island.residents)
        r.fullness = 40;
    s.Save(Player({}));
    s.Run(1);
    CHECK(s.page.Helps(Screen::ShopFood));
    device_time += 7200;
    s.Run(1);
    CHECK(!s.page.Helps(Screen::ShopFood) && s.page.Helps(Screen::ShopClothes));
    device_time -= 7200;
    s.island = Trio();
    s.Save(Player({}));
    CHECK(s.page.Helps(Screen::ShopFood));
    s.Run(40);
    // By hand, outside the shop: the list, as ever.
    CHECK(v["shop.list"] == 1 && v["shop.low"] == 1 && v["shop.high"] == 0 && v["shop.n1"] == 1 && v["shop.pa0"] == 0 && v["shop.ca"] == 0);
    CHECK(!s.Act("shop_who", 0) && !s.Act("shop_ware", 0) && !s.Act("shop_tip"));

    s.Look(Screen::ShopFood, Screen::ShopFood);
    s.Run(40);
    CHECK(v["shop.list"] == 0 && v["shop.low"] == 0 && v["shop.high"] == 1 && v["shop.n1"] == 0 && v["shop.flyer"] == 0);
    CHECK(v["shop.pa0"] == 3 && v["shop.pb0"] == 0 && v["shop.ca"] == 2 && v["shop.cb"] == 0 && v["shop.old"] == 0);
    CHECK(v["shop.people_fx"] == 255 && v["shop.wares_fx"] == 255 && t["shop.foot"].starts_with("module:tlc:shop:rise:0"));
    CHECK(t["shop.who0"].starts_with("module:tlc:shop:who:0:0:1:") && t["shop.who1"].starts_with("module:tlc:shop:who:0:0:2:")); // B, the emptiest
    CHECK(!t.contains("shop.mark0") && !t.contains("shop.wm0") && !s.Act("shop_good", 0) && !s.Act("shop_offer", 0));

    // An article: what it is to each; its name; the same touch takes it back.
    const auto at_rest = t["shop.who0"];
    CHECK(s.Act("shop_ware", 1)); // the bread
    s.Run(30);
    CHECK(t["shop.mark0"].ends_with("mark:56:1#1") && t["shop.mark1"].ends_with("mark:56:2#1") && t["shop.mark2"].ends_with("mark:56:4#1"));
    CHECK(v["shop.pick_ca"] == 1 && v["shop.pick_x"] == v["shop.wx1"] + 140 && v["shop.mark_fx"] == 255 && t["shop.who0"] == at_rest);
    CHECK(t["shop.tip"].starts_with("module:tlc:shop:tip:0:"));
    CHECK(s.Act("shop_ware", 1));
    s.Run(30);
    CHECK(!t.contains("shop.mark0") && v["shop.pick_ca"] == 0 && v["shop.has_tip"] == 0);
    // Its card, from its name.
    CHECK(!s.Act("shop_tip") && s.Act("shop_ware", 0) && s.Act("shop_tip"));
    s.Run(12);
    CHECK(v["shop.has_card"] == 1 && t["shop.card"].starts_with("module:tlc:shop:card:") && s.Act("shop_close"));
    s.Run(12);

    // A resident: what each article is to them; an article after a resident takes their place.
    CHECK(s.Act("shop_who", 2));
    s.Run(30);
    CHECK(t["shop.seat2"].ends_with("seat:0:1#1") && t["shop.seat0"].ends_with("seat:0:0#1") && v["shop.pick_ca"] == 0 && !t.contains("shop.mark0"));
    CHECK(t["shop.wm0"].ends_with(":1#1") && t["shop.wm1"].ends_with(":4#1") && t["shop.w1"].find(":ware:1:") != std::string::npos);
    CHECK(v["shop.counter_a"] == 1 && v["shop.cb"] == 0); // it all fits: nothing moves
    CHECK(!s.Act("shop_who", 3) && !s.Act("shop_who", -1) && !s.Act("shop_ware", 2) && s.Act("shop_ware", 0));
    s.Run(30);
    CHECK(t["shop.seat2"].ends_with("seat:0:0#1") && !t.contains("shop.wm0") && t.contains("shop.mark0"));

    // The question before buying: how full they are stays: nothing was given to anyone.
    s.Look(Screen::ShopFood, Screen::Unknown);
    s.Run(12);
    CHECK(t["shop.who0"] == at_rest && v["shop.old"] == 0 && v["shop.pa0"] == 3);
    s.Look(Screen::ShopFood, Screen::ShopFood);
    s.Run(30);
    // A resident touched meanwhile: the stomachs are of before. The sign, and no stomach.
    s.Look(Screen::ShopFood, Screen::MiiTouch), s.Run(2), s.Look(Screen::ShopFood, Screen::ShopFood);
    s.Run(30);
    CHECK(v["shop.old"] == 1 && t["shop.who0"] != at_rest && t["shop.who0"].starts_with("module:tlc:shop:who:0:0:1:")); // same order
    s.Run(6 * 60);
    s.Save(Player({.saved = device_time}));
    s.Run(60);
    CHECK(v["shop.old"] == 0 && t["shop.who0"] == at_rest);
    device_time += 3601; // a save an hour old
    s.Run(30);
    CHECK(v["shop.old"] == 1);
    device_time -= 3601;

    // The shop is left: what is chosen and what is on sale go at once, the list comes after a while.
    s.Run(10);
    CHECK(t.contains("shop.mark0"));
    s.Look(Screen::Unknown, Screen::Island);
    s.Run(16);
    CHECK(v["shop.high"] == 1 && !t.contains("shop.mark0") && !t.contains("shop.tip") && v["shop.ca"] == 1);
    s.Run(160);
    CHECK(v["shop.list"] == 1 && v["shop.low"] == 1 && v["shop.n1"] == 1);

    // Clothes: a resident's own on the counter; a piece of theirs keeps them chosen.
    s.Save(Player({}));
    s.Look(Screen::ShopClothes, Screen::ShopClothes);
    s.Run(40);
    CHECK(v["shop.high"] == 1 && v["shop.pa0"] == 3 && v["shop.ca"] == 3 && t["shop.w0"].find(":ware:0:") != std::string::npos);
    CHECK(s.Act("shop_ware", 0));
    s.Run(20);
    CHECK(v["shop.pick_ca"] == 1 && !t.contains("shop.mark0")); // nobody has it: no sign at all

    // A category: the question goes with its article. One that only the offers have (the outfits) goes with them.
    CHECK(v["shop.bars"] == 3 && v["shop.bc1"] == 0 && s.Act("shop_bar", 1));
    s.Run(30);
    CHECK(v["shop.ca"] == 1 && v["shop.pick_ca"] == 0 && v["shop.people_fx"] == 255);
    s.Look(Screen::Unknown, Screen::Island);
    s.Run(200);
    CHECK(v["shop.list"] == 1 && v["shop.n2"] == 1 && v["shop.bars"] == 0);

    // Rooms: wide cells, no stock.
    s.Look(Screen::ShopInterior, Screen::ShopInterior);
    s.Run(40);
    CHECK(v["shop.high"] == 1 && v["shop.ca"] == 0 && v["shop.pick_ca"] == 0);
    // The others keep their list.
    s.Look(Screen::ShopBuilding, Screen::ShopBuilding);
    s.Run(40);
    CHECK(v["shop.list"] == 1 && v["shop.pa0"] == 0);

    // Many: an article brings those it concerns to the head, in a place of their own; taken back, the first one
    // comes back as it was, without a reset of its scroll.
    s.island.residents->clear();
    for (std::uint32_t i = 0; i < 40; ++i)
        s.island.residents->push_back(Somebody(i, "Mii " + std::to_string(i), 50, {true, i == 33, true, true}));
    (*s.island.residents)[33].food.best = Murmur3("TestCake");
    s.Save(Player({}));
    s.Look(Screen::ShopFood, Screen::ShopFood);
    s.Run(40);
    CHECK(v["shop.pa3"] == 40 && v["shop.people_a"] == 1 && v["shop.people_h"] > 900 && t["shop.who0"].starts_with("module:tlc:shop:who:0:3:0:"));
    for (const std::size_t n : {std::size_t(15), std::size_t(7), std::size_t(40)}) { // fewer: no scroll, the same region
        auto all = *s.island.residents;
        s.island.residents->resize(n);
        s.Save(Player({}));
        s.Run(60);
        CHECK(v["shop.people_a"] == 1 && v[n > 15 ? "shop.pa3" : "shop.pa2"] == std::int64_t(n) && (v["shop.people_h"] == 660) == (n <= 15));
        *s.island.residents = all;
    }
    const auto page = v["shop.people_page"], back = v["shop.people_back"];
    CHECK(s.Act("shop_ware", 0)); // the cake
    s.Run(30);
    CHECK(v["shop.pa3"] == 0 && v["shop.pb3"] == 40 && v["shop.people_b"] == 1 && v["shop.people_back"] == back + 1);
    CHECK(t["shop.who0"].starts_with("module:tlc:shop:who:0:3:33:") && t["shop.mark0"].ends_with("mark:42:1#1"));
    CHECK(s.Act("shop_who", 1)); // the order stays under the finger
    s.Run(30);
    CHECK(v["shop.pb3"] == 40 && t["shop.seat1"].ends_with("seat:3:1#1") && t["shop.who0"].starts_with("module:tlc:shop:who:0:3:33:"));
    CHECK(s.Act("shop_who", 1));
    s.Run(30);
    CHECK(v["shop.pa3"] == 40 && v["shop.people_page"] == page && t["shop.who0"].starts_with("module:tlc:shop:who:0:3:0:"));
}

// What was found wrong in 0.8.0 before it was ever installed: counts and offers that were not proven.
void TestProofs() {
    const auto files = Game();
    Draws draws;
    draws.read = ReaderOf(files);
    draws.tables = std::make_shared<const tlc::Catalog>(*tlc::Catalog::Load(draws.read, "EUfr"));
    device_time = Monday + 13 * 3600;
    const auto fresh = [&](auto then) { // the counts are shown, then something happens: are they still?
        Scene s{draws};
        s.page.Choose(Screen::ShopFood);
        s.Look(Screen::Unknown, Screen::Unknown); // the game's titles
        s.Run(300);
        s.Look(Screen::Unknown, Screen::Island);
        s.Save(Player({}));
        s.Run(60);
        CHECK(s.tick.ints["shop.have_fx"] == 255);
        then(s);
        s.Run(60);
        return s.tick.ints["shop.have_fx"] == 255;
    };
    CHECK(fresh([](Scene& s) { s.Run(3000); }));                                          // the island, all along
    CHECK(fresh([](Scene& s) { s.Look(Screen::Unknown, Screen::Unknown), s.Run(20), s.Look(Screen::Unknown, Screen::Wipe); })); // one reading
    CHECK(fresh([](Scene& s) { s.Look(Screen::ShopFood, Screen::ShopFood), s.Run(600); })); // its shelves
    CHECK(!fresh([](Scene& s) { s.tick.now += 1'800'000'000; }));                         // the second screen hidden for half an hour
    CHECK(!fresh([](Scene& s) { s.Look(Screen::Unknown, Screen::Unknown), s.Run(60), s.Look(Screen::Unknown, Screen::Island); }));
    CHECK(!fresh([](Scene& s) { s.Look(Screen::Unknown, Screen::MiiTouch), s.Run(2), s.Look(Screen::Unknown, Screen::Island); }));
    CHECK(!fresh([](Scene& s) { s.Look(Screen::ShopFood, Screen::Unknown), s.Run(2), s.Look(Screen::ShopFood, Screen::ShopFood); }));
    CHECK(!fresh([](Scene& s) { s.blind = true, s.Run(500), s.blind = false; }));         // no picture for long
    CHECK(!fresh([](Scene& s) { s.tick.context.can_see = false, s.Run(2), s.tick.context.can_see = true; }));

    // Monday's save, read on Tuesday after a sleep: the console's clock is not eleven hours late.
    const auto tuesday = [&](bool watched) {
        Scene s{draws};
        s.Look(Screen::ShopFood, Screen::ShopFood);
        device_time = Monday + 13 * 3600;
        s.Save(Player({}), false);
        s.Run(60);
        CHECK(s.tick.ints["shop.flyer"] == 2);
        device_time = Monday + 33 * 3600;
        s.Save(Player({.saved = Monday + 22 * 3600}), watched);
        s.Run(60);
        return s.tick.ints["shop.flyer"];
    };
    CHECK(tuesday(false) == 0 && tuesday(true) == 2); // written before our eyes: the clock it is
    device_time = Monday + 13 * 3600;

    // A shop chosen by hand stays while the game is in another one; the next one the game opens takes the page.
    Scene s{draws};
    s.Save(Player({}));
    s.Look(Screen::ShopFood, Screen::ShopFood);
    s.Run(40);
    s.page.Choose(Screen::ShopClothes);
    s.Run(40);
    CHECK(s.tick.ints["shop.which"] == 1 && s.tick.ints["shop.offers"] == 0);
    s.Look(Screen::Unknown, Screen::Island);
    s.Run(40);
    CHECK(s.tick.ints["shop.which"] == 1);
    s.tick.context.since = s.tick.now;
    s.Look(Screen::ShopFood, Screen::ShopFood);
    s.Run(40);
    CHECK(s.tick.ints["shop.which"] == 0 && s.tick.ints["shop.flyer"] == 2);

    // From one shop to another: the paper before stays until the next one is there, then is covered.
    s.tick.here = false;
    s.Look(Screen::ShopTreasure, Screen::ShopTreasure);
    for (int i = 0; i < 60; ++i) {
        s.Run(1);
        CHECK(s.tick.ints["shop.paper_fx"] == 255 || s.tick.ints["shop.has_under"] == 1);
    }
    CHECK(s.tick.ints["shop.paper_fx"] == 0 && s.tick.texts["shop.paper_u"] == "module:tlc:shop:paper:0#1");
    s.tick.here = true;
    s.Run(20);
    CHECK(s.tick.ints["shop.paper_fx"] == 255 && s.tick.ints["shop.has_under"] == 0);
}

// --- On the player's own game and save ---

struct Studio {
    Scene scene;
    const char* out;
    std::set<std::string> written;
    int failed = 0, drawn = 0;

    void Write(const std::string& key, const std::optional<tlc::Picture>& pic) {
        if (!pic) {
            ++failed;
            std::printf("shop: not drawn: %s\n", key.c_str());
            return;
        }
        ++drawn;
        if (!out)
            return;
        std::string file = key;
        std::ranges::replace(file, ':', '_');
        std::ofstream f{std::filesystem::path{out} / (file + ".rgba"), std::ios::binary};
        f.write(reinterpret_cast<const char*>(&pic->width), 4).write(reinterpret_cast<const char*>(&pic->height), 4);
        f.write(reinterpret_cast<const char*>(pic->rgba.data()), std::streamsize(pic->rgba.size()));
    }
    // What the page publishes now, and its pictures that could be on screen (the first 30 of a list).
    void Dump(const std::string& name) {
        std::ofstream f;
        if (out)
            f.open(std::filesystem::path{out} / ("shop_" + name + ".txt"));
        for (const auto& [k, n] : scene.tick.ints)
            f << k << '\t' << n << '\n';
        for (const auto& [k, text] : scene.tick.texts) {
            const auto key = text.substr(0, text.find('#'));
            f << k << "\t\"" << key << '\n';
            int index = 0;
            std::size_t digits = k.size();
            while (digits && k[digits - 1] >= '0' && k[digits - 1] <= '9')
                --digits;
            if (digits < k.size())
                index = std::stoi(k.substr(digits));
            const std::string head = "module:tlc:shop:";
            if (index >= 30 || !key.starts_with(head) || key.starts_with(head + "stock:") || !written.insert(key).second)
                continue;
            Write(key, scene.page.Draw(scene.draws, key.substr(head.size())));
        }
    }
    void Strip(const std::string& name, int ticks) {
        for (int i = 0; i < ticks; ++i) {
            scene.Run(1);
            char number[8];
            std::snprintf(number, sizeof number, "_%02d", i);
            Dump("strip_" + name + number);
        }
    }
};

void TestReal(const char* save_dir, const char* romfs, const char* out) {
    const auto start = std::chrono::steady_clock::now();
    Draws draws;
    const std::filesystem::path game{romfs};
    draws.read = [game](const std::string& path) -> std::optional<tlc::ByteVector> {
        std::error_code error;
        if (path.starts_with("base:") || !std::filesystem::is_regular_file(game / path, error))
            return std::nullopt;
        return Slurp(game / path);
    };
    draws.art = tlc::GameArt::Load(draws.read);
    auto catalog = tlc::Catalog::Load(draws.read, "EUfr");
    draws.words = std::make_shared<const tlc::Messages>(tlc::GameArt::LoadWords(draws.read, "EUfr"));
    const auto player = tlc::SaveContainer::Parse(Slurp(std::filesystem::path{save_dir} / "Player.sav"));
    CHECK(draws.art && catalog && player);
    if (!draws.art || !catalog || !player)
        return;
    draws.tables = std::make_shared<const tlc::Catalog>(std::move(*catalog));
    const auto stock = tlc::shop::ReadStock(*player, *draws.tables, draws.read, 1);
    for (std::size_t s = 0; s < tlc::shop::StoreCount; ++s) {
        std::printf("shop %zu: %zu discovered, %zu on offer\n", s, stock->goods[s].size(), stock->offers[s].size());
        for (const auto* list : {&stock->goods[s], &stock->offers[s]})
            for (const auto& g : *list) {
                const auto key = tlc::shop::ParseGood(g.key);
                CHECK(key && key->hash == g.hash && key->color == g.color && draws.tables->Find(g.shelf, g.hash));
                CHECK(g.category < tlc::shop::CategoryCount[s]);
            }
    }
    CHECK(stock->restocked && stock->saved && stock->offset && *stock->saved >= *stock->restocked);
    if (!stock->restocked)
        return;
    device_time = *stock->saved;

    Studio studio{Scene{draws}, out, {}};
    auto& s = studio.scene;
    auto& v = s.tick.ints;
    if (out) { // the module's own pictures, to put the pages together
        studio.Write("module:tlc:back", draws.art->BackButton());
        studio.Write("module:tlc:cardframe", draws.art->CardFrame());
        studio.Write("module:tlc:veil", tlc::GameArt::Veil());
        studio.Write("module:tlc:arrow:0", draws.art->PageArrow(false));
        studio.Write("module:tlc:arrow:1", draws.art->PageArrow(true));
    }
    // No shelf of the whole game is longer than the page's list, however late in it.
    std::array<std::set<std::uint32_t>, tlc::shop::StoreCount> most;
    for (const auto& item : draws.tables->Items()) {
        const auto add = [&](Store store) { most[std::size_t(store)].insert(item.parent.value_or(item.hash)); };
        if (item.shelf == Shelf::Food)
            add(Store::Food);
        else if (item.shelf == Shelf::Cloth || item.shelf == Shelf::Coordinate)
            add(Store::Clothes);
        else if (item.shelf == Shelf::MapObject)
            add(Store::Building);
        else if (item.shelf == Shelf::RoomStyle)
            add(Store::Interior);
        else if (item.shelf == Shelf::Goods)
            add(Store::Treasure);
    }
    for (std::size_t k = 0; k < most.size(); ++k) {
        std::printf("shop %zu: %zu in the whole game\n", k, most[k].size());
        CHECK(most[k].size() <= tlc::shop::MostGoods);
    }
    s.tick.can_build = true;
    s.Look(Screen::Unknown, Screen::Island);
    s.page.Choose(Screen::ShopFood);
    s.Save(*player);
    studio.Strip("enter", 14);
    s.Run(30);
    studio.Dump("food_hand");
    constexpr std::array<const char*, tlc::shop::StoreCount> Names{"food", "clothes", "interior", "goods", "building", "treasure"};
    for (std::size_t k = 0; k < Names.size(); ++k) {
        const auto screen = Screen(int(Screen::ShopFood) + int(k));
        const std::string name = Names[k];
        s.Look(Screen::Unknown, Screen::Island);
        s.page.Choose(screen);
        s.Run(60);
        if (k)
            studio.Dump(name + "_hand");
        CHECK(v["shop.flyer"] == 0 && v["shop.week"] == 0 && v["shop.offers"] == 0 && v["shop.paper_fx"] == 255);
        s.Look(screen, screen);
        if (k == 0)
            studio.Strip("offers", 14);
        s.Run(7 * 60);
        s.Save(*player); // written after the last thing seen: the counts are back
        s.Run(60);
        CHECK(v["shop.have_fx"] == 255);
        studio.Dump(name + "_live");
        CHECK(v["shop.flyer"] + v["shop.week"] + v["shop.offers"] == std::int64_t(k == 2 ? 1 : stock->offers[k].size()));
        if (v["shop.bars"] > 1) {
            CHECK(s.Act("shop_bar", 2 % v["shop.bars"]));
            if (k == 0)
                studio.Strip("category", 14);
            s.Run(30);
            studio.Dump(name + "_category");
            CHECK(v["shop.flyer"] == 0 && v["shop.offers"] == 0);
            CHECK(s.Act("shop_bar", 0)); // everything
            s.Run(30);
        }
        const bool offer = !stock->offers[k].empty();
        if (offer || !stock->goods[k].empty()) {
            CHECK(s.Act(offer ? "shop_offer" : "shop_good", 0));
            if (k == 0)
                studio.Strip("card_open", 13);
            s.Run(20);
            studio.Dump(name + "_card");
            if (k == 0) {
                CHECK(s.Act("shop_step", 1));
                studio.Strip("card_next", 13);
                s.Run(10);
                studio.Dump("food_card_next");
            }
            CHECK(s.Act("shop_close"));
            if (k == 0)
                studio.Strip("card_close", 12);
            s.Run(20);
        }
        if (k == 0) {
            s.Look(screen, Screen::Unknown); // a question hides the shop: the counts go
            studio.Strip("counts", 8);
            s.Run(10);
            studio.Dump("food_stale");
        }
    }
    // From one shop to another while the page is there.
    s.Look(Screen::ShopClothes, Screen::ShopClothes);
    studio.Strip("shop", 24);
    CHECK(studio.failed == 0);
    CHECK(!s.page.Draw(draws, "paper:6") && !s.page.Draw(draws, "cat:0:8:on") && !s.page.Draw(draws, "cat:0:-2:on") &&
          !s.page.Draw(draws, "tile:0:0:00000001:0:e") && !s.page.Draw(draws, "tile:0") && !s.page.Draw(draws, "") &&
          !s.page.Draw(draws, "flyer:") && !s.page.Draw(draws, "week:,,") && !s.page.Draw(draws, "have:0") &&
          !s.page.Draw(draws, "card:1") && !s.page.Draw(draws, "offer:x"));
    std::printf("shop: %d pictures in %lld ms\n", studio.drawn,
                static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()));
}

} // namespace shop_test

// save_dir: a real save, romfs: the game's files, out: where to write pictures; each may be null.
void TestShopPage(const char* save_dir, const char* romfs, const char* out) {
    shop_test::TestDays();
    shop_test::TestStock();
    shop_test::TestPage();
    shop_test::TestProofs();
    shop_test::TestMarks();
    shop_test::TestComing();
    shop_test::TestChoice();
    if (save_dir && romfs)
        shop_test::TestReal(save_dir, romfs, out);
}
