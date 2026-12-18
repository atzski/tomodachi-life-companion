// SPDX-License-Identifier: GPL-3.0-or-later
// [WAVE] The wave that changes the page (src/page_wave.*): its course without a clock; a context that waits for
// it; then, with the player's game, its pictures and whole changes of page through the module.

namespace wave_test {

namespace nav = tlc::nav;
namespace wv = tlc::wave;

constexpr std::int64_t FrameUs(std::int64_t f) {
    return f * 1'000'000 / 60;
}

void TestCourse() {
    for (const int pace : {1, 2})
        for (const int screen : {1, 2}) { // 60 and 30 pictures a second
            wv::PageWave w;
            std::int64_t f = 100;
            CHECK(!w.Active() && w.At() == 0 && !w.Covers());
            w.Close(FrameUs(f), pace);
            CHECK(w.At() == 1);
            int n = 0, last = 1;
            while (!w.Covers() && n < 30) {
                w.Step(FrameUs(f += screen)), w.Close(FrameUs(f), pace), ++n;
                CHECK(w.At() > last && w.At() <= wv::End);
                last = w.At();
            }
            CHECK(n == (wv::Shut - 1 + pace * screen - 1) / (pace * screen));
            for (int i = 0; i < 100; ++i) // for as long as it must, flat
                w.Step(FrameUs(f += screen)), w.Close(FrameUs(f), pace);
            CHECK(w.Flat() && w.Covers() && w.At() == wv::End);
            w.Open();
            CHECK(w.Opening() && !w.Covers() && w.At() == wv::End + wv::OpenFrom);
            for (n = 0, last = w.At(); w.Active() && n < 30; ++n) {
                w.Step(FrameUs(f += screen));
                CHECK(!w.Active() || w.At() > last);
                last = w.At();
            }
            CHECK(n <= 11 && w.At() == 0);
        }
    wv::PageWave w; // taken back before it is shut: it leaves the way it came
    w.Close(0, 1);
    for (int f = 1; f <= 8; ++f)
        w.Step(FrameUs(f));
    CHECK(w.At() == 9);
    w.Open(), w.Step(FrameUs(9));
    CHECK(w.At() == 8 && !w.Opening());
    w.Close(FrameUs(9), 1), w.Step(FrameUs(10)); // wanted again
    CHECK(w.At() == 9);
    w.Open();
    for (int f = 11; f < 30; ++f)
        w.Step(FrameUs(f));
    CHECK(!w.Active());
    // Wanted again while it opens: back to shut, never a jump over more than a frame where the page shows.
    w.Close(0, 1), w.Step(FrameUs(14)), w.Open();
    int f = 14;
    while (w.At() < wv::End + wv::LastShut + 4)
        w.Step(FrameUs(++f));
    int last = w.At();
    w.Close(FrameUs(f), 1);
    while (!w.Covers()) {
        w.Step(FrameUs(++f)), w.Close(FrameUs(f), 1);
        CHECK(w.Covers() || w.At() == last - 1);
        last = w.At();
    }
    CHECK(f < 14 + 20);
    w.Open(), w.Close(FrameUs(f), 1); // still shut: it stays so
    CHECK(w.Covers());
    // The second screen hidden in the middle: what moved has ended, shut or gone.
    wv::PageWave a;
    a.Close(0, 1), a.Step(FrameUs(3)), a.Step(FrameUs(600));
    CHECK(a.Covers());
    a.Open(), a.Step(FrameUs(602)), a.Step(FrameUs(1200));
    CHECK(!a.Active());
    // The opacities begin and end at nothing, full while it is shut.
    CHECK(wv::AlphaOf(0) == 0 && wv::AlphaOf(wv::Steps - 1) == 0 && wv::BlackOf(0) == 0 && wv::BlackOf(wv::Steps - 1) == 0);
    for (int s = wv::Shut; s <= wv::End + wv::LastShut; ++s)
        CHECK(wv::AlphaOf(s) == 255 && wv::BlackOf(s) > 90 && wv::BlackOf(s) <= wv::BlackMost);
    CHECK(wv::TintOf(wv::Style::News, 255) == int(wv::Looks.size()) * wv::Fades - 1 && wv::TintOf(wv::Style::Food, 0) == 0);
}

// A context's page waits for the wave, and is not asked for if it is not wanted any more.
void TestCovered() {
    nav::ContextNav n;
    std::int64_t now = 10'000'000;
    const auto step = [&](tlc::Screen s, int shown, bool covered) {
        return n.Step(now += 16'667, nav::ClaimOf(s, std::uint64_t(now)), shown, false, false, covered);
    };
    CHECK(step(tlc::Screen::ShopFood, 0, false) == 0 && n.Wanted() == nav::Shop && !n.Asking());
    CHECK(step(tlc::Screen::ShopFood, 0, false) == 0 && n.Wanted() == nav::Shop);
    CHECK(step(tlc::Screen::ShopFood, 0, true) == nav::Shop && n.Asking());
    CHECK(step(tlc::Screen::ShopFood, nav::Shop, true) == nav::Shop && n.Turned() && !n.Wanted());
    for (int i = 0; i < 60; ++i)
        step(tlc::Screen::Island, nav::Shop, false);
    CHECK(n.Wanted() == nav::Island && n.Page() == nav::Shop);
    n.Touched(now); // a hand: nothing is wanted
    CHECK(step(tlc::Screen::Island, nav::Shop, true) == nav::Shop && !n.Wanted());
}

// The game's masks: where the curtains are at each frame, as the tables of PageWave say.
void TestPictures(const std::filesystem::path& romfs) {
    const tlc::RomReader read = [&](const std::string& p) -> std::optional<tlc::ByteVector> {
        const auto d = Slurp(romfs / p);
        return d.empty() ? std::nullopt : std::optional{tlc::ByteVector(d.begin(), d.end())};
    };
    wv::Art art;
    CHECK(!art.Load([](const std::string&) { return std::nullopt; }) && !art.Where() && !art.Edge(0));
    CHECK(art.Load(read) && art.Where());
    const auto& places = *art.Where();
    std::size_t bytes = 0;
    for (std::size_t i = 0; i < places.edges; ++i) {
        const auto pic = art.Edge(i);
        CHECK(pic && pic->width == std::uint32_t(wv::Width / 2));
        bytes += pic ? pic->rgba.size() : 0;
        for (std::uint32_t x = 0; pic && x < pic->width; ++x) { // whole at the curtain's side, nothing at the other
            const int first = pic->rgba[x * 4 + 3], last = pic->rgba[((pic->height - 1) * std::size_t(pic->width) + x) * 4 + 3];
            CHECK(std::min(first, last) <= 64 && std::max(first, last) >= 250);
        }
    }
    std::printf("wave: %zu edges, %.1f MiB, the dark layer shows %d px at most\n", places.edges, double(bytes) / 1048576, places.band);
    CHECK(places.edges > 30 && places.edges <= wv::MostEdges && bytes < 10 * 1024 * 1024);
    CHECK(places.band + wv::Tall[0] <= 400 + 288); // WAVE_BAND of tools/build.py: the light layer covers the rest
    for (int s = 1; s < wv::Steps; ++s) {
        const auto& p = places.at[std::size_t(s)];
        CHECK(p.shut == (s >= wv::Shut && s <= wv::End + wv::LastShut));
        CHECK(p.size >= 0 || p.shut || s == wv::Steps - 1);
        CHECK(p.size >= 0 || p.front[wv::Bottom] <= p.front[wv::Top] || s == wv::Steps - 1); // nothing between them
    }
    for (std::size_t i = 0; i < wv::Prints; ++i)
        CHECK(wv::Art::Print(read, i));
    CHECK(!wv::Art::Print(read, wv::Prints) && !art.Edge(places.edges));
}

// Whole changes of page, on the real save: "nav.tab" moves only behind shut curtains, the new page is uncovered with
// its pictures, what is wanted meanwhile is done, and nothing stays shut.
void TestModule(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
    using namespace std::chrono_literals;
    const auto own = std::filesystem::temp_directory_path() / "tlc_wave";
    std::error_code error;
    std::filesystem::remove_all(own, error);
    std::filesystem::create_directories(own / "portraits");
    SetPortraitFolder(own / "portraits");
    context_test::ModuleRun m;
    m.frame = context_test::Hud();
    m.host.UseRomfs(romfs);
    m.host.Put({{"Player.sav", Slurp(dir / "Player.sav")}, {"Mii.sav", Slurp(dir / "Mii.sav")}, {"Map.sav", Slurp(dir / "Map.sav")}});
    eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH)->configure(m.inst, &m.host.save);
    EdenDsmodHostExtensions base{};
    base.struct_size = sizeof base;
    base.decode_astc = &EdenAstc;
    m.ext->configure(m.inst, &base);
    tour_test::Pictures pictures;
    bool ready = false;
    int uncovered = 0, holes = 0, turns = 0, shut = 0, longest = 0;
    const auto on = [&] { return m.host.ints["wave.a"] || m.host.ints["wave.b"]; };
    const auto covered = [&] { return m.host.ints["wave.shut_a"] || m.host.ints["wave.shut_b"]; };
    const auto tick = [&] {
        const int was = m.binds.page;
        const bool hidden = covered();
        m.Tick();
        turns += m.binds.page != was;
        uncovered += ready && m.binds.page != was && (!hidden || !covered());
        // Nothing fades under it, but a page with its own files that a slow PC has not finished at its limit.
        CHECK(!(m.host.ints["wave.a"] && m.host.ints["wave.b"]) && (!on() || m.host.ints["ui.fx"] == 255 || m.binds.page >= nav::TabCount));
        CHECK(!m.host.ints["wave.a"] || m.binds.page < nav::TabCount || !ready); // the set under a bar of tabs
        shut = covered() ? shut + 1 : 0;
        longest = std::max(longest, shut);
        if (m.binds.page != was)
            return;
        const auto names = ShownPictures(m.host);
        pictures.Ask(names);
        if (on()) // its own pictures were there before it
            holes += int(std::ranges::count_if(names, [&](const auto& k) { return k.find(":swell:") != k.npos && k.find("print") == k.npos && !pictures.Has(k); }));
        for (int i = 0; i < 3; ++i)
            pictures.Work(*m.ext, m.inst, m.host);
        std::this_thread::sleep_for(8ms);
    };
    const auto run = [&](int ticks) {
        for (int i = 0; i < ticks; ++i)
            tick();
    };
    const auto until = [&](auto&& what, int seconds = 10) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        while (!what() && std::chrono::steady_clock::now() < end)
            tick();
        return what();
    };
    tick();
    CHECK(m.ext->on_action(m.inst, "logo_skip", 0));
    CHECK(until([&] { return m.binds.page == nav::Island && m.host.ints["wave.ahead"] > 1 && pictures.queue.empty(); }, 120));
    run(60);
    ready = true;
    // Each tab, then the sheet of the first one again.
    const auto change = [&](const char* action, int argument, int to) {
        turns = longest = 0;
        CHECK(m.ext->on_action(m.inst, action, argument));
        tick();
        CHECK(on());
        CHECK(until([&] { return m.binds.page == to && !on(); }));
        CHECK(turns == 1 && longest <= 130); // the bound of a page with its own files, and a slow PC
        run(5);
        CHECK(!on() && m.host.ints["nav.tab"] == to);
    };
    for (const int to : {1, 2, 3, 0})
        change("tab", to, to);
    change("open_build", 0, nav::Build);
    change("page_home", 0, nav::Island);
    // Turned back at once: it goes back, no page turns.
    turns = 0;
    CHECK(m.ext->on_action(m.inst, "tab", 2));
    run(2);
    CHECK(m.ext->on_action(m.inst, "tab", 0));
    CHECK(until([&] { return !on(); }) && turns == 0 && m.binds.page == 0 && m.host.ints["nav.tab"] == 0);
    // Another one before it is shut, then one while it opens: the last asked for is shown.
    CHECK(m.ext->on_action(m.inst, "tab", 2));
    run(2);
    CHECK(m.ext->on_action(m.inst, "tab", 3) && until([&] { return m.binds.page == 3; }) && until([&] { return !covered(); }));
    CHECK(turns == 1 && on() && m.ext->on_action(m.inst, "tab", 1));
    CHECK(until([&] { return m.binds.page == 1 && !on(); }) && turns == 2);
    // The game opens a shop, and leaves it.
    run(100);
    turns = 0;
    m.frame = context_test::Shop(context_test::Papers[0]);
    CHECK(until([&] { return m.binds.page == nav::Shop && !on(); }, 20));
    m.frame = context_test::Hud();
    CHECK(until([&] { return m.binds.page == 1 && !on(); }, 20) && turns == 2);
    // [DOOR] The same through the game's own curtain: ours is shut behind it, and opens on the shop, then on the island.
    const Bytes splash = [] {
        context_test::Image i;
        i.Print(0xFFA800, 0xFFB122);
        return std::move(i.rgba);
    }();
    const auto clock = [] { return std::chrono::steady_clock::now(); };
    const auto ms = [&](auto since) { return int(std::chrono::duration_cast<std::chrono::milliseconds>(clock() - since).count()); };
    const auto through = [&](const Bytes& to, int page, int curtain, const char* what) {
        run(40);
        turns = 0;
        auto at = clock();
        m.frame = splash;
        CHECK(until([&] { return on(); }, 3));
        const int starts = ms(at);
        while (ms(at) < curtain)
            CHECK((tick(), starts < 0 || on()));
        const int closed = covered();
        at = clock();
        m.frame = to;
        CHECK(until([&] { return !covered(); }, 4) && closed && m.binds.page == page && turns == 1);
        const int opens = ms(at);
        CHECK(until([&] { return !on(); }, 3) && m.host.ints["nav.tab"] == page);
        CHECK(starts < 700 * Slow && opens < (page == nav::Shop ? 2300 : 900) * Slow); // a shop: its pictures too, on a slow PC
        std::printf("door: %s, shuts %d ms after the game, opens %d ms after it\n", what, starts, opens);
    };
    through(context_test::Shop(context_test::Papers[0]), nav::Shop, 1200, "in");
    CHECK(m.host.ints["shop.live"] == 1);
    through(context_test::Hud(), 1, 1200, "out");
    // Alone: it gives way by itself.
    run(40);
    turns = 0;
    m.frame = splash;
    CHECK(until([&] { return m.binds.page == nav::Shop; }, 3));
    CHECK(m.host.ints["shop.live"] == 0 || covered());
    m.frame = Bytes(tlc::FrameBytes);
    const bool left = until([&] { return m.binds.page == 1 && !on(); }, 60); // 3 s of the game: far more here under AddressSanitizer
    if (!left || turns != 2)
        std::printf("door: left %d, page %d, wave %d, %d turns\n", int(left), int(m.binds.page), int(on()), int(turns));
    CHECK(left && turns == 2);
    m.frame = context_test::Hud();
    for (std::size_t i = 2; i < m.host.copies.size(); ++i)
        CHECK(m.host.copies[i] - m.host.copies[i - 2] >= 1000ms);
    // A finger holds the page: it is uncovered again, and the other comes when the finger lifts.
    run(100);
    m.binds.finger = true;
    CHECK(m.ext->on_action(m.inst, "tab", 2) && until([&] { return bool(covered()); }));
    CHECK(until([&] { return !on(); }, 3) && m.binds.page == 1);
    ready = false; // that turn is the host's alone
    m.binds.finger = false;
    CHECK(until([&] { return m.binds.page == 2; }, 2));
    ready = true;
    run(60);
    // The second screen hidden in the middle of a change.
    CHECK(m.ext->on_action(m.inst, "tab", 0));
    run(2);
    std::this_thread::sleep_for(400ms);
    CHECK(until([&] { return m.binds.page == 0 && !on(); }));
    CHECK(uncovered == 0 && holes == 0);
    std::printf("wave: %d turns uncovered, %d pictures missing\n", uncovered, holes);
}

// In and out of a place: what the game's picture said on the Thor (S/try1 to try3), in ms after its first splash, and
// when ours must shut and open.
void TestDoorway() {
    using S = tlc::Screen;
    using tlc::Seen, tlc::Splash;
    constexpr int Tick = 17;
    struct Reading {
        int at;
        Seen seen;
    };
    struct Out {
        int wanted = -1, back = -1, page = 0; // the first time another page is wanted; the last time the first one is again
        int shut_until = 0;
    };
    const auto run = [](std::vector<Reading> script, bool locked = false, int start = nav::Island) {
        nav::Doorway door;
        nav::ContextNav to;
        to.Start(start);
        std::optional<nav::Claim> claim;
        Out out;
        std::uint64_t n = 0;
        std::size_t i = 0;
        int shown = start;
        for (int ms = -3000; ms < 9000; ms += Tick) {
            const nav::Us now = (ms + 5000) * nav::Ms;
            while (i < script.size() && script[i].at <= ms) {
                const auto& seen = script[i++].seen;
                claim = door.Read(now, seen, nav::ClaimOf(seen.screen, ++n), nav::ClaimOf(nav::Doorway::ShopOf(seen.splash), n));
            }
            if (door.Late(now))
                claim = nav::Doorway::Out(n);
            const int was = to.Page();
            shown = to.Step(now, claim, shown, locked);
            if (to.Page() != was)
                (to.Page() == start ? out.back : out.wanted) = ms;
            if (door.Shut())
                out.shut_until = ms + Tick;
        }
        out.page = to.Page();
        return out;
    };
    const auto splash = [](Splash s) { return Seen{S::Splash, s}; };
    const Seen food = splash(Splash::Food), clothes = splash(Splash::Clothes), rooms = splash(Splash::Interior), island{S::Island}, none{};
    // Entered: wanted at the splash itself, and shut until the shop is read. Before: 1.0 to 1.7 s later.
    auto r = run({{-3000, island}, {0, food}, {600, food}, {1199, {S::ShopFood}}});
    CHECK(r.page == nav::Shop && r.wanted >= 0 && r.wanted <= 3 * Tick && r.shut_until >= 1199 && r.shut_until <= 1199 + 2 * Tick);
    r = run({{-3000, island}, {0, splash(Splash::Building)}, {1233, {S::ShopBuilding}}});
    CHECK(r.page == nav::Build && r.wanted <= 3 * Tick);
    // In, 7.3 s there, out: at the splash of the way out. Before: 1.2 to 1.8 s later.
    r = run({{-3000, island}, {0, clothes}, {1233, {S::ShopClothes}}, {7333, clothes}, {7966, none}, {8565, island}});
    CHECK(r.page == nav::Island && r.wanted <= 3 * Tick && r.back >= 7333 && r.back <= 7333 + 3 * Tick && r.shut_until >= 8565);
    // Out as soon as in, then into another one 1.1 s later.
    r = run({{-3000, island}, {0, clothes}, {600, {S::ShopClothes}}, {1200, clothes}, {1800, island}, {2300, rooms}, {2934, {S::ShopInterior}}});
    CHECK(r.page == nav::Shop && r.back >= 1200 && r.back <= 1200 + 3 * Tick && r.wanted >= 2300 && r.wanted <= 2300 + 3 * Tick);
    // So soon that the shop was never read: the same splash twice is still the way in, and the island ends it at once.
    r = run({{-3000, island}, {0, clothes}, {600, clothes}, {1200, island}});
    CHECK(r.page == nav::Island && r.back >= 1200 && r.back <= 1200 + 3 * Tick);
    // A splash alone, and nothing after it: back after Doorway::Most, once.
    r = run({{-3000, island}, {0, food}, {600, none}});
    CHECK(r.page == nav::Island && r.back >= 3000 && r.back <= 3000 + 4 * Tick && r.shut_until <= 3000 + 2 * Tick);
    r = run({{-3000, island}, {0, food}, {600, food}, {3500, food}, {4100, food}});
    CHECK(r.page == nav::Island && r.wanted <= 3 * Tick);
    // Places without a page of ours, and the lock: nothing.
    for (const auto s : {Splash::Goods, Splash::Treasure, Splash::PhotoStudio, Splash::Workshop})
        CHECK(run({{-3000, island}, {0, splash(s)}, {1200, none}, {2000, island}}).wanted < 0);
    r = run({{-3000, island}, {0, food}, {1199, {S::ShopFood}}, {3000, food}, {4200, island}}, true);
    CHECK(r.wanted < 0 && r.page == nav::Island);
    // Behind the shop's own questions and gifts it is still the way out; an island read inside is not an end at once.
    r = run({{-3000, island}, {0, food}, {600, {S::ShopFood}}, {1200, none}, {1800, {S::ShopPaper}}, {3000, food}, {3600, island}});
    CHECK(r.back >= 3000 && r.back <= 3000 + 3 * Tick);
}

} // namespace wave_test

void TestWave(const char* save_dir, const char* romfs) {
    wave_test::TestCourse();
    wave_test::TestCovered();
    wave_test::TestDoorway();
    if (romfs)
        wave_test::TestPictures(romfs);
    if (save_dir && romfs)
        wave_test::TestModule(save_dir, romfs);
}
