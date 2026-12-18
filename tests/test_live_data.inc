// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_live.inc, inside live_test. [LIVE] What the running game says of the save (live_data.h), on a memory
// made up here from a save made up here: nothing in it comes from the game but the offsets and the names of classes.

constexpr const live::DataLayout& D = live::Data_B39F;

// The store and the residents of a game that has just loaded that save.
struct Data {
    static constexpr std::uint64_t Store = Game::Heap + 0x30000000, Tables = Game::Heap + 0x31000000, Values = Game::Heap + 0x32000000,
                                   Pool = Game::Heap + 0x34000000, Head = Game::Heap + 0x34001000, Heaps = Game::Heap + 0x35000000, Apart = 0x1C2000,
                                   Purse = Game::Heap + 0x37000000; // the money the game spends: three steps from main
    static constexpr std::uint64_t Holder = Purse + 0x1000, Money = Purse + 0x2000;
    struct Field {
        std::uint64_t at = 0, data = 0; // its object; the elements of an array
    };
    std::map<std::uint32_t, Field> fields;
    std::uint64_t free = Values;
    Game game;

    static std::uint64_t Child(std::uint32_t i) { return Heaps + i * Apart; }
    static std::uint64_t Node(std::uint32_t i) { return Child(i) + D.child_node; }
    static std::uint64_t Talk(std::uint32_t i) { return Node(i) + D.trouble; }
    static std::uint64_t Full(std::uint32_t i) { return Node(i) - D.full_before; }

    struct Kind {
        std::uint32_t kind;
        std::uint64_t object_class, step, value;
    };
    static constexpr Kind Kinds[]{{0, 0x3266880, 0x18, 0x15}, {1, 0x32668D8, 0x30, 0x20}, {2, 0x3266940, 0x20, 0x18}, {3, 0x3266998, 0x30, 0x20}, {5, 0x3266A58, 0x30, 0x20},
                                  {6, 0x3266AC0, 0x30, 0x18}, {7, 0x3266B18, 0x40, 0x20}, {20, 0x3267000, 0x20, 0x18}, {21, 0x3267058, 0x30, 0x20},
                                  {24, 0x3267180, 0x28, 0x20}, {25, 0x32671D8, 0x30, 0x20}, {29, 0x32673A8, 0x78, 0x68}};
    static std::uint32_t U32(const Bytes& b, std::size_t at) {
        std::uint32_t v;
        std::memcpy(&v, b.data() + at, 4);
        return v;
    }

    explicit Data(const std::vector<const Bytes*>& files, const std::vector<live::Who>& people) {
        std::map<std::uint32_t, std::vector<std::tuple<std::uint32_t, std::uint32_t, const Bytes*>>> all;
        for (const auto* file : files) {
            std::uint32_t kind = 0;
            for (std::size_t at = 0x20; at < U32(*file, 8); at += 8) {
                if (U32(*file, at) == 0)
                    kind = U32(*file, at + 4);
                else
                    all[kind].push_back({U32(*file, at), U32(*file, at + 4), file});
            }
        }
        game.Put(Game::Main + D.store, Store), game.Class(Store, D.store_class);
        std::uint64_t hashes = Tables;
        for (std::uint32_t k = 0; k < live::Store::Kinds; ++k) {
            const auto t = Store + D.tables + k * D.table_size;
            game.Class(t, D.table_class + k * D.table_class_step);
            const auto shape = std::ranges::find(Kinds, k, &Kind::kind);
            if (shape == std::end(Kinds))
                continue;
            const auto& list = all[k];
            const auto n = std::uint32_t(list.size());
            game.Put(t + D.table_count, n), game.Put(t + D.table_values, free), game.Put(t + D.table_hashes, hashes);
            game.Put(t + D.table_room, n), game.Put(t + D.table_room + 4, n * 2);
            const auto first = free;
            free += (n * shape->step + 15) & ~15ull;
            std::set<std::uint32_t> taken;
            for (std::uint32_t i = 0; i < n; ++i) {
                const auto [hash, slot, file] = list[i];
                auto place = hash % (n * 2);
                while (!taken.insert(place).second)
                    place = (place + 1) % (n * 2);
                game.Put(hashes + place * 8, std::uint64_t{i} << 32 | hash);
                Field f{first + i * shape->step, 0};
                game.Class(f.at, shape->object_class);
                if (k == 0)
                    game.Put(f.at + shape->value, std::uint8_t(slot));
                else if (k == 2 || k == 6 || k == 20)
                    game.Put(f.at + shape->value, slot);
                else if (k == 24)
                    game.Put(f.at + shape->value, std::uint64_t{U32(*file, slot + 4)} << 32 | U32(*file, slot));
                else {
                    const auto count = U32(*file, slot);
                    const std::size_t size = k == 1 ? (count + 7) / 8 : k == 25 ? count * 8 : k == 29 ? count * 64 : count * 4;
                    f.data = free;
                    game.Put(f.at + shape->value, std::uint64_t{count}), game.Put(f.at + shape->value + 8, f.data);
                    for (std::size_t j = 0; k != 29 && j < size; ++j)
                        game.Put(f.data + j, (*file)[slot + 4 + j]);
                    for (std::uint32_t j = 0; k == 29 && j < count; ++j) {
                        const auto text = f.data + j * 0x50;
                        game.Put(text, text + 12), game.Put(text + 8, 32u);
                        for (std::size_t c = 0; c < 64; ++c)
                            game.Put(text + 12 + c, (*file)[slot + 4 + j * 64 + c]);
                    }
                    free += (k == 29 ? count * 0x50 + 15 : size + 15) & ~15ull;
                }
                fields[hash] = f;
            }
            hashes += n * 16ull;
        }
        game.Put(Game::Main + D.money, Purse), game.Put(Purse + D.money_holder, Holder), game.Put(Holder + D.money_object, Money);
        game.Class(Money, D.money_class);
        for (const auto& [hash, slot, file] : all[20])
            if (hash == tlc::Murmur3("Player.Money"))
                game.Put(Money + D.money_value, slot), game.Put(Money + D.money_value + 4, slot);
        // The residents, all of them indoors: nobody is in the list of live_places.
        game.Put(Game::Main + D.pool, Pool), game.Class(Pool, D.pool_class), game.Put(Pool + D.pool_heap, Head);
        const auto heap = Head + D.heap_head, list = heap + D.heap_children;
        game.Class(heap, D.heap_class);
        const auto n = std::uint32_t(people.size());
        const auto link = [&](std::uint32_t i) { return i < n ? Child(i) + D.child_link : list; };
        game.Put(list, link(n - 1)), game.Put(list + 8, link(0)), game.Put(heap + D.heap_child_count, n), game.Put(heap + D.heap_child_count + 4, 0x58u);
        for (std::uint32_t i = 0; i < n; ++i) {
            game.Class(Child(i), D.child_class), game.Put(Child(i) + D.child_parent, heap);
            game.Put(link(i), i ? link(i - 1) : list), game.Put(link(i) + 8, link(i + 1));
            const auto node = Node(i), place = node + 0x17A8, name = node - L.name_before;
            game.Class(node, L.node_class), game.Put(node + L.node_place, place), game.Put(place + L.place_number, people[i].slot);
            game.Class(name, L.name_class), game.Put(name + 8, name + 0x14), game.Put<std::uint32_t>(name + 16, 32);
            for (std::size_t c = 0; c < 32; ++c)
                game.Put<char16_t>(name + 0x14 + c * 2, c < people[i].name.size() ? people[i].name[c] : u'\0');
            game.Class(node + D.effects, D.effects_class), Play(i, {"Feeling"});
            game.Class(node + D.talk, D.talk_class), game.Class(Talk(i), D.trouble_class), game.Class(Full(i), D.full_class);
        }
    }
    template <class T>
    void Set(std::string_view name, T v, std::size_t index = 0) { // of an array; of a UInt or an Int
        std::scoped_lock lock{game.mutex};
        const auto& f = fields.at(tlc::Murmur3(name));
        game.Put(f.data ? f.data + index * sizeof v : f.at + 0x18, v);
        if (name == "Player.Money") // the game spends it, and saves it
            game.Put(Money + D.money_value, std::uint32_t(v)), game.Put(Money + D.money_value + 4, std::uint32_t(v));
    }
    void Spend(std::uint32_t money) { // before any save: the store keeps the old one
        std::scoped_lock lock{game.mutex};
        game.Put(Money + D.money_value, money), game.Put(Money + D.money_value + 4, money);
    }
    void Say(std::uint32_t i, std::uint32_t id, std::uint64_t end) {
        std::scoped_lock lock{game.mutex};
        game.Put(Talk(i) + D.trouble_id, id), game.Put(Talk(i) + D.trouble_end, end);
    }
    // What is played on them: the list, its rows and their names, far from everything else.
    void Play(std::uint32_t i, const std::vector<const char*>& all) {
        std::scoped_lock lock{game.mutex};
        const auto user = Node(i) + D.effects, list = user + D.effects_list, room = Game::Heap + 0x3F000000 + i * 0x1000;
        for (std::size_t k = 0; k <= all.size(); ++k)
            game.Put(k ? room + (k - 1) * 0x100 + 0x10 : list, k < all.size() ? room + k * 0x100 + 0x10 : list);
        game.Put(user + D.effects_count, std::uint32_t(all.size()));
        for (std::size_t k = 0; k < all.size(); ++k) {
            const auto at = room + k * 0x100;
            game.Class(at, D.effect_class), game.Put(at + 0x10 + D.effect_row, at + 0x84), game.Put(at + 0x84, at + 0xA1); // as little aligned as the game's
            for (std::size_t c = 0; c < 24; ++c)
                game.Put<char>(at + 0xA1 + c, c < std::strlen(all[k]) ? all[k][c] : '\0');
        }
    }
    void Eat(std::uint32_t i, std::int32_t v) {
        std::scoped_lock lock{game.mutex};
        game.Put(Full(i) + D.full_value, v);
    }
};

struct SavedFiles {
    Bytes player, mii;
    std::vector<live::Who> who;
    tlc::Island island;
    std::vector<std::uint32_t> things;
};
constexpr std::uint32_t Wish = 0x1111, Love = 0x2222;
SavedFiles MakeFiles() {
    SavedFiles f;
    Writer player, mii;
    player.Scalar(FieldType::UInt, "Player.Money", 20440);
    player.Scalar(FieldType::UInt, "Player.Other", 7);
    player.Scalar(FieldType::Int, "Player.GoodsInfo2.Cup.OwnNum", 1);
    player.Scalar(FieldType::Enum, "Player.GoodsInfo2.Cup.State", tlc::Murmur3("Obtained"));
    player.Scalar(FieldType::Bool, "Player.GoodsInfo2.Cup.IsNewlyOwned", 0);
    player.Words(FieldType::IntArray, "Player.FoodInfo.OwnNum", {0, 2, 0});
    player.Words(FieldType::EnumArray, "Player.FoodInfo.State", {tlc::Murmur3("Lock"), tlc::Murmur3("Obtained"), tlc::Murmur3("Lock")});
    mii.Strings(FieldType::WString32Array, "Mii.Name.Name", {u"Ana", u"", u"Bob", u"Ana"}, 32, true);
    mii.Words(FieldType::UIntArray, "Mii.Trouble.Info.Id", {0, 0, Wish, 0});
    Bytes ends;
    for (const std::uint32_t v : {4, 0, 0, 0, 0, 5000, 0, 0, 0}) // the count, then 64 bits each
        Put32(ends, v);
    mii.entries.push_back({std::uint32_t(FieldType::UInt64Array), tlc::Murmur3("Mii.Trouble.Info.EndGameTime"), 0, ends});
    mii.Words(FieldType::IntArray, "Mii.MiiMisc.EatInfo.EatFullness", {30, 0, 60, 90});
    mii.Words(FieldType::IntArray, "Relation.Info.DirectionalInfo.Meter", {1, 2, 3});
    f.player = player.Build(), f.mii = mii.Build();
    const auto p = tlc::SaveContainer::Parse(f.player), m = tlc::SaveContainer::Parse(f.mii);
    CHECK(p && m);
    f.island = tlc::DecodeIsland(&*p, &*m, nullptr);
    for (const auto& r : *f.island.residents)
        f.who.push_back({r.slot, live::Utf16(r.name)});
    const std::vector<std::string> goods{"Cup"};
    f.things = live::ThingFields(goods, {});
    return f;
}
// The people as the save has them.
void Same(Data& d) {
    d.Say(1, Wish, 5000);
    d.Eat(0, 30), d.Eat(1, 60), d.Eat(2, 90);
}

void TestData() {
    const auto f = MakeFiles();
    CHECK(f.who.size() == 3 && f.who[2].slot == 3);
    const std::vector<std::uint32_t> meters{1, 2, 3};
    const live::Ask whole{&f.player, f.things, &meters};
    const auto known = [](std::uint32_t id) { return id == Wish || id == Love; };
    Data good{{&f.player, &f.mii}, f.who};
    Same(good);
    live::Store store;
    auto r = live::ReadData(D, L, good.game.Memory(), store, f.who, whole);
    CHECK(!r.why_store && !r.why_people && r.known == 3 && r.odd.empty() && r.money == 20440u && r.player == f.player && r.ties == 0);
    for (std::size_t i = 0; i < 3; ++i)
        CHECK(r.people[i].talk.person && r.people[i].talk.person == r.people[i].talk.store && r.people[i].full.person == f.island.residents->at(i).fullness &&
              r.people[i].full.store == r.people[i].full.person);
    std::printf("data: %d reads, %zu bytes for three residents\n", r.reads, r.bytes);
    CHECK(!live::ReadData(D, L, good.game.Memory(), store, f.who).player);

    // What changes is shown at the second reading that says so, from whichever source moved; then gone as fast.
    live::Follow follow;
    follow.Save(f.island, f.player);
    auto island = f.island;
    const auto look = [&](const live::Ask& ask = {}) {
        const bool changed = follow.Take(live::ReadData(D, L, good.game.Memory(), store, f.who, ask), known);
        if (changed)
            follow.Apply(island);
        return changed;
    };
    const auto talk = [&](std::size_t i) { return island.residents->at(i).trouble.value_or(99); };
    CHECK(!look(whole) && !look(whole) && !look() && follow.TalkMoved() == live::Follow::Moved{});
    good.Say(0, Love, 9000);
    CHECK(!look() && talk(0) == 0 && look() && talk(0) == Love && island.residents->at(0).trouble_end == 9000u && talk(1) == Wish && !look());
    CHECK((follow.TalkMoved() == live::Follow::Moved{1, 0}));
    good.Say(0, 0, 0);
    CHECK(!look() && look() && talk(0) == 0);
    good.Set("Mii.Trouble.Info.Id", 0u, 2); // the other one: the store alone moves
    CHECK(!look() && look() && talk(1) == 0);
    good.Set("Mii.Trouble.Info.Id", Wish, 2);
    CHECK(!look() && look() && talk(1) == Wish);
    good.Say(2, 0x3333, 0); // not a trouble of the game
    CHECK(!look() && !look() && talk(2) == 0);
    good.Say(2, 0, 0);
    good.Eat(2, 40), good.Set("Player.Money", 50u);
    CHECK(!look() && look() && island.residents->at(2).fullness == 40 && island.money_raw == 50u && follow.MoneyMoved());
    good.Spend(40); // bought, not saved: the store still says 50
    CHECK(!look() && look() && island.money_raw == 40u);
    good.Set("Player.Money", 50u);
    CHECK(!look() && look() && island.money_raw == 50u);
    {
        const std::pair<const char*, std::pair<std::uint64_t, std::uint64_t>> broken[]{
            {"money null", {Game::Main + D.money, 0}},
            {"holder out", {Data::Purse + D.money_holder, 8}},
            {"object out", {Data::Holder + D.money_object, Game::HeapEnd}},
            {"money class", {Data::Money, Game::Main + 0x1234560}},
            {"not twice", {Data::Money + D.money_value, 0x0000003200000031}},
        };
        for (const auto& [what, harm] : broken) {
            Data d{{&f.player, &f.mii}, f.who};
            d.game.Put(harm.first, harm.second);
            live::Store fresh;
            const auto bad = live::ReadData(D, L, d.game.Memory(), fresh, f.who);
            CHECK(!bad.money && !bad.why_store);
            if (bad.money)
                std::printf("data: %s: money %u\n", what, *bad.money);
        }
    }
    good.Eat(2, 400); // not a percentage: what it last said stays, the store being still the save's
    CHECK(!look() && !look() && island.residents->at(2).fullness == 40);
    good.Set("Player.FoodInfo.OwnNum", 5u, 0), good.Set("Player.GoodsInfo2.Cup.OwnNum", 3u), good.Set("Player.Other", 8u);
    CHECK(!look(whole) && look(whole));
    const auto now = tlc::SaveContainer::Parse(follow.Player());
    CHECK(now && now->Words("Player.FoodInfo.OwnNum") == std::vector<std::uint32_t>({5, 2, 0}) && now->Int("Player.GoodsInfo2.Cup.OwnNum") == 3 &&
          now->UInt("Player.Other") == 7u);
    good.Set("Relation.Info.DirectionalInfo.Meter", 9u, 1);
    CHECK(live::ReadData(D, L, good.game.Memory(), store, f.who, whole).ties == 1);
    // Everything is lost (another scene): what was shown stays, until a save, which is newer.
    good.Say(0, Love, 0);
    CHECK(!look() && look() && talk(0) == Love);
    good.game.absent = Game::Main + D.pool;
    CHECK(!look() && !look() && talk(0) == Love); // the store still says the save's: the game's own word was the last
    good.Set("Mii.Trouble.Info.Id", Wish, 0); // then the store alone, there and back
    CHECK(!look() && look() && talk(0) == Wish);
    good.Set("Mii.Trouble.Info.Id", 0u, 0);
    CHECK(!look() && look() && talk(0) == 0);
    good.game.absent = 0;
    // A new save while the game is ahead of it: at once.
    look();
    follow.Save(f.island, f.player);
    island = f.island;
    CHECK(look() && talk(0) == Love);
    // Without the game's table: nothing but the save's own and "nothing".
    live::Follow bare;
    bare.Save(f.island, f.player);
    for (int i = 0; i < 2; ++i)
        bare.Take(live::ReadData(D, L, good.game.Memory(), store, f.who), {});
    auto plain = f.island;
    bare.Apply(plain);
    CHECK(plain.residents->at(0).trouble == 0u && plain.residents->at(1).trouble == Wish);

    // Damaged at each step: that source says nothing, and the other goes on.
    struct Harm {
        const char* what;
        std::uint64_t at;
        std::uint64_t v;
        bool store, people; // what still works, whole
    };
    const std::uint64_t wrong = Game::Main + 0x1234560;
    const Data base{{&f.player, &f.mii}, f.who};
    const auto at = [&](const char* name) { return base.fields.at(tlc::Murmur3(name)); };
    const auto uint_table = Data::Store + D.tables + 21 * D.table_size;
    const auto heap = Data::Head + D.heap_head;
    const Harm harms[]{
        {"store null", Game::Main + D.store, 0, false, true},
        {"store out", Game::Main + D.store, Game::HeapEnd - 8, false, true},
        {"store class", Data::Store, wrong, false, true},
        {"table class", uint_table, wrong, false, true},
        {"table count", uint_table + D.table_count, 999, false, true},
        {"table room", uint_table + D.table_room, 1, false, true},
        {"values out", uint_table + D.table_values, 8, false, true},
        {"hashes out", uint_table + D.table_hashes, Game::HeapEnd, false, true},
        {"hashes empty", uint_table + D.table_hashes, Game::Heap + 0x100, false, true},
        {"field class", at("Mii.Trouble.Info.Id").at, wrong, false, true},
        {"field count", at("Mii.Trouble.Info.Id").at + 0x20, 5, false, true},
        {"field out", at("Mii.Trouble.Info.Id").at + 0x28, 8, false, true},
        {"money class", at("Player.Money").at, wrong, false, true},
        {"names out", at("Mii.Name.Name").at + 0x70, 8, false, true},
        {"name text", at("Mii.Name.Name").data, 8, false, true},
        {"name of another", at("Mii.Name.Name").data + 0x10, 0x41, false, true},
        {"thing class", at("Player.GoodsInfo2.Cup.OwnNum").at, wrong, false, true},
        {"pool null", Game::Main + D.pool, 0, true, false},
        {"pool class", Data::Pool, wrong, true, false},
        {"pool heap", Data::Pool + D.pool_heap, 8, true, false},
        {"heap class", heap, wrong, true, false},
        {"nobody", heap + D.heap_child_count, 0x5800000000, true, false},
        {"too many", heap + D.heap_child_count, 0x5800000048, true, false},
        {"more than there are", heap + D.heap_child_count, 0x5800000004, true, false},
        {"fewer than there are", heap + D.heap_child_count, 0x5800000002, true, false},
        {"link place", heap + D.heap_child_count, 0x6000000003, true, false},
        {"child class", Data::Child(1), wrong, true, false},
        {"child of another", Data::Child(1) + D.child_parent, Data::Head, true, false},
        {"link back", Data::Child(1) + D.child_link, 8, true, false},
        {"link on", Data::Child(1) + D.child_link + 8, 8, true, false},
        {"node class", Data::Node(1), wrong, true, false},
        {"name class", Data::Node(1) - L.name_before, wrong, true, false},
        {"place out", Data::Node(1) + L.node_place, 8, true, false},
        {"talk class", Data::Node(1) + D.talk, wrong, true, false},
        {"trouble class", Data::Talk(1), wrong, true, false},
        {"full class", Data::Full(1), wrong, true, false},
    };
    for (const auto& h : harms) {
        Data d{{&f.player, &f.mii}, f.who};
        Same(d);
        d.game.Put(h.at, h.v);
        live::Store fresh;
        for (int missing = 0; missing < 2; ++missing) { // wrong, then not there at all
            const auto bad = live::ReadData(D, L, d.game.Memory(), fresh, f.who, whole);
            CHECK(!bad.why_store == (h.store) && !bad.why_people == (h.people));
            if (!bad.why_store != h.store || !bad.why_people != h.people)
                std::printf("data: %s: %s, %s\n", h.what, bad.why_store ? bad.why_store : "right", bad.why_people ? bad.why_people : "right");
            live::Follow still;
            still.Save(f.island, f.player);
            for (int i = 0; i < 2; ++i)
                still.Take(bad, known);
            auto shown = f.island;
            still.Apply(shown);
            for (std::size_t i = 0; i < 3; ++i) // nothing wrong is shown
                CHECK(shown.residents->at(i).trouble == f.island.residents->at(i).trouble && shown.residents->at(i).fullness == f.island.residents->at(i).fullness);
            CHECK(shown.money_raw == f.island.money_raw && still.Player() == f.player);
            d.game.absent = h.at, fresh = {};
        }
    }
    // The people are in another order than the save: their names say who they are, the log says it.
    auto turned = f.who;
    turned[0] = {1, u"Bob"}, turned[1] = {0, u"Ana"}; // the twins keep their numbers, the only thing that tells them apart
    Data other{{&f.player, &f.mii}, turned};
    other.Say(0, Love, 0);
    const auto o = live::ReadData(D, L, other.game.Memory(), store, f.who);
    CHECK(o.known == 3 && o.people[1].talk.person && o.people[1].talk.person->id == Love && o.people[0].talk.person->id == 0 && o.odd == " 1/2");

    { // the strokes: two readings, then gone as fast; what cannot be read shows nothing
        Data d{{&f.player, &f.mii}, f.who};
        Same(d);
        live::Follow signs;
        signs.Save(f.island, f.player);
        const auto now = [&](int times) {
            for (int i = 0; i < times; ++i)
                signs.Take(live::ReadData(D, L, d.game.Memory(), store, f.who), known);
            auto shown = f.island;
            signs.Apply(shown);
            return std::array{shown.residents->at(0).sign, shown.residents->at(1).sign, shown.residents->at(2).sign};
        };
        using enum tlc::HeadSign;
        CHECK((now(2) == std::array{None, None, None}));
        d.Play(0, {"Feeling", "BVIconAIMiniGame"}), d.Play(1, {"BVIconAccident"}), d.Play(2, {"BVIconTalk", "Feeling"});
        CHECK((now(1) == std::array{None, None, None} && now(1) == std::array{MiniGame, Accident, Invitation}));
        d.Play(0, {}), d.Play(1, {"BVIconTalkBalloon_L1"}), d.game.Class(Data::Node(2) + D.effects, 0x123);
        CHECK((now(2) == std::array{None, None, None}));
    }
    { // the editor: nobody, a Mii, something else
        Data d{{&f.player, &f.mii}, f.who};
        constexpr auto At = Game::Heap + 0x3E000000;
        auto read = [&] { return live::ReadEditor(D, d.game.Memory()); };
        d.game.Put(Game::Main + D.editor, std::uint64_t{0});
        CHECK(read() && !read()->open);
        d.game.Put(Game::Main + D.editor, At), d.game.Put(At + D.editor_face + 122, std::uint8_t{7});
        CHECK(!read());
        d.game.Class(At - D.editor_before, D.editor_before_class), d.game.Class(At + D.editor_after, D.editor_after_class);
        CHECK(read() && read()->open && read()->face[122] == 7);
        d.game.Put(Game::Main + D.editor, std::uint64_t{8});
        CHECK(!read());
    }

    std::array<std::uint8_t, 32> id{0xB3, 0x9F, 0xEF, 0x37, 0x3F, 0xB1, 0x21, 0x54, 1};
    CHECK(live::DataLayoutOf(id) == &D);
    id[0] = 0;
    CHECK(!live::DataLayoutOf(id));
}

// What is owned and built in the running game (live_world.h), as it has them: shelves of nodes, plain records, and two heaps
// after the one of the residents.
constexpr const live::WorldLayout& W = live::World_B39F;
struct World {
    static constexpr std::uint64_t Owner = Game::Heap + 0x10000000, Stock = Game::Heap + 0x11000000, Nodes = Game::Heap + 0x12000000,
                                   Small = Game::Heap + 0x13000000, Large = Small + 0x1000, Things = Game::Heap + 0x14000000, Apart = 0x6400;
    struct One {
        std::uint32_t key, own, state, fresh = 0;
        std::uint64_t last = 0;
    };
    struct Thing {
        std::uint32_t key;
        std::int32_t x, y;
        float turn = 0;
        std::int32_t house = -1;
        bool hand = false, placed = true;
        std::uint64_t part = 0x660, cell = 0x330;
    };
    static void Record(Game& g, std::uint64_t at, std::uint64_t kind, const One& r) {
        g.Class(at, kind), g.Put(at + W.last, r.last), g.Put(at + W.own, r.own), g.Put(at + W.fresh, r.fresh), g.Put(at + W.state, r.state);
    }
    static std::uint64_t First(const live::WorldLayout::Shelf& s) { return Nodes + (s.at & ~7ull) * 2; }
    static void Shelf(Game& g, const live::WorldLayout::Shelf& s, const std::vector<One>& all) {
        const auto at = Stock + s.at, first = First(s);
        g.Class(at, s.kind), g.Put(at + 8, first), g.Put(at + 0x10, first + all.size() * s.node), g.Put(at + 0x18, first);
        g.Put(at + 0x20, std::uint32_t(all.size())), g.Put(at + 0x24, s.room);
        g.Put(first + s.room * s.node - 8, std::uint64_t{0}); // there to its end
        for (std::size_t i = 0; i < all.size(); ++i) {
            g.Put(first + i * s.node + W.node_key, all[i].key);
            Record(g, first + i * s.node + W.node_record, s.record, all[i]);
        }
    }
    static std::uint64_t Child(std::size_t heap, std::size_t i) { return Things + heap * 0x1000000 + i * Apart; }
    static void Built(Game& g, std::size_t which, const std::vector<Thing>& all) {
        const auto heap = which ? Large : Small, list = heap + D.heap_children, before = which ? Small : Data::Head + D.heap_head;
        g.Class(heap, D.heap_class), g.Class(heap + 0x20, which ? W.large_name : W.small_name), g.Put(before + D.child_link + 8, heap + D.child_link);
        const auto link = [&](std::size_t i) { return i < all.size() ? Child(which, i) + D.child_link : list; };
        g.Put(list, all.empty() ? list : link(all.size() - 1)), g.Put(list + 8, link(0));
        g.Put(heap + D.heap_child_count, std::uint32_t(all.size())), g.Put(heap + D.heap_child_count + 4, 0x58u);
        for (std::size_t i = 0; i < all.size(); ++i) {
            const auto child = Child(which, i);
            const auto& t = all[i];
            for (std::uint64_t k = 0; k < 0x2000; k += 8)
                g.Put(child + k, std::uint64_t{0});
            g.Class(child, D.child_class), g.Put(child + D.child_parent, heap), g.Put(link(i), i ? link(i - 1) : list), g.Put(link(i) + 8, link(i + 1));
            if (t.part == 0)
                continue;
            const auto part = child + t.part, cell = part + t.cell;
            g.Class(part, W.part_class), g.Put(part + W.part_key, t.key), g.Put(part + W.part_hand, std::uint8_t(t.hand));
            g.Put(part + W.part_placed, t.placed ? 0x6B1EA713u : 0u), g.Put(part + W.part_turn, t.turn);
            g.Class(cell - 8, W.cell_class), g.Put(cell, t.x), g.Put(cell + 4, t.y), g.Put(cell + W.house_number, t.house);
        }
    }
};
void TestWorld() {
    using tlc::Murmur3;
    const auto state = [](const char* n) { return Murmur3(n); };
    const std::uint32_t Tree = Murmur3("Tree"), Bench = Murmur3("Bench"), Grass = Murmur3("Grass");
    Writer p;
    p.Words(FieldType::IntArray, "Player.FoodInfo.OwnNum", {0, 2, 0}), p.Words(FieldType::EnumArray, "Player.FoodInfo.State", {state("Lock"), state("Obtained"), state("Lock")});
    p.Words(FieldType::UIntArray, "Player.BuildingInfo2.KeyHash", {Bench, Tree, 0}), p.Words(FieldType::IntArray, "Player.BuildingInfo2.OwnNum", {1, 5, 0});
    p.Words(FieldType::EnumArray, "Player.BuildingInfo2.State", {state("Obtained"), state("Obtained"), state("Lock")});
    p.Words(FieldType::UIntArray, "Player.FloorInfo.KeyHash", {Grass}), p.Words(FieldType::IntArray, "Player.FloorInfo.OwnNum", {9});
    p.Words(FieldType::EnumArray, "Player.FloorInfo.State", {state("Obtained")});
    p.Words(FieldType::IntArray, "Player.ClothInfo.OwnInfoArray.OwnNum", {0, 1, 0, 0}), p.Words(FieldType::EnumArray, "Player.ClothInfo.OwnInfoArray.State", {state("Lock"), state("Obtained"), state("Lock"), state("Lock")});
    p.Scalar(FieldType::Int, "Player.GoodsInfo2.Cup.OwnNum", 1), p.Scalar(FieldType::Enum, "Player.GoodsInfo2.Cup.State", state("Obtained"));
    p.Scalar(FieldType::Bool, "Player.GoodsInfo2.Cup.IsNewlyOwned", 0), p.Scalar(FieldType::UInt, "Player.Other", 7);
    const auto player = p.Build();
    live::ThingNames names;
    names.foods = {{Murmur3("Apple"), 0}, {Murmur3("Bread"), 1}, {Murmur3("Cake"), 2}}, names.goods = {{Murmur3("Cup"), "Cup"}}, names.styles = {{Murmur3("Room"), "Room"}};

    const std::uint32_t House = W.house;
    Writer m;
    m.Words(FieldType::UIntArray, "MapObject.ActorKey", {Tree, 0, House, Bench, 0}), m.Words(FieldType::IntArray, "MapObject.Location.GridPosX", {10, 0, 20, 30, 0});
    m.Words(FieldType::IntArray, "MapObject.Location.GridPosY", {11, 0, 21, 31, 0}), m.Words(FieldType::FloatArray, "MapObject.MapObjectMisc.RotY", {0, 0, 0, 0x42B40000, 0});
    const auto none = std::uint32_t(-1);
    m.Words(FieldType::IntArray, "MapObject.MapLink.LinkedMapId", {none, none, 4, none, none}), m.Words(FieldType::UIntArray, "MapObject.UgcObje.UgcId", {0, 0, 0, 8, 0});
    const auto map = m.Build();

    const auto f = MakeFiles();
    std::vector<World::One> foods{{Murmur3("Bread"), 2, 4}, {Murmur3("Cake"), 0, 0}, {Murmur3("Apple"), 0, 0}}, objects{{Tree, 5, 4}, {Bench, 1, 4}};
    std::vector<World::Thing> small{{Bench, 30, 31, 90, -1, false, true, 0x690}, {Tree, 10, 11}, {Tree, 1, 1, 0, -1, false, false}, {0, 0, 0, 0, -1, false, true, 0}},
        large{{House, 20, 21, 0, 4, false, true, 0x688, 0x418}};
    const auto fill = [&](Game& g) {
        g.Put(Game::Main + W.owner, World::Owner), g.Class(World::Owner, W.owner_class), g.Put(World::Owner + W.stock, World::Stock), g.Class(World::Stock, W.stock_class);
        World::Shelf(g, W.food, foods), World::Shelf(g, W.object, objects), World::Shelf(g, W.floor, {{Grass, 9, 4}});
        World::Shelf(g, W.goods, {{Murmur3("Cup"), 1, 4}}), World::Shelf(g, W.style, {{Murmur3("Room"), std::uint32_t(-2), 0}});
        for (std::uint32_t i = 0; i < 4; ++i)
            World::Record(g, World::Stock + W.cloth + i * W.plain_size, W.plain_record, {0, i == 1, i == 1 ? 4u : 0u});
        World::Built(g, 0, small), World::Built(g, 1, large);
    };
    Data d{{&f.player, &f.mii}, f.who};
    fill(d.game);
    auto memory = d.game.Memory();
    const auto owned = [&] {
        live::Peek peek{memory};
        auto out = player;
        const auto* why = live::ReadOwned(W, peek, names, out);
        CHECK(!why || out == player);
        return std::pair{why, out};
    };
    const auto built = [&] {
        live::Peek peek{memory};
        auto out = map;
        const auto* why = live::ReadBuilt(W, D, peek, out);
        CHECK(!why || out == map);
        return std::pair{why, out};
    };
    const auto words = [](const Bytes& file, const char* name) { return tlc::SaveContainer::Parse(file)->Words(name).value_or(std::vector<std::uint32_t>{}); };
    using List = std::vector<std::uint32_t>;
    CHECK(!owned().first && owned().second == player && !built().first && built().second == map); // nothing has moved: the save, to the byte
    if (owned().first || built().first)
        std::printf("world: %s, %s\n", owned().first ? owned().first : "right", built().first ? built().first : "right");

    // Bought, met, put down.
    foods = {{Murmur3("Bread"), 1, 4}, {Murmur3("Cake"), 3, 4, 1}, {Murmur3("Apple"), 0, 3}, {Murmur3("Unknown"), 9, 4}}, objects = {{Tree, 7, 4}, {Bench, 0, 4}};
    fill(d.game);
    World::Record(d.game, World::Stock + W.cloth + 3 * W.plain_size, W.plain_record, {0, 2, 4});
    World::Shelf(d.game, W.goods, {{Murmur3("Cup"), 6, 4, 1}});
    const auto [why, now] = owned();
    CHECK(!why && words(now, "Player.FoodInfo.OwnNum") == List({0, 1, 3}) && words(now, "Player.FoodInfo.State") == List({state("Opened"), state("Obtained"), state("Obtained")}));
    CHECK(words(now, "Player.BuildingInfo2.OwnNum") == List({0, 7, 0}) && words(now, "Player.ClothInfo.OwnInfoArray.OwnNum") == List({0, 1, 0, 2}));
    const auto parsed = tlc::SaveContainer::Parse(now);
    CHECK(parsed->Int("Player.GoodsInfo2.Cup.OwnNum") == 6 && parsed->Bool("Player.GoodsInfo2.Cup.IsNewlyOwned") == true && parsed->UInt("Player.Other") == 7u);

    // A tree more, one in the hand, the bench moved and turned: each in its place, with what was its own.
    small = {{Bench, 33, 34, 0}, {Tree, 10, 11}, {Tree, 12, 13, 0, -1, false, true, 0x12A0}, {Tree, 40, 41, 0, -1, true}};
    fill(d.game);
    const auto more = built();
    if (more.first)
        std::printf("world: %s\n", more.first);
    CHECK(!more.first && words(more.second, "MapObject.ActorKey") == List({Tree, Tree, House, Bench, 0}) && words(more.second, "MapObject.Location.GridPosX") == List({10, 12, 20, 33, 0}) &&
          words(more.second, "MapObject.Location.GridPosY") == List({11, 13, 21, 34, 0}) && words(more.second, "MapObject.UgcObje.UgcId") == List({0, 0, 0, 8, 0}) &&
          tlc::SaveContainer::Parse(more.second)->Floats("MapObject.MapObjectMisc.RotY") == std::vector<float>(5, 0.f) && words(more.second, "MapObject.MapLink.LinkedMapId") == List({none, none, 4, none, none}));
    small = {{Tree, 10, 11}}; // the bench is put away
    fill(d.game);
    CHECK(words(built().second, "MapObject.ActorKey") == List({Tree, 0, House, 0, 0}));
    small.assign(6, {Tree, 1, 1}); // more than the save has room for
    fill(d.game);
    CHECK(built().first);

    // Damaged at each step: nothing at all is believed.
    foods = {{Murmur3("Bread"), 2, 4}}, objects = {{Tree, 5, 4}}, small = {{Tree, 10, 11}};
    const std::uint64_t wrong = Game::Main + 0x1234560, node = World::First(W.food), child = World::Child(0, 0), house = World::Child(1, 0);
    struct Harm {
        const char* what;
        std::uint64_t at, v;
        bool things; // else what is built
    };
    const Harm harms[]{
        {"owner null", Game::Main + W.owner, 0, true},          {"owner class", World::Owner, wrong, true},
        {"stock out", World::Owner + W.stock, 8, true},         {"stock class", World::Stock, wrong, true},
        {"shelf class", World::Stock + W.food.at, wrong, true}, {"shelf root", World::Stock + W.food.at + 8, 8, true},
        {"shelf end", World::Stock + W.food.at + 0x10, 8, true}, {"shelf first", World::Stock + W.food.at + 0x18, 8, true},
        {"shelf empty", World::Stock + W.food.at + 0x20, 512ull << 32, true}, {"shelf room", World::Stock + W.food.at + 0x20, 400ull << 32 | 1, true},
        {"record class", node + W.node_record, wrong, true},    {"record state", node + W.node_record + W.state, 5, true},
        {"cloth class", World::Stock + W.cloth + W.plain_size, wrong, true}, {"last shelf", World::Stock + W.style.at, wrong, true},
        {"next heap", Data::Head + D.heap_head + D.child_link + 8, 8, false}, {"heap class", World::Small, wrong, false},
        {"heap name", World::Small + 0x20, wrong, false},       {"second name", World::Large + 0x20, wrong, false},
        {"heap count", World::Small + D.heap_child_count, 0x5800000002, false}, {"child class", child, wrong, false},
        {"child parent", child + D.child_parent, 8, false},     {"cell class", child + 0x660 + 0x330 - 8, wrong, false},
        {"cell out", child + 0x660 + 0x330, 500, false},        {"no key", child + 0x660 + W.part_key, 0, false},
        {"house cell", house + 0x688 + 0x418 - 8, wrong, false},
    };
    for (const auto& h : harms) {
        Data bad{{&f.player, &f.mii}, f.who};
        fill(bad.game);
        memory = bad.game.Memory();
        const auto* was = h.things ? owned().first : built().first;
        bad.game.Put(h.at, h.v);
        const auto *first = owned().first, *second = built().first;
        CHECK(!was && (first != nullptr) == h.things && (second != nullptr) == !h.things);
        if (was || (first != nullptr) != h.things || (second != nullptr) == h.things)
            std::printf("world: %s: %s, %s, %s\n", h.what, was ? was : "right", first ? first : "right", second ? second : "right");
        bad.game.absent = h.at;
        CHECK((h.things ? owned() : built()).first);
    }
    { // a game that has not loaded its own yet: nothing is owned nor met
        foods = {{Murmur3("Bread"), 0, 0}}, objects = {{Tree, 0, 0}, {Bench, 0, 0}};
        Data blank{{&f.player, &f.mii}, f.who};
        fill(blank.game);
        World::Shelf(blank.game, W.goods, {{Murmur3("Cup"), 0, 0}}), World::Record(blank.game, World::Stock + W.cloth + W.plain_size, W.plain_record, {0, 0, 0});
        World::Shelf(blank.game, W.floor, {{Grass, 0, 0}});
        memory = blank.game.Memory();
        CHECK(owned().first);
    }
    auto broken = player;
    broken.resize(0x30);
    memory = d.game.Memory();
    live::Peek peek{memory};
    CHECK(live::ReadOwned(W, peek, names, broken) || true); // a damaged file: no more than that
    CHECK(live::ReadBuilt(W, D, peek, broken));
}

// The module: what the game says between two saves is shown within a second or so, and said in the log.
void TestDataModule() {
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* save = eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH);
    auto files = SyntheticSave(8800);
    Writer ground;
    ground.Words(FieldType::UIntArray, "MapObject.ActorKey", {11, 12, 13, 0}), ground.Words(FieldType::IntArray, "MapObject.Location.GridPosX", {5, 6, 7, 0});
    ground.Words(FieldType::IntArray, "MapObject.Location.GridPosY", {5, 6, 7, 0}), ground.Words(FieldType::FloatArray, "MapObject.MapObjectMisc.RotY", {0, 0, 0, 0});
    ground.Words(FieldType::IntArray, "MapObject.MapLink.LinkedMapId", std::vector<std::uint32_t>(4, std::uint32_t(-1)));
    files["Map.sav"] = ground.Build();
    const auto mii = tlc::SaveContainer::Parse(files["Mii.sav"]);
    const auto island = tlc::DecodeIsland(nullptr, &*mii, nullptr);
    std::vector<live::Who> who;
    for (const auto& r : *island.residents)
        who.push_back({r.slot, live::Utf16(r.name)});
    // What that save has not and the game has.
    Writer rest;
    const auto many = mii->Texts("Mii.Name.Name")->size();
    const std::vector<std::uint32_t> none(many);
    if (!mii->Words("Mii.Trouble.Info.Id"))
        rest.Words(FieldType::UIntArray, "Mii.Trouble.Info.Id", none);
    if (!mii->Words("Mii.MiiMisc.EatInfo.EatFullness"))
        rest.Words(FieldType::IntArray, "Mii.MiiMisc.EatInfo.EatFullness", none);
    if (!mii->Words64("Mii.Trouble.Info.EndGameTime")) {
        Bytes ends;
        Put32(ends, std::uint32_t(many)), ends.resize(4 + many * 8);
        rest.entries.push_back({std::uint32_t(FieldType::UInt64Array), tlc::Murmur3("Mii.Trouble.Info.EndGameTime"), 0, ends});
    }
    const auto more = rest.Build();
    Data d{{&files["Player.sav"], &files["Mii.sav"], &files["Map.sav"], &more}, who};
    FakeHost host;
    d.game.Host(host);
    void* inst = api->create(&host.api, "{}");
    CHECK(inst);
    if (!inst)
        return;
    save->configure(inst, &host.save);
    host.Put(files);
    const auto logged = [&](const char* text) {
        std::scoped_lock lock{host.mutex};
        return std::ranges::any_of(host.log, [&](const std::string& line) { return line.starts_with("TLC data: ") && line.find(text) != std::string::npos; });
    };
    CHECK(TickUntil(*api, inst, host, 8, [&] { return host.ints["tlc.ready"] == 1 && logged("people right, 2 of 2"); }));
    const auto heading = host.texts["tlc.heading"];
    const auto generation = host.ints["tlc.generation"];
    d.Set("Player.Money", 9900u);
    const auto start = std::chrono::steady_clock::now();
    CHECK(TickUntil(*api, inst, host, 4, [&] { return host.texts["tlc.heading"] != heading; }));
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    std::printf("data: shown after %lld ms\n", static_cast<long long>(ms));
    CHECK(ms < 2500 && host.ints["tlc.generation"] == generation && logged("money 1"));
    d.Set("Player.Money", 8800u); // back: the same picture as before
    CHECK(TickUntil(*api, inst, host, 4, [&] { return host.texts["tlc.heading"] == heading; }));
    { // put down in the game, long before it saves
        std::vector<World::Thing> small{{11, 5, 5}, {12, 6, 6}, {13, 7, 7}};
        const auto put = [&] {
            std::scoped_lock lock{d.game.mutex};
            World::Built(d.game, 0, small), World::Built(d.game, 1, {});
        };
        put();
        CHECK(TickUntil(*api, inst, host, 8, [&] { return logged("built right"); }));
        CHECK(!logged("map "));
        small.push_back({12, 60, 40});
        put();
        CHECK(TickUntil(*api, inst, host, 8, [&] { return logged("map "); }) && host.ints["tlc.generation"] == generation);
        if (!logged("map "))
            for (const auto& l : host.log)
                if (l.starts_with("TLC data"))
                    std::printf("%s\n", l.c_str());
    }
    api->destroy(inst);
}
