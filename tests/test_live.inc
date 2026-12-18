// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. [LIVE] Where the residents are in the running game
// (live_places.h), on a memory made up here: nothing in it comes from the game but the offsets and the names of classes.
namespace live_test {

namespace live = tlc::live;
constexpr const live::Layout& L = live::B39F;

// The memory of a game whose residents are outside: the objects live::Read goes through, and nothing else.
struct Game {
    static constexpr std::uint64_t Main = 0x8000000, MainSize = 0x5300000, Heap = 0x200000000, HeapEnd = 0x280000000;
    static constexpr std::uint64_t Manager = Heap + 0x1000, List = Heap + 0x2000, Entries = Heap + 0x3000, Nodes = Heap + 0x1000000,
                                   Apart = 0x1C2000; // between two residents
    std::map<std::uint64_t, std::uint8_t> bytes;
    std::mutex mutex;
    std::vector<std::uint32_t> outside; // in the order of the list
    std::uint64_t absent = 0;           // an address that cannot be read

    template <class T>
    void Put(std::uint64_t at, T v) {
        std::array<std::uint8_t, sizeof v> b;
        std::memcpy(b.data(), &v, sizeof v);
        for (std::size_t i = 0; i < b.size(); ++i)
            bytes[at + i] = b[i];
    }
    void Class(std::uint64_t at, std::uint64_t offset) { Put(at, Main + offset); }
    static std::uint64_t Node(std::uint32_t slot) { return Nodes + slot * Apart; }
    static std::uint64_t Place(std::uint32_t slot) { return Node(slot) + 0x17A8; }
    static std::uint64_t Matrix(std::uint32_t slot) { return Node(slot) + 0x12A8; }
    static std::uint64_t Name(std::uint32_t slot) { return Node(slot) - L.name_before; }

    Game() {
        Put(Main + L.root, Manager), Class(Manager, L.manager_class), Put(Manager + L.manager_list, List);
        Put(List, L.list_capacity), Put(List + 8, Entries);
        Fill();
    }
    void Fill() {
        for (std::size_t i = 0; i < 80; ++i) {
            const auto at = Entries + i * L.entry_size;
            const bool set = i < outside.size();
            Class(at, L.entry_class), Class(at + L.entry_state, set ? L.entry_set : L.entry_empty);
            Put<std::uint64_t>(at + L.entry_node, set ? Node(outside[i]) : 0);
        }
    }
    // At (x, y) in cells of the picture, facing (dx, dy) on it.
    void Move(std::uint32_t slot, float x, float y, float dx, float dy) {
        std::scoped_lock lock{mutex};
        MoveNow(slot, x, y, dx, dy);
    }
    void MoveNow(std::uint32_t slot, float x, float y, float dx, float dy) {
        const float wx = x * 2 - 119, wz = y * 2 - 79;
        const std::array<float, 12> rows{dy, 0, dx, wx, 0, 1, 0, 0, -dx, 0, dy, wz};
        for (std::size_t i = 0; i < rows.size(); ++i)
            Put(Matrix(slot) + L.matrix_rows + i * 4, rows[i]);
        Put(Place(slot) + L.place_xyz, wx), Put(Place(slot) + L.place_xyz + 4, 0.f), Put(Place(slot) + L.place_xyz + 8, wz);
    }
    void Out(std::uint32_t slot, const std::u16string& name, float x, float y) {
        std::scoped_lock lock{mutex};
        const auto node = Node(slot);
        for (std::uint64_t i = 0; i < 0x110; i += 8)
            Put<std::uint64_t>(node + i, 0), Put<std::uint64_t>(Matrix(slot) + i, 0);
        for (std::uint64_t i = 0; i < 0x60; i += 8)
            Put<std::uint64_t>(Place(slot) + i, 0);
        Class(node, L.node_class), Put(node + L.node_place, Place(slot)), Put(node + L.node_matrix, Matrix(slot));
        Put(Place(slot) + L.place_head, Place(slot) + L.place_class_at), Class(Place(slot) + L.place_class_at, L.place_class);
        Put(Place(slot) + L.place_number, slot);
        Class(Matrix(slot), L.matrix_class);
        Class(Name(slot), L.name_class), Put(Name(slot) + 8, Name(slot) + 0x14), Put<std::uint32_t>(Name(slot) + 16, 32);
        for (std::size_t i = 0; i < 34; ++i)
            Put<char16_t>(Name(slot) + 0x14 + i * 2, i < name.size() ? name[i] : u'\0');
        MoveNow(slot, x, y, 0, 1);
        outside.push_back(slot);
        Fill();
    }
    void In(std::uint32_t slot) {
        std::scoped_lock lock{mutex};
        std::erase(outside, slot);
        Fill();
    }
    bool Read(std::uint64_t at, void* out, std::size_t size) {
        std::scoped_lock lock{mutex};
        if (absent >= at && absent < at + size)
            return false;
        for (std::size_t i = 0; i < size; ++i) {
            const auto it = bytes.find(at + i);
            static_cast<std::uint8_t*>(out)[i] = it == bytes.end() ? std::uint8_t(0) : it->second;
        }
        return true;
    }
    live::Memory Memory() {
        return {Main, MainSize, Heap, HeapEnd, [this](std::uint64_t at, void* out, std::size_t size) { return Read(at, out, size); }};
    }
    // As the host of a module shows it.
    static inline Game* hosted = nullptr;
    void Host(FakeHost& host) {
        hosted = this;
        std::copy(L.build.begin(), L.build.end(), host.api.build_id);
        host.api.main_base = Main, host.api.main_size = MainSize;
        host.api.get_heap_begin = [](void*) { return Heap; };
        host.api.get_heap_end = [](void*) { return HeapEnd; };
        host.api.is_mapped = [](void*, std::uint64_t, std::uint64_t) -> EdenDsmodBool { return 1; };
        host.api.read_memory = [](void*, std::uint64_t at, void* out, std::size_t size) -> EdenDsmodBool { return hosted->Read(at, out, size); };
    }
};

std::vector<live::Who> People(std::uint32_t count) {
    std::vector<live::Who> out;
    for (std::uint32_t i = 0; i < count; ++i)
        out.push_back({i, u"N" + std::u16string(1, char16_t(u'A' + i % 26)) + std::u16string(1, char16_t(u'a' + i / 26))});
    return out;
}
int Count(const live::Reading& r, live::Where where) {
    return int(std::ranges::count(r.spots, where, &live::Spot::where));
}

void TestRead() {
    const auto who = People(6);
    const auto build = [&](Game& g) {
        for (const std::uint32_t slot : {0u, 3u, 4u, 5u})
            g.Out(slot, who[slot].name, 50.5f + float(slot), 40.25f);
        g.Move(3, 20, 30, 1, 0);
    };
    Game good;
    build(good);
    const auto r = live::Read(L, good.Memory(), who);
    CHECK(!r.why && r.outside == 4 && Count(r, live::Where::Outside) == 4 && Count(r, live::Where::Indoors) == 2);
    CHECK(r.spots[1].where == live::Where::Indoors && r.spots[2].where == live::Where::Indoors);
    CHECK(std::abs(r.spots[0].x - 50.5f) < 0.01f && std::abs(r.spots[0].y - 40.25f) < 0.01f && r.spots[0].dy > 0.99f);
    CHECK(std::abs(r.spots[3].x - 20) < 0.01f && r.spots[3].dx > 0.99f);
    CHECK(r.reads == 5 + 4 * 6 && r.bytes < 8192 && r.odd.empty());
    std::printf("live: %d reads, %zu bytes for four residents\n", r.reads, r.bytes);

    // Damaged at each step: nothing is believed that should not be, and the reason is said.
    struct Harm {
        const char* what;
        std::function<void(Game&)> harm;
        int outside, indoors; // what may still be said
    };
    const auto put = [](std::uint64_t at, auto v) { return [=](Game& g) { g.Put(at, v); }; };
    const auto N = Game::Node(3), P = Game::Place(3), X = Game::Matrix(3), T = Game::Name(3);
    const std::uint64_t wrong = Game::Main + 0x1234560;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const std::vector<Harm> harms{
        {"root null", put(Game::Main + L.root, std::uint64_t{0}), 0, 0},
        {"root out", put(Game::Main + L.root, Game::HeapEnd - 8), 0, 0},
        {"root odd", put(Game::Main + L.root, Game::Manager + 4), 0, 0},
        {"manager", put(Game::Manager, wrong), 0, 0},
        {"list out", put(Game::Manager + L.manager_list, std::uint64_t{0x1000}), 0, 0},
        {"capacity", put(Game::List, std::uint64_t{0x700}), 0, 0},
        {"entries out", put(Game::List + 8, Game::HeapEnd - 0x100), 0, 0},
        {"entry class", put(Game::Entries + L.entry_size, wrong), 0, 0},
        {"entry state", put(Game::Entries + L.entry_size + L.entry_state, wrong), 3, 0}, // the others stay
        {"twice", put(Game::Entries + L.entry_size + L.entry_node, Game::Node(0)), 0, 0},
        {"no end", [](Game& g) { for (std::size_t i = 4; i < 80; ++i) g.Class(Game::Entries + i * L.entry_size + L.entry_state, L.entry_set), g.Put(Game::Entries + i * L.entry_size + L.entry_node, Game::Node(std::uint32_t(i + 10))); }, 0, 0},
        {"node out", put(Game::Entries + L.entry_size + L.entry_node, std::uint64_t{8}), 3, 0},
        {"node class", put(N, wrong), 3, 0},
        {"place out", put(N + L.node_place, std::uint64_t{8}), 3, 0},
        {"name class", put(T, wrong), 3, 0},
        {"name address", put(T + 8, T), 3, 0},
        {"name capacity", put(T + 16, 16u), 3, 0},
        {"name empty", put(T + 0x14, u'\0'), 3, 0},
        {"name of another", put(T + 0x16, u'Z'), 3, 0},
        {"name longer", put(T + 0x1A, u'Z'), 3, 0},
        {"place head", put(P, P), 3, 2},
        {"place class", put(P + L.place_class_at, wrong), 3, 2},
        {"matrix out", put(N + L.node_matrix, std::uint64_t{8}), 3, 2},
        {"matrix class", put(X, wrong), 3, 2},
        {"not a number", put(X + L.matrix_rows + 12, nan), 3, 2},
        {"not a number either", put(P + L.place_xyz, nan), 3, 2},
        {"two places", put(P + L.place_xyz, 5.f), 3, 2},
        {"lying", put(X + L.matrix_rows + 20, 0.f), 3, 2},
        {"facing nowhere", put(X + L.matrix_rows + 8, 0.f), 3, 2},
        {"off the map", [](Game& g) { g.Move(3, 130, 30, 0, 1); }, 3, 2},
        {"under the map", [](Game& g) { g.Move(3, 20, -1, 0, 1); }, 3, 2},
    };
    for (const auto& h : harms) {
        Game g;
        build(g);
        h.harm(g);
        const auto bad = live::Read(L, g.Memory(), who);
        const bool right = bad.why && std::string_view{bad.why}.starts_with("TLC live: ") && Count(bad, live::Where::Outside) == h.outside &&
                           Count(bad, live::Where::Indoors) == h.indoors && bad.outside == h.outside && bad.spots[3].where == live::Where::Unknown;
        if (!right)
            std::printf("live: %s: %s, %d outside, %d indoors\n", h.what, bad.why ? bad.why : "no reason", Count(bad, live::Where::Outside),
                        Count(bad, live::Where::Indoors));
        CHECK(right);
    }
    // Each address on the way, absent.
    for (const auto at : {Game::Main + L.root, Game::Manager, Game::Manager + L.manager_list, Game::List, Game::Entries, N, P, P + L.place_number, X, T}) {
        Game g;
        build(g);
        g.absent = at;
        const auto bad = live::Read(L, g.Memory(), who);
        CHECK(bad.why && bad.spots[3].where == live::Where::Unknown);
    }
    CHECK(live::Read(L, {}, who).why);
    { // Two of them disagree: both are unknown, counted, and the others stay where they are.
        Game g;
        build(g);
        g.Put(P + L.place_xyz, 0.f), g.Put(Game::Place(0) + L.place_xyz, 0.f);
        const auto two = live::Read(L, g.Memory(), who);
        CHECK(two.apart == 2 && two.gap > 1 && two.outside == 2 && two.spots[4].where == live::Where::Outside && two.spots[1].where == live::Where::Indoors);
        CHECK(good.Memory().read && live::Read(L, good.Memory(), who).apart == 0);
    }
    // The game moved to a shop: another manager there, or the list without anyone. Nobody is said to be at home.
    Game shop;
    const auto none = live::Read(L, shop.Memory(), who);
    CHECK(none.why && Count(none, live::Where::Unknown) == 6);
    // Their name says who they are, whatever their number; the log says it, without a name.
    for (const std::uint32_t number : {0u, 1u, 70u, 0xFFFFFFFFu}) {
        Game g;
        build(g);
        g.Put(P + L.place_number, number);
        const auto named = live::Read(L, g.Memory(), who);
        CHECK(!named.why && named.outside == 4 && std::abs(named.spots[3].x - 20) < 0.01f && named.spots[1].where == live::Where::Indoors &&
              named.odd.find("place 3, 3 letters") != std::string::npos && named.odd.find(char(who[3].name[1])) == std::string::npos);
    }
    { // two with a name only one has: neither
        Game g;
        build(g);
        g.Put(T + 0x16, who[0].name[1]);
        const auto two = live::Read(L, g.Memory(), who);
        CHECK(two.why && two.outside == 2 && two.spots[0].where == live::Where::Unknown && two.spots[3].where == live::Where::Unknown);
    }
    // A resident who came after the save is nobody we show, and those who are missing may be at home or not; the next
    // save has them all.
    Game more;
    build(more);
    more.Out(6, u"New", 60, 40);
    const auto old = live::Read(L, more.Memory(), who);
    CHECK(old.why && old.outside == 4 && Count(old, live::Where::Unknown) == 2);
    auto next = who;
    next.push_back({6, u"New"});
    CHECK(live::Read(L, more.Memory(), next).outside == 5);
    // Two with one name are told apart by their number; seventy at once.
    Game twins;
    const std::vector<live::Who> same{{0, u"Aa"}, {1, u"Aa"}};
    twins.Out(1, u"Aa", 60, 40);
    CHECK(live::Read(L, twins.Memory(), same).spots[1].where == live::Where::Outside);
    CHECK(live::Read(L, twins.Memory(), same).spots[0].where == live::Where::Indoors);
    Game full;
    const auto many = People(70);
    for (const auto& w : many)
        full.Out(w.slot, w.name, 20 + float(w.slot), 40);
    const auto all = live::Read(L, full.Memory(), many);
    CHECK(!all.why && all.outside == 70 && std::abs(all.spots[69].x - 89) < 0.01f);

    std::array<std::uint8_t, 32> id{0xB3, 0x9F, 0xEF, 0x37, 0x3F, 0xB1, 0x21, 0x54, 1};
    CHECK(live::LayoutOf(id) == &L);
    id[7] = 0x55;
    CHECK(!live::LayoutOf(id) && !live::LayoutOf({}));
    CHECK(live::Utf16("A\xC3\xA9\xE3\x81\x82\xF0\x9F\x98\x80") == u"A\u00E9\u3042\U0001F600" && live::Utf16("\xC3").empty() && live::Utf16("A\xFF").empty());
}

#include "test_live_data.inc"

void TestTrack() {
    const std::vector<live::Who> who{{4, u"A"}, {9, u"B"}};
    const auto say = [&](live::Track& t, std::int64_t at, std::optional<std::pair<float, float>> a, live::Where other = live::Where::Indoors, float dx = 1,
                         float dy = 0) {
        live::Reading r;
        r.spots = {a ? live::Spot{live::Where::Outside, a->first, a->second, dx, dy} : live::Spot{live::Where::Indoors}, live::Spot{other}};
        t.Take(who, r, at);
    };
    std::vector<tlc::Stroller> now;
    const auto back = [](std::uint32_t) { return false; };
    // At the game's walk, 0.75 cell a second, read 15 times a second: even steps on the screen, 150 ms late, facing right.
    live::Track t;
    for (std::int64_t at = 0; at <= 4000; at += 66)
        say(t, at, std::pair{10 + 0.00075f * float(at), 20.f});
    float last = -1;
    std::set<int> steps;
    live::Track u;
    for (std::int64_t at = 0; at <= 4000; at += 16) {
        if (at % 66 < 16)
            say(u, at, std::pair{10 + 0.00075f * float(at), 20.f});
        u.Now(at, {}, back, now);
        CHECK(now.size() == 1);
        if (at > 300 && now.size() == 1) {
            CHECK(std::abs(now[0].x - (10 + 0.00075f * float(at - 150))) < 0.02f && now[0].y == 20 && now[0].facing == tlc::Facing::Right && now[0].step >= 0);
            CHECK(last < 0 || (now[0].x > last - 1e-4f && now[0].x - last < 0.03f));
            steps.insert(now[0].step);
            last = now[0].x;
        }
    }
    CHECK(steps.size() == std::size_t(tlc::FigureSheet::Steps));
    // Standing still: no step, though the readings go on.
    for (std::int64_t at = 4066; at < 5000; at += 66)
        say(u, at, std::pair{13.f, 20.f});
    u.Now(5000, {}, back, now);
    CHECK(now.size() == 1 && now[0].step == -1 && now[0].x == 13);
    // A jump is not a slide: there, then here.
    say(u, 5010, std::pair{40.f, 50.f});
    for (std::int64_t at = 5010; at < 5300; at += 10) {
        u.Now(at, {}, back, now);
        CHECK(now.size() == 1 && ((now[0].x == 13 && now[0].y == 20) || (now[0].x == 40 && now[0].y == 50)) && now[0].step == -1);
    }
    CHECK(now[0].x == 40);
    // One reading without them may be a list half made; two, and they are in. Then out again, where the game says, not from the old place.
    say(u, 5310, std::nullopt);
    CHECK(u.Outside(5310) == std::vector<std::uint32_t>{4});
    say(u, 5376, std::nullopt);
    CHECK(u.Outside(5376).empty());
    say(u, 5442, std::pair{42.f, 50.f});
    u.Now(5442, {}, back, now);
    CHECK(now.size() == 1 && now[0].x == 42);
    // Not known: still for two seconds, then nobody.
    live::Reading lost;
    lost.spots.resize(2);
    for (std::int64_t at = 5500; at < 7400; at += 66) {
        u.Take(who, lost, at);
        u.Now(at, {}, back, now);
        CHECK(now.size() == 1 && now[0].x == 42 && now[0].step == -1);
    }
    CHECK(u.Outside(7442).size() == 1 && u.Outside(7443).empty());
    u.Now(7443, {}, back, now);
    CHECK(now.empty());
    // Walking, and readable one time in three, as on the console: always there, never standing still, and the other one,
    // always readable, is drawn as if nothing had happened. On time again after that.
    {
        live::Track holes, whole;
        std::vector<tlc::Stroller> alone;
        float before = -1;
        for (std::int64_t at = 0, n = 0; at <= 9000; at += 11) {
            if (at % 66 == 0) {
                live::Reading r;
                const live::Spot walk{live::Where::Outside, 10 + 0.00075f * float(at), 20, 1, 0}, other{live::Where::Outside, 10 + 0.00075f * float(at), 40, 1, 0};
                r.spots = {at < 5000 && n++ % 3 ? live::Spot{} : walk, other};
                holes.Take(who, r, at);
                r.spots[0] = walk;
                whole.Take(who, r, at);
            }
            holes.Now(at, {}, back, now), whole.Now(at, {}, back, alone);
            CHECK(now.size() == 2 && alone.size() == 2 && holes.Outside(at).size() == 2);
            if (now.size() != 2 || alone.size() != 2)
                break;
            CHECK(now[1].x == alone[1].x && now[1].step == alone[1].step);
            if (at > 2000) {
                CHECK(now[0].step >= 0 && now[0].x > before && now[0].x - before < 0.02f);
                CHECK(std::abs(now[0].x - (10 + 0.00075f * float(at - (at > 8000 ? 150 : 250)))) < (at > 8000 ? 0.02f : 0.1f));
            }
            before = now[0].x;
        }
    }
    // Someone who is no more in the save goes.
    say(u, 8000, std::pair{1.f, 1.f});
    u.Take({}, {}, 8010);
    CHECK(u.Outside(8010).empty());
    // Up with no picture of the back: a side.
    live::Track up;
    for (std::int64_t at = 0; at < 1000; at += 66)
        say(up, at, std::pair{10.f, 20 - 0.00075f * float(at)}, live::Where::Indoors, -0.1f, -0.99f);
    up.Now(900, {}, back, now);
    CHECK(now[0].facing == tlc::Facing::Left);
    up.Now(910, {}, [](std::uint32_t) { return true; }, now);
    CHECK(now[0].facing == tlc::Facing::Up);
}

void Run() {
    TestRead();
    TestTrack();
    TestData();
    TestWorld();
    TestDataModule();
}

} // namespace live_test
