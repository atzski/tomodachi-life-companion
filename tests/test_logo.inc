// SPDX-License-Identifier: GPL-3.0-or-later
// The page "logo" (src/logo_page.*), through tests/page_test.inc. [LOGO] owns this file.

#include "test_strict.inc"

namespace logo_test {

namespace lo = tlc::logo;
using page_test::Tick;

constexpr std::int64_t Frame = 16'667;

// The widgets of the manifest are where the code thinks the pictures rest, and bound to their motion.
void TestWidgets() {
    std::size_t seen = 0;
    for (const auto& w : motion_test::Layout) {
        if (w.page != "logo" || !w.src.starts_with("module:tlc:logo:"))
            continue;
        const auto piece = std::size_t(std::stoi(w.src.substr(16)));
        CHECK(piece == seen++ && piece < lo::Pieces); // drawn in their order
        const auto r = lo::RestOf(piece);
        CHECK(w.x == r.x && w.y == r.y && w.w == r.w && w.h == r.h);
        const auto name = piece == lo::Balloon ? std::string{"balloon"}
                          : piece == lo::Wordmark  ? std::string{"word"}
                          : piece == lo::Sign  ? std::string{"sign"}
                                               : "l" + std::to_string((piece - lo::Sides) % lo::Letters);
        CHECK(w.x_bind == "logo." + name + "_x" && w.y_bind == "logo." + name + "_y" && w.scale_bind == "logo." + name + "_s");
        CHECK(w.tint_bind == "logo." + name + "_fx");
    }
    CHECK(seen == lo::Pieces);
}

// Everything comes in once, in order, stays on the canvas and ends where it rests.
void TestPoses() {
    for (std::size_t p = 0; p < lo::Pieces; ++p) {
        const auto r = lo::RestOf(p);
        CHECK(lo::PoseOf(p, 0).alpha == 0);
        int alpha = 0;
        for (int f = 0; f <= lo::Settled + 2 * lo::Every; ++f) {
            const auto at = lo::PoseOf(p, f);
            CHECK(at.alpha >= alpha);
            alpha = at.alpha;
            if (p != lo::Balloon && alpha > 0) { // whole on the canvas
                const double cx = r.x + at.x + r.w / 2., cy = r.y + at.y + r.h / 2., k = at.scale / 2000.;
                CHECK(cx - r.w * k >= 0 && cx + r.w * k <= 1240 && cy - r.h * k >= 0 && cy + r.h * k <= 1080);
            }
        }
        const auto end = lo::PoseOf(p, lo::Settled);
        CHECK(end.x == 0 && end.y == 0 && end.scale == 1000 && end.alpha == 255 && end.turn == 0);
        if (p >= lo::Sides && p < lo::Wordmark) { // a letter and its side move as one
            const auto a = lo::PoseOf(p, 30), b = lo::PoseOf(lo::Sides + (p - lo::Sides) % lo::Letters, 30);
            CHECK(a.x == b.x && a.y == b.y && a.scale == b.scale && a.alpha == b.alpha);
        }
    }
    // [DEBUT] The wait: it comes back to rest, and moves nothing without saying so.
    for (std::size_t p = 0; p < lo::Pieces; ++p)
        for (int f = lo::Settled; f < lo::Settled + 3 * lo::Every; ++f) {
            const auto at = lo::PoseOf(p, f), was = lo::PoseOf(p, f - 1);
            CHECK(lo::StirAt(f) >= 0 || f == lo::Settled || (at.y == was.y && at.scale == was.scale) || lo::StirAt(f - 1) >= 0);
            CHECK(lo::StirAt(f) >= 0 || (at.x == 0 && at.y == 0 && at.scale == 1000));
        }
    CHECK(lo::PoseOf(lo::Faces, lo::Settled + lo::Every - lo::Stir + 12).scale == 1200);
    // The game's keys (Common_Title_00_RegularIn): the first letter at its 12th and 36th frames.
    CHECK(lo::PoseOf(lo::Faces, 26).scale == 1200 && lo::PoseOf(lo::Faces, 26).x == -25 && lo::PoseOf(lo::Faces, 50).scale == 1000);
}

// Ticks until the page is done, `limit` at most; returns how many it took.
int Run(tlc::LogoPage& page, Tick& tick, int limit = 1000) {
    for (int n = 1; n <= limit; ++n) {
        page.Publish(tick);
        if (page.Done(tick))
            return n;
        tick.Next(Frame);
    }
    return limit + 1;
}

void TestPage() {
    { // The whole of it: never shorter than Shortest and its way out, at 60 Hz, then nothing more.
        tlc::LogoPage page;
        page.Lit(true);
        Tick tick; tick.context.seen.screen = tlc::Screen::Island;
        page.Loaded(true);
        std::int64_t before = 0;
        int frames = 0;
        for (; frames < 400; ++frames, tick.Next(Frame)) {
            page.Publish(tick);
            CHECK(tick.ints["logo.more"] == 1 && tick.ints["logo.next"] == 1);
            if (page.Done(tick))
                break;
            const auto now = tick.ints["logo.l0_fx"];
            CHECK(frames < lo::Shortest ? now >= before : now <= before);
            CHECK(tick.moving == (frames <= lo::Settled || frames >= lo::Shortest));
            before = now;
        }
        CHECK(frames == lo::Shortest + 10);
        CHECK(tick.ints["logo.l0_fx"] == 0 && tick.ints["logo.word_fx"] == 0 && tick.ints["logo.balloon_fx"] == 0);
        // The host turns no page under a finger: until it does, the logo stays unseen.
        for (int i = 0; i < 100; ++i) {
            tick.Next(Frame);
            page.Publish(tick);
            CHECK(page.Done(tick) && !tick.moving && tick.ints.at("logo.l0_fx") == 0 && tick.ints.at("logo.balloon_fx") == 0);
        }
        CHECK(!page.Act(tick, "logo_skip", 0));
        tick.Next(Frame);
        tick.shown = false;
        page.Publish(tick);
        CHECK(tick.ints.empty() && page.Done(tick));
    }
    { // It hides the loading, but no longer than Longest.
        tlc::LogoPage page;
        page.Lit(true);
        Tick tick; tick.context.seen.screen = tlc::Screen::Island;
        const int n = Run(page, tick);
        CHECK(std::abs(n - int(lo::Longest * 60 / 1'000'000) - 11) <= 1);
        tlc::LogoPage loaded;
        loaded.Lit(true);
        Tick t; t.context.seen.screen = tlc::Screen::Island;
        CHECK(Run(loaded, t, 200) == 201);
        loaded.Loaded(true);
        CHECK(Run(loaded, t) == 11);
    }
    { // Without its pictures: plain yellow, the others are let through, then it gives up.
        tlc::LogoPage page;
        page.Lit(true);
        Tick tick; tick.context.seen.screen = tlc::Screen::Island;
        tick.here = tick.art = false;
        int through = 0, n = 0;
        for (; n < 400 && !page.Done(tick); ++n, tick.Next(Frame)) {
            page.Publish(tick);
            CHECK(tick.ints["logo.more"] == 0 && tick.ints["logo.balloon_fx"] == 0 && !tick.moving);
            through += tick.ints["logo.next"] == 0;
        }
        CHECK(std::abs(through - 90) <= 1 && std::abs(n - 181) <= 1);
    }
    { // Nothing of the game is seen yet, so nothing of the host's second screen: the logo waits, the rest gets ready.
        tlc::LogoPage page;
        Tick tick; tick.context.seen.screen = tlc::Screen::Island;
        page.Loaded(true);
        for (int i = 0; i < 600; ++i, tick.Next(Frame)) {
            page.Publish(tick);
            CHECK(page.Dark() && !page.Done(tick) && page.Frame() == -1 && tick.ints["logo.balloon_fx"] == 0);
            CHECK(tick.ints["logo.more"] == 1 && tick.ints["logo.next"] == 1);
        }
        page.Lit(true), page.Lit(false); // lit once is lit
        CHECK(!page.Dark() && Run(page, tick) == lo::Shortest + 11);
        // Seen without its pictures: it gives up as long after that as ever.
        tlc::LogoPage bare;
        Tick t; t.context.seen.screen = tlc::Screen::Island;
        t.here = t.art = false;
        for (int i = 0; i < 600; ++i, t.Next(Frame))
            bare.Publish(t), CHECK(!bare.Done(t) && t.ints["logo.more"] == 0 && t.ints["logo.next"] == (i >= 90));
        bare.Lit(true);
        CHECK(std::abs(Run(bare, t) - 181) <= 1);
        // No sign ever: it plays all the same in the end. A tap: the screen is there.
        tlc::LogoPage never, tapped;
        Tick u, v; u.context.seen.screen = tlc::Screen::Island; v.context.seen.screen = tlc::Screen::Island;
        never.Loaded(true);
        CHECK(std::abs(Run(never, u, 4000) - int(lo::DarkMost * 60 / 1'000'000) - lo::Shortest - 11) <= 1);
        v.here = false;
        tapped.Publish(v), v.Next(Frame);
        CHECK(tapped.Act(v, "logo_skip", 0) && Run(tapped, v) == 1);
    }
    { // A tap: at once before the logo, through the way out after.
        tlc::LogoPage page;
        page.Lit(true);
        Tick tick; tick.context.seen.screen = tlc::Screen::Island;
        tick.here = false;
        page.Publish(tick);
        CHECK(!page.Act(tick, "logo_other", 0) && page.Act(tick, "logo_skip", 0));
        tick.Next(Frame);
        CHECK(Run(page, tick) == 1);
        tick.here = true; // too late: it does not come back
        page.Publish(tick);
        CHECK(page.Done(tick) && tick.ints["logo.balloon_fx"] == 0);

        tlc::LogoPage other;
        other.Lit(true);
        Tick t; t.context.seen.screen = tlc::Screen::Island;
        for (int i = 0; i < 60; ++i)
            other.Publish(t), t.Next(Frame);
        CHECK(other.Act(t, "logo_skip", 0) && Run(other, t) == 11);
    }
    { // The second screen was hidden for a while: it does not go on for nothing.
        tlc::LogoPage page;
        page.Lit(true);
        Tick tick; tick.context.seen.screen = tlc::Screen::Island;
        page.Publish(tick);
        tick.Next(60'000'000);
        CHECK(Run(page, tick) == 11);
    }
    { // A host that opens on another page: the logo never begins.
        tlc::LogoPage page;
        page.Lit(true);
        Tick tick; tick.context.seen.screen = tlc::Screen::Island;
        tick.shown = false;
        for (int i = 0; i < 10; ++i, tick.Next(Frame)) {
            page.Publish(tick);
            CHECK(tick.ints.empty() && !page.Done(tick));
        }
        // The wave comes in by itself, under the logo.
        tick.shown = true, tick.art = false;
        page.Publish(tick);
        CHECK(tick.ints["logo.wave_fx"] == 0);
        tick.art = true;
        for (int i = 0; i <= 10; ++i)
            tick.Next(Frame), page.Publish(tick);
        CHECK(tick.ints["logo.wave_fx"] == 255);
    }
    { // [DEBUT] The game is there, its title too: the logo stays for as long as the island has not been seen, once.
        tlc::LogoPage page;
        page.Lit(true), page.Loaded(true);
        Tick tick;
        int moved = 0;
        for (int i = 0; i < 60 * 120; ++i, tick.Next(Frame)) {
            tick.context.seen.screen = i < 500 ? tlc::Screen::Wipe : i < 900 ? tlc::Screen::YellowMenu : tlc::Screen::Unknown;
            page.Sees(i >= 500 && i % 400 < 300);
            page.Publish(tick);
            moved += tick.moving;
            CHECK(!page.Done(tick) && (i < 60 || tick.ints["logo.l0_fx"] == 255));
        }
        CHECK(moved > 60 * 30 && moved < 60 * 50); // alive, and still most of the time
        tick.context.seen.screen = tlc::Screen::Island;
        page.Publish(tick);
        tick.context.seen.screen = tlc::Screen::Unknown; // seen once is enough
        CHECK(std::abs(Run(page, tick) - 11) <= 1);
        // Its pictures missing: it waits as well, plain yellow, and a tap still ends it.
        tlc::LogoPage bare;
        Tick t;
        t.here = false;
        bare.Lit(true);
        for (int i = 0; i < 600; ++i, t.Next(Frame))
            bare.Sees(true), bare.Publish(t), CHECK(!bare.Done(t));
        CHECK(bare.Act(t, "logo_skip", 0) && Run(bare, t) == 1);
        // The picture can never be copied: after Blind. The second screen hidden meanwhile does not count.
        tlc::LogoPage blind;
        Tick b;
        blind.Lit(true), blind.Loaded(true);
        CHECK(Run(blind, b, 1000) == 1001);
        b.Next(60'000'000);
        const int n = Run(blind, b, 4000);
        CHECK(std::abs(n - int(lo::Blind * 60 / 1'000'000) - 11) <= 1);
    }
    for (auto s : {tlc::Screen::Unknown, tlc::Screen::Wipe, tlc::Screen::YellowMenu, tlc::Screen::Splash, tlc::Screen::Drawer, tlc::Screen::NameBar})
        CHECK(!tlc::IsPlay(s));
    for (auto s : {tlc::Screen::Island, tlc::Screen::XMenu, tlc::Screen::ShopFood, tlc::Screen::MiiTouch, tlc::Screen::Building})
        CHECK(tlc::IsPlay(s));
}

// Through the module, from the first tick: the logo's pictures are the first ones asked for, the island
// comes after them with its map. With `out`, every frame is written there. `warm`: the pictures are drawn
// before the first tick (the tests are several times slower than the console).
void TestModuleLogo(const std::filesystem::path& dir, const std::filesystem::path& romfs, const char* out, bool warm) {
    cards_test::Stage s{dir, romfs, out};
    context_test::Host binds;
    s.host.page = "logo", binds.page = tlc::nav::Logo;
    // As on the console: the game's first picture, and the second screen with it, long after the first tick.
    constexpr int Dark = 1500, Title = 4500; // [DEBUT] then the title, where nothing is recognised, then the island
    const Bytes black(tlc::FrameBytes);
    const Bytes island = context_test::Hud();
    s.host.UseTextures();
    s.host.frame = &black, s.host.refuse = EDEN_DSMOD_TEXTURE_NOT_FOUND;
    eden_dsmod_get_texture_extensions(EDEN_DSMOD_TEXTURE_EXT_VERSION, EDEN_DSMOD_TEXTURE_EXT_HASH)->configure(s.inst, &s.host.textures);
    if (warm) {
        for (std::size_t i = 0; i < lo::Pieces; ++i) {
            const auto key = "module:tlc:logo:" + std::to_string(i);
            Received pic;
            CHECK(s.ext->load_image(s.inst, &s.host.api, key.c_str(), &pic, &Sink));
            const auto r = lo::RestOf(i);
            CHECK(int(pic.w) == r.w && int(pic.h) == r.h);
            std::scoped_lock lock{s.mutex};
            s.pictures[key] = std::move(pic), s.asked.insert(key);
        }
        Received none;
        CHECK(!s.ext->load_image(s.inst, &s.host.api, "module:tlc:logo:29", &none, &Sink));
        CHECK(!s.ext->load_image(s.inst, &s.host.api, "module:tlc:logo:x", &none, &Sink));
    }
    static constexpr std::array Names{"ile", "habitants", "relations", "objets", "batir", "boutique", "atelier", "news", "journal", "dessin", "mii", "logo"};
    const auto start = std::chrono::steady_clock::now();
    const auto ms = [&] { return int(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count()); };
    int first = -1, left = -1, after = 0, frame = 0;
    bool map = false;
    for (; ms() < 12000 && after < 16; ++frame) {
        const bool dark = ms() < Dark;
        s.host.refuse = dark ? EDEN_DSMOD_TEXTURE_NOT_FOUND : 0;
        s.host.frame = ms() < Title ? &black : &island;
        s.Tick();
        binds.Binds(s.I("nav.tab"));
        if (dark)
            CHECK(binds.page == tlc::nav::Logo && s.I("logo.balloon_fx") == 0);
        if (s.host.page == "logo" && s.I("logo.more") == 0)
            for (const auto& name : ShownPictures(s.host)) // what would go before it in the queue
                CHECK(name.starts_with("module:tlc:logo:") || s.I("logo.next") == 1);
        if (out) {
            char file[64];
            std::snprintf(file, sizeof file, "strip_logo_%03d.txt", frame);
            std::ofstream f{s.out / file, std::ios::binary};
            f << "ms\t" << ms() << "\npage\t\"" << s.host.page << '\n';
            for (const auto& [k, v] : s.host.ints)
                f << k << '\t' << v << '\n';
            for (const auto& [k, v] : s.host.texts)
                f << k << "\t\"" << v << '\n';
            for (const auto& [k, v] : s.host.floats)
                f << k << "\t~" << v << '\n';
        }
        if (first < 0 && s.I("logo.more") == 1)
            first = ms();
        s.Load();
        if (binds.page != tlc::nav::Logo) {
            if (left < 0) {
                left = ms();
                map = s.Has(s.T("tlc.map"));
                CHECK(binds.page == tlc::nav::Island && s.I("logo.l0_fx") == 0);
            }
            ++after;
        }
        s.host.page = Names[std::size_t(binds.page)];
    }
    CHECK(first >= 0 && left >= std::max(first, Title) && left <= Title + 6900);
    if (out)
        s.Save();
    std::printf("logo: its pictures after %d ms, the island after %d ms, its map %s\n", first, left, map ? "there" : "still to come");
}

// Every other button gives way under the finger, on its game's curve, and only it (module.cpp, Pressed).
void TestPresses(const std::filesystem::path& dir, const std::filesystem::path& romfs, const char* out) {
    cards_test::Stage s{dir, romfs, out};
    static constexpr std::array Names{"ile", "habitants", "relations", "objets", "batir", "boutique", "atelier", "news", "journal", "dessin", "mii", "logo"};
    const auto page = [&](int seconds, int to) { // the host turns the page by itself
        return s.Until(seconds, [&] {
            const auto tab = s.I("nav.tab");
            s.host.page = Names[std::size_t(tab)];
            return tab == to;
        });
    };
    static constexpr std::array Scales{"back.s", "map.build_s", "sel.map_s", "inv.sort_s", "inv.left_s", "inv.right_s"};
    const auto presses = [&](const char* name, const char* scale, int least, const char* action, std::int64_t argument = 0) {
        s.Rest(20);
        CHECK(s.I(scale) == 1000);
        CHECK(s.Act(action, argument));
        std::int64_t smallest = 1000;
        int ticks = 0;
        CHECK(s.Watch(name, [&] {
            ++ticks;
            smallest = std::min(smallest, s.I(scale));
            for (const auto* other : Scales)
                CHECK(other == std::string_view{scale} || s.I(other) == 1000);
            s.host.page = Names[std::size_t(s.I("nav.tab"))];
        }, [&] { return ticks > 16 && s.I(scale) == 1000; }));
        CHECK(smallest >= least && smallest < 1000);
    };
    CHECK(s.Until(90, [&] { return s.I("ui.ready") == 1 && s.Has(s.T("tlc.map")); }));
    if (s.I("map.can_build")) {
        presses("press_build", "map.build_s", 800, "open_build");
        CHECK(page(3, tlc::nav::Build));
        s.Rest(40);
        presses("press_back", "back.s", 800, "page_home");
        CHECK(page(3, tlc::nav::Island));
    }
    s.host.page = "objets";
    s.Until(1, [&] { return s.I("nav.tab") == 3; });
    CHECK(s.Until(30, [&] { return s.I("inv.fx") == 255 && s.I("inv.count") > 2; }));
    presses("press_sort", "inv.sort_s", 900, "items_sort");
    CHECK(s.Until(5, [&] { return s.I("inv.fx") == 255; }));
    CHECK(s.Act("item_open", 0) && s.Until(5, [&] { return s.I("inv.card_fx") == 255; }));
    presses("press_right", "inv.right_s", 900, "item_step", 1);
    presses("press_left", "inv.left_s", 900, "item_step", -1);
    // The round button of a card: its scale is the card's and its own, its middle does not move.
    for (int shelf = 1; shelf < int(tlc::ItemsShelfCount) && s.I("inv.can_locate") == 0; ++shelf) {
        if (!s.Act("items_shelf", shelf) || s.host.page != "objets")
            continue;
        s.Rest(40);
        if (!s.Act("item_open", 0))
            continue;
        s.Rest(25);
        for (int i = 0; i < 12 && s.I("inv.can_locate") == 0 && s.Act("item_step", 1); ++i)
            s.Rest(25);
    }
    if (s.I("inv.can_locate")) {
        s.Rest(25);
        CHECK(s.I("inv.locate_s") == 1000 && s.I("inv.locate_dx") == 0 && s.I("inv.locate_dy") == 0);
        CHECK(s.Act("locate_item"));
        int seen = 0;
        CHECK(s.Watch("press_locate", [&] {
            const auto k = s.I("inv.locate_s");
            if (s.I("inv.card_s") != 1000 || s.I("inv.has_card") == 0)
                return;
            seen += k < 1000;
            CHECK(std::abs(s.I("inv.locate_dx") - 452 * (1000 - k) / 1000) <= 1 && std::abs(s.I("inv.locate_dy") - 194 * (1000 - k) / 1000) <= 1);
        }, [&] { return s.I("inv.has_card") == 0 || (seen && s.I("inv.locate_s") == 1000); }));
        CHECK(seen > 0);
    } else {
        std::puts("presses: none of these things is placed, its button was not pressed");
    }
}

} // namespace logo_test

// save_dir: a real save, romfs: the game's files, out: where to write pictures; each may be null.
void TestLogoPage(const char* save_dir, const char* romfs, const char* out) {
    { // What was refused is asked for again after the host's own waits, four times at most.
        tlc::AskAgain again;
        std::int64_t now = 0, was = 0;
        int turns = 0;
        for (again.Refused("a", 0); now < 60'000'000; now += 16'667)
            if (const auto turn = again.Step(now); turn != was)
                was = turn, ++turns, again.Refused("a", now);
        CHECK(turns == 4);
        again.Refused("b", now), again.Came("b");
        CHECK(again.Step(now + 60'000'000) == was);
    }
    logo_test::TestWidgets();
    logo_test::TestPoses();
    logo_test::TestPage();
    if (save_dir && romfs) {
        for (int i = 0; i < 4; ++i)
            strict_test::TestLogoShown(save_dir, romfs, i % 2, i / 2);
        logo_test::TestModuleLogo(save_dir, romfs, out, true);
        logo_test::TestPresses(save_dir, romfs, out);
    }
}
