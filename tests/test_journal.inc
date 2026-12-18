// SPDX-License-Identifier: GPL-3.0-or-later
// [JOURNAL] The island's journal: pairs of made-up saves, what they prove and what they do not; its file; its page.

namespace journal_test {

namespace jn = tlc::journal;
using jn::Kind;

constexpr std::int64_t Start = 1'700'000'000; // 2023-11-14, 22:13 UTC
constexpr std::int64_t Hour = 3600, Day = 24 * Hour;

struct One {
    std::uint64_t entered = 0;
    std::u16string name;
    bool feminine = false;
    std::int32_t level = 0, house = -1;
    std::vector<std::uint32_t> given;
    std::uint32_t loved = 0, hated = 0;
};
struct Pair {
    std::uint32_t a, b;
    const char *social = "Know", *back = nullptr; // how b sees a, when it is not the same
    std::uint64_t set = 0;
    bool fight = false;
    const char *kin = "Other", *kin_back = "Other";
};
// A save that can be changed, then written as the game writes it.
struct World {
    std::uint64_t boot = 111, play = 1000;
    std::int64_t time = Start;
    std::int64_t lines = 5;
    std::map<std::uint32_t, One> people; // by slot
    std::vector<Pair> pairs;
    std::map<std::int32_t, tlc::Position> houses{{1, {10, 10}}, {2, {20, 10}}, {3, {30, 10}}};
    bool shop = false;

    void Later(std::int64_t seconds) { time += seconds, play += std::uint64_t(seconds) / 4; }

    static void Big(Writer& w, tlc::FieldType t, const char* name, const std::vector<std::uint64_t>& v, bool array) {
        Bytes h;
        if (array)
            Put32(h, std::uint32_t(v.size()));
        for (const auto x : v)
            Put32(h, std::uint32_t(x)), Put32(h, std::uint32_t(x >> 32));
        w.entries.push_back({std::uint32_t(t), tlc::Murmur3(name), 0, h});
    }
    std::optional<jn::Facts> Facts() const {
        Writer p, m, a;
        Big(p, FieldType::UInt64, "Player.FirstBootTime", {boot}, false);
        Big(p, FieldType::UInt64, "Player.PlayTime", {play}, false);
        Big(p, FieldType::Int64, "MiiHistory.NextId", {std::uint64_t(lines)}, false);
        Bytes clock;
        Put32(clock, 208);
        clock.resize(4 + 208);
        for (int i = 0; i < 8; ++i)
            clock[std::size_t(4 + 0x40 + i)] = std::uint8_t(std::uint64_t(time) >> (8 * i));
        clock[4 + 0x74] = 0x10, clock[4 + 0x75] = 0x0E; // an hour ahead
        p.entries.push_back({std::uint32_t(FieldType::Binary), tlc::Murmur3("Player.LastClockSnapshot"), 0, clock});
        const auto market = tlc::Murmur3("FacilityMarket"), food = tlc::Murmur3("FacilitySupermarket");
        p.Words(FieldType::UIntArray, "Player.BuildingInfo2.KeyHash", {food, market});
        p.Words(FieldType::EnumArray, "Player.BuildingInfo2.State", {tlc::Murmur3("Obtained"), tlc::Murmur3(shop ? "Opened" : "Lock")});

        const std::size_t n = people.empty() ? 0 : people.rbegin()->first + 1;
        std::vector<std::u16string> names(n);
        std::vector<std::uint32_t> level(n), home(n, std::uint32_t(-1)), pronoun(n), best(n), worst(n);
        std::vector<std::uint64_t> entered(n);
        Bytes given;
        Put32(given, std::uint32_t(n));
        for (std::uint32_t s = 0; s < n; ++s) {
            const auto at = people.find(s);
            Bytes bits(16);
            if (at != people.end()) {
                const auto& o = at->second;
                names[s] = o.name, level[s] = std::uint32_t(o.level), home[s] = std::uint32_t(o.house), entered[s] = o.entered;
                pronoun[s] = tlc::Murmur3(o.feminine ? "She" : "He"), best[s] = o.loved, worst[s] = o.hated;
                for (const auto g : o.given)
                    bits[g / 8] |= std::uint8_t(1 << (g % 8));
            }
            Put32(given, std::uint32_t(bits.size()));
            given.insert(given.end(), bits.begin(), bits.end());
        }
        m.Strings(FieldType::WString32Array, "Mii.Name.Name", names, 32, true);
        m.Words(FieldType::IntArray, "Mii.MiiMisc.SatisfyInfo.Level", level);
        m.Words(FieldType::IntArray, "Mii.Location.HouseMapId", home);
        m.Words(FieldType::EnumArray, "Mii.Name.PronounType", pronoun);
        m.Words(FieldType::UIntArray, "Mii.MiiMisc.EatInfo.UltraBestId", best);
        m.Words(FieldType::UIntArray, "Mii.MiiMisc.EatInfo.WorstId", worst);
        m.entries.push_back({std::uint32_t(FieldType::BinaryArray), tlc::Murmur3("Mii.MiiMisc.EatInfo.GivenFlag"), 0, given});
        Big(m, FieldType::UInt64Array, "Mii.MiiMisc.EntryInfo.NewEntryGameTime", entered, true);
        std::vector<std::uint32_t> ia, ib, social, kin, meter;
        std::vector<std::uint64_t> set;
        std::vector<bool> fight;
        for (const auto& t : pairs) {
            ia.push_back(t.a), ib.push_back(t.b), set.push_back(t.set), fight.push_back(t.fight);
            social.push_back(tlc::Murmur3(t.social)), social.push_back(tlc::Murmur3(t.back ? t.back : t.social));
            kin.push_back(tlc::Murmur3(t.kin)), kin.push_back(tlc::Murmur3(t.kin_back));
            meter.push_back(100), meter.push_back(100);
        }
        m.Words(FieldType::IntArray, "Relation.Info.RelationId.Id_a", ia);
        m.Words(FieldType::IntArray, "Relation.Info.RelationId.Id_b", ib);
        m.Words(FieldType::EnumArray, "Relation.Info.DirectionalInfo.BaseRelationType", social);
        m.Words(FieldType::EnumArray, "Relation.Info.DirectionalInfo.BloodType", kin);
        m.Words(FieldType::IntArray, "Relation.Info.DirectionalInfo.Meter", meter);
        m.Flags("Relation.Info.IsFight", fight);
        Big(m, FieldType::UInt64Array, "Relation.Info.TypeSetTime", set, true);

        std::vector<std::uint32_t> actor{food}, x{50}, y{50}, link{std::uint32_t(-1)};
        if (shop)
            actor.push_back(market), x.push_back(60), y.push_back(40), link.push_back(std::uint32_t(-1));
        for (const auto& [id, cell] : houses)
            actor.push_back(tlc::Murmur3("House")), x.push_back(std::uint32_t(cell.x)), y.push_back(std::uint32_t(cell.y)), link.push_back(std::uint32_t(id));
        a.Words(FieldType::UIntArray, "MapObject.ActorKey", actor);
        a.Words(FieldType::IntArray, "MapObject.Location.GridPosX", x);
        a.Words(FieldType::IntArray, "MapObject.Location.GridPosY", y);
        a.Words(FieldType::IntArray, "MapObject.MapLink.LinkedMapId", link);

        const auto ps = tlc::SaveContainer::Parse(p.Build()), ms = tlc::SaveContainer::Parse(m.Build()), as = tlc::SaveContainer::Parse(a.Build());
        CHECK(ps && ms && as);
        return jn::FactsFrom(tlc::DecodeIsland(&*ps, &*ms, &*as), *ps, *ms);
    }
};

World Three() {
    World w;
    w.people = {{0, {100, u"Alpha", false, 0, 1}}, {2, {200, u"Bravo", true, 3, 2}}, {5, {300, u"Charlie", false, 1, 3}}};
    w.pairs = {{0, 2, "Know", nullptr, 400}, {0, 5, "Other"}, {2, 5, "Friend", nullptr, 500}};
    return w;
}

const jn::Foods Table{{77, 4}, {88, 9}};

std::vector<jn::Event> Between(const World& a, const World& b, const jn::Foods* foods = &Table) {
    jn::Journal j;
    CHECK(jn::Take(j, *a.Facts(), foods) == jn::Verdict::First && j.events.empty()); // nothing from before the first use
    jn::Take(j, *b.Facts(), foods);
    return j.events;
}

// What each pair of saves proves, one thing at a time.
void TestEvents() {
    const World a = Three();
    const auto f = a.Facts();
    CHECK(f && f->people.size() == 3 && f->people[1].id == 200 && f->people[1].name == "Bravo" && f->people[1].feminine);
    CHECK(f->time == Start && f->offset == 3600 && f->ties && f->ties->size() == 3 && f->buildings && f->buildings->size() == 2);
    CHECK(f->people[0].door && f->people[0].door->x == 10);
    const auto after = [&](std::int64_t seconds, auto change) {
        World b = a;
        b.Later(seconds);
        change(b);
        return Between(a, b);
    };
    const auto only = [](const std::vector<jn::Event>& e, Kind kind, std::vector<jn::Id> who) {
        return e.size() == 1 && e[0].kind == kind && e[0].who == who;
    };
    const std::int32_t day = std::int32_t((Start + 3600) / Day);
    CHECK(after(Hour, [](World&) {}).empty());
    CHECK(Between(a, a).empty());
    { // someone new, at their own time; whose child they are, as their sheet says
        const auto e = after(3 * Day, [](World& b) {
            b.people[1] = {std::uint64_t(Start + Day), u"Delta", false, 0, 1};
            b.pairs.push_back({1, 2, "Know", nullptr, std::uint64_t(Start + Day - 60), false, "Parent", "Child"});
        });
        CHECK(only(e, Kind::Arrived, {std::uint64_t(Start + Day), 200}) && e[0].day == day + 1 && e[0].since == e[0].day && e[0].at == Start + Day);
    }
    // tied on the way in: what the player said of them, not something that happened; later, it did
    CHECK(after(Day, [](World& b) {
              b.people[1] = {std::uint64_t(Start + Hour), u"Delta"};
              b.pairs.push_back({1, 2, "Friend", nullptr, std::uint64_t(Start + Hour - 60)});
          }).size() == 1);
    CHECK(after(Day, [](World& b) {
              b.people[1] = {std::uint64_t(Start + Hour), u"Delta"};
              b.pairs.push_back({1, 2, "Friend", nullptr, std::uint64_t(Start + 2 * Hour)});
          }).size() == 2);
    { // gone: since the last save, no hour made up
        const auto e = after(5 * Day, [](World& b) { b.people.erase(5), b.pairs.resize(1); });
        CHECK(only(e, Kind::Left, {300}) && e[0].since == day && e[0].day == day + 5);
    }
    // another in the place of one who left
    CHECK(after(Day, [](World& b) { b.people[5] = {std::uint64_t(Start + 5), u"Echo"}; }).size() == 2);
    // the ties, when both say the same
    for (const auto& [name, kind] : {std::pair{"Friend", Kind::Friends}, {"Lover", Kind::Lovers}, {"Couple", Kind::Married},
                                     {"ExFriend", Kind::ExFriends}, {"ExLover", Kind::ExLovers}, {"Divorce", Kind::Divorced}}) {
        const auto e = after(2 * Day, [&](World& b) { b.pairs[0].social = name, b.pairs[0].set = std::uint64_t(Start + 2 * Hour); });
        CHECK(only(e, kind, {100, 200}) && e[0].day == day + 1 && e[0].since == e[0].day); // 01:13 there
        CHECK(after(Day, [&](World& b) { b.pairs[0].social = name, b.pairs[0].back = "Know", b.pairs[0].set = std::uint64_t(Start + 9); }).empty()); // one side only: not ours to tell
    }
    CHECK(after(Day, [](World& b) { b.pairs[1].social = "Know", b.pairs[1].set = std::uint64_t(Start + 9); }).empty()); // they met: no event
    { // without the time of the tie: since the last save
        const auto e = after(2 * Day, [](World& b) { b.pairs[0].social = "Friend", b.pairs[0].set = 0; });
        CHECK(only(e, Kind::Friends, {100, 200}) && e[0].since == day && e[0].day == day + 2);
    }
    CHECK(only(after(Day, [](World& b) { b.pairs[2].fight = true; }), Kind::Fight, {200, 300}));
    CHECK(only(after(Day, [](World& b) { b.people[0].level = 2; }), Kind::Level, {100}));
    CHECK(after(Day, [](World& b) { b.people[2].level = 2; }).empty());
    // houses
    CHECK(only(after(Day, [](World& b) { b.houses[4] = {40, 10}, b.people[0].house = 4; }), Kind::Moved, {100}));
    CHECK(only(after(Day, [](World& b) { b.people[0].house = 2; }), Kind::Together, {100, 200}));
    CHECK(only(after(Day, [](World& b) { b.houses[4] = {40, 10}, b.people[0].house = b.people[2].house = 4; }), Kind::Together, {100, 200})); // once
    CHECK(after(Day, [](World& b) { b.houses[1] = {12, 12}; }).empty());  // the same house, put elsewhere
    CHECK(after(Day, [](World& b) { b.houses[4] = {10, 10}, b.houses.erase(1), b.people[0].house = 4; }).empty()); // the same place
    { // a building, the first time
        const auto e = after(Day, [](World& b) { b.shop = true; });
        CHECK(e.size() == 1 && e[0].kind == Kind::Building && e[0].thing == tlc::Murmur3("FacilityMarket") && e[0].who.empty());
        World with = a, without = a;
        with.shop = true, without.Later(Day);
        CHECK(Between(with, without).empty());
    }
    { // a food that was given, and is one of the loved or the hated; the taste alone is a secret
        CHECK(after(Day, [](World& b) { b.people[0].loved = 77, b.people[0].hated = 88; }).empty());
        CHECK(after(Day, [](World& b) { b.people[0].loved = 77, b.people[0].given = {5}; }).empty());
        const auto e = after(Day, [](World& b) { b.people[0].loved = 77, b.people[0].given = {4, 5}; });
        CHECK(only(e, Kind::Food, {100}) && e[0].thing == 77 && e[0].taste == 0);
        const auto h = after(Day, [](World& b) { b.people[0].hated = 88, b.people[0].given = {9}; });
        CHECK(only(h, Kind::Food, {100}) && h[0].taste == std::uint8_t(jn::Taste::Worst));
    }
    { // the game's tables come later: nothing is lost, and it is said since the right day
        World b = a, c = a;
        b.Later(Day), b.people[0].loved = 77, b.people[0].given = {4};
        c = b, c.Later(2 * Day);
        jn::Journal j;
        jn::Take(j, *a.Facts(), nullptr), jn::Take(j, *b.Facts(), nullptr), jn::Take(j, *c.Facts(), nullptr);
        CHECK(j.events.empty());
        jn::Take(j, *c.Facts(), &Table);
        CHECK(only(j.events, Kind::Food, {100}) && j.events[0].since == day && j.events[0].day == day + 3);
        jn::Take(j, *c.Facts(), &Table);
        CHECK(j.events.size() == 1);
    }
    { // many levels of one day are one line
        jn::Journal j;
        World b = a;
        jn::Take(j, *b.Facts(), &Table);
        for (int i = 0; i < 3; ++i)
            b.Later(60), ++b.people[0].level, jn::Take(j, *b.Facts(), &Table);
        CHECK(j.events.size() == 1 && j.events[0].thing == 3 && j.events[0].number == 3);
    }
}

// Saves that are not the one after: nothing is told, and what did not happen any more goes.
void TestOthers() {
    const World a = Three();
    World b = a, c = a;
    b.Later(Day), b.pairs[0].social = "Friend", b.pairs[0].set = std::uint64_t(Start + Hour), ++b.lines;
    jn::Journal j;
    jn::Take(j, *a.Facts(), &Table), jn::Take(j, *b.Facts(), &Table);
    CHECK(j.events.size() == 1 && j.Fresh() && j.Newest() == 1);
    const auto kept = j.events;
    CHECK(jn::Take(j, *a.Facts(), &Table) == jn::Verdict::Older && j.events.empty()); // the older one, loaded again
    CHECK(jn::Take(j, *b.Facts(), &Table) == jn::Verdict::Next && j.events.size() == 1);
    CHECK(j.events[0].who == kept[0].who && j.events[0].at == kept[0].at && j.events[0].number == 2); // and back
    // the same game played on from the older save, for longer: the tie of `b` never was, another one is as old
    c.Later(3 * Day), c.pairs[1].social = "Lover", c.pairs[1].set = std::uint64_t(Start + 2 * Hour);
    CHECK(jn::Judge(*b.Facts(), *c.Facts()) == jn::Verdict::Older); // it has told less
    c.lines = 9;
    CHECK(jn::Judge(*b.Facts(), *c.Facts()) == jn::Verdict::Branch);
    const auto events = j.events.size();
    CHECK(jn::Take(j, *c.Facts(), &Table) == jn::Verdict::Branch && j.events.size() == events);
    World d = a; // someone who came before the last save, and was not in it
    d.Later(Day), d.people[7] = {std::uint64_t(Start - Day), u"Golf"};
    CHECK(jn::Judge(*a.Facts(), *d.Facts()) == jn::Verdict::Branch);
    World none = a; // everybody is another
    none.Later(Day);
    for (auto& [slot, who] : none.people)
        who.entered += std::uint64_t(Start);
    CHECK(jn::Judge(*a.Facts(), *none.Facts()) == jn::Verdict::Branch);
    // what a save does not say
    World blank = a;
    blank.boot = 0;
    CHECK(!blank.Facts());
    blank = a, blank.time = 0;
    CHECK(!blank.Facts());
    blank = a, blank.people[2].entered = 100;
    CHECK(!blank.Facts()); // two who cannot be told apart
    blank = a, blank.people[2].entered = 0;
    CHECK(blank.Facts()->people.size() == 2); // not here yet
}

void TestFile() {
    const auto folder = std::filesystem::temp_directory_path() / "tlc_journal";
    std::error_code error;
    std::filesystem::remove_all(folder, error);
    std::filesystem::create_directories(folder);
    // seventy residents, every pair, and more events than are kept
    World w;
    for (std::uint32_t s = 0; s < 70; ++s)
        w.people[s] = {1000 + s, u"Resident with a long name " + std::u16string(1, char16_t(u'A' + s % 26)), s % 2 == 0, 0, 1};
    for (std::uint32_t i = 0; i < 70; ++i)
        for (std::uint32_t k = i + 1; k < 70; ++k)
            w.pairs.push_back({i, k});
    jn::Journal j;
    const auto start = std::chrono::steady_clock::now();
    jn::Take(j, *w.Facts(), &Table);
    for (int i = 0; i < 8; ++i) {
        w.Later(Day);
        for (auto& [slot, who] : w.people)
            ++who.level;
        jn::Take(j, *w.Facts(), &Table);
    }
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    CHECK(j.events.size() == jn::MostEvents && j.Newest() == 560 && j.events.back().number == 560);
    const auto bytes = jn::Write(j);
    CHECK(bytes.size() < jn::MostFile / 2);
    std::printf("journal: 70 residents, 9 saves in %lld ms, %zu bytes\n", static_cast<long long>(ms), bytes.size());
    const auto back = jn::Read(bytes, w.boot);
    CHECK(back && back->events == j.events && back->next == j.next && jn::Write(*back) == bytes);
    CHECK(back->last->people[3].name == j.last->people[3].name && back->names.size() == 70);
    CHECK(!jn::Read(bytes, w.boot + 1));
    // damaged anywhere, cut anywhere: refused, never half read
    for (std::size_t i = 0; i < bytes.size(); i += 997) {
        auto bad = bytes;
        bad[i] ^= 0x10;
        CHECK(!jn::Read(bad, w.boot));
        CHECK(!jn::Read({bytes.begin(), bytes.begin() + std::ptrdiff_t(i)}, w.boot));
    }
    // two islands, each with its own; someone who has left keeps their name
    World a = Three(), other = Three();
    other.boot = 222;
    jn::Journal one, two;
    jn::Take(one, *a.Facts(), &Table), jn::Take(two, *other.Facts(), &Table);
    a.Later(Day), a.people.erase(5), a.pairs.resize(1);
    jn::Take(one, *a.Facts(), &Table);
    one.opened = 1;
    CHECK(jn::Store(folder, one) && jn::Store(folder, two) && jn::FileOf(folder, 111) != jn::FileOf(folder, 222));
    const auto l1 = jn::Load(folder, 111), l2 = jn::Load(folder, 222);
    CHECK(l1 && l2 && l1->events.size() == 1 && l2->events.empty() && !l1->Fresh());
    CHECK(l1->Find(300) && l1->Find(300)->name == "Charlie" && !l1->Find(999));
    // a write that stopped in the middle left only its own name behind
    std::ofstream{jn::FileOf(folder, 111).string() + ".tmp", std::ios::binary} << "half";
    CHECK(jn::Load(folder, 111)->events.size() == 1 && jn::Store(folder, one) && jn::Load(folder, 111));
    std::ofstream{jn::FileOf(folder, 111), std::ios::binary} << "damaged";
    CHECK(!jn::Load(folder, 111) && !jn::Load({}, 111) && !jn::Store({}, one));
    const auto d = jn::DateOf(19'675);
    CHECK(d.year == 2023 && d.month == 11 && d.day == 14 && jn::DateOf(0).year == 1970 && jn::DateOf(-1).day == 31);
    std::filesystem::remove_all(folder, error);
}

// The page, as the module calls it. `faces`, `game`: none here.
struct PageRun {
    tlc::JournalPage page;
    page_test::Tick tick;
    std::filesystem::path folder;
    std::uint32_t generation = 0;
    // What World::Facts reads, given to the page as a save of the module.
    void Save(const World& w) { page.Give(*w.Facts()); }
    void Run(int ticks = 2) {
        for (int i = 0; i < ticks; ++i) {
            tick.Next();
            const int before = tick.woken;
            page.Publish(tick);
            if (tick.woken != before)
                page.Work(folder);
        }
    }
};

void TestPage() {
    const auto folder = std::filesystem::temp_directory_path() / "tlc_journal_page";
    std::error_code error;
    std::filesystem::remove_all(folder, error);
    std::filesystem::create_directories(folder);
    World w = Three();
    {
        PageRun r;
        r.folder = folder, r.tick.shown = false, r.tick.can_build = true;
        r.Run();
        CHECK(r.tick.ints["journal.can_open"] == 0 && !r.page.Act(r.tick, "journal_open", 0));
        r.Save(w), r.Run();
        CHECK(r.tick.ints["journal.can_open"] == 1 && r.tick.ints["journal.empty"] == 1 && r.tick.ints["journal.open_x"] == 0);
        CHECK(r.tick.texts["journal.open_src"] == "module:tlc:journal:open:0");
        w.Later(Day), w.pairs[0].social = "Couple", w.pairs[0].set = std::uint64_t(Start + Hour);
        r.Save(w), r.Run();
        w.Later(Day), w.people.erase(5), w.pairs.resize(1), w.shop = true, w.people[0].level = 4;
        r.Save(w), r.tick.can_build = false, r.Run();
        CHECK(r.tick.texts["journal.open_src"] == "module:tlc:journal:open:1" && r.tick.ints["journal.open_x"] == tlc::journal::ButtonPitch);
        CHECK(r.tick.ints["journal.count"] == 0 && r.tick.opened < 0); // nothing opens by itself
        CHECK(r.page.Act(r.tick, "journal_open", 0) && r.tick.opened == tlc::nav::Journal);
        r.tick.coming = true, r.Run(1);
        CHECK(r.tick.texts["journal.open_src"].ends_with(":1") && r.page.Loaded(r.tick) && !r.page.Opening().empty());
    }
    { // the module started again: the file has it all, still new
        PageRun r;
        r.folder = folder, r.tick.shown = false;
        r.Save(w), r.Run();
        CHECK(r.tick.texts["journal.open_src"].ends_with(":1"));
        r.tick.shown = true, r.Run();
        CHECK(r.tick.ints["journal.count"] == 6 && r.tick.ints["journal.empty"] == 0 && r.tick.ints["journal.opened"] == 1); // two days, four lines
        CHECK(r.tick.texts["journal.open_src"].ends_with(":0"));
        CHECK(r.tick.texts["journal.t0"].find(":day:") != std::string::npos && r.tick.texts["journal.t4"].find(":day:") != std::string::npos);
        // the lines of the first day: the building, the level, who left (the last one found on top)
        CHECK(!r.page.Act(r.tick, "journal_first", 0) && !r.page.Act(r.tick, "journal_first", 99) && !r.page.Act(r.tick, "journal_first", -1));
        CHECK(r.page.Act(r.tick, "journal_first", 1) && r.tick.located && r.tick.located->x == 60 && !r.tick.gone_to);
        CHECK(r.page.Act(r.tick, "journal_first", 2) && r.tick.gone_to == 0u);
        CHECK(!r.page.Act(r.tick, "journal_first", 3)); // left
        CHECK(r.page.Act(r.tick, "journal_second", 5) && r.tick.gone_to == 2u);
        CHECK(r.page.Act(r.tick, "journal_first", 5) && r.tick.gone_to == 0u);
        // another save is shown, with someone else in that place: never their face beside this name
        const auto bare = r.tick.texts["journal.t2"];
        r.tick.face = 77, r.Run();
        const auto faced = r.tick.texts["journal.t2"];
        r.tick.lives = false, r.Run();
        CHECK(faced != bare && r.tick.texts["journal.t2"] == bare);
    }
    { // seen: it stays so; another island has its own journal; a damaged file begins again without a word
        PageRun r;
        r.folder = folder, r.tick.shown = false;
        r.Save(w), r.Run();
        CHECK(r.tick.texts["journal.open_src"].ends_with(":0"));
        World other = Three();
        other.boot = 222;
        r.Save(other), r.Run();
        CHECK(r.tick.ints["journal.empty"] == 1);
        r.Save(w), r.Run();
        CHECK(r.tick.ints["journal.empty"] == 0 && r.tick.texts["journal.open_src"].ends_with(":0"));
        std::ofstream{jn::FileOf(folder, 111), std::ios::binary} << "x";
        PageRun s;
        s.folder = folder;
        w.Later(Day), w.people[0].level = 9;
        s.Save(w), s.Run();
        CHECK(s.tick.ints["journal.empty"] == 1);
    }
    std::filesystem::remove_all(folder, error);
}

} // namespace journal_test

void TestJournal() {
    journal_test::TestEvents();
    journal_test::TestOthers();
    journal_test::TestFile();
    journal_test::TestPage();
}
