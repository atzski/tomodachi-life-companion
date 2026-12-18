// SPDX-License-Identifier: GPL-3.0-or-later
// The page "news" (src/news_page.*) and the screens it follows. [NEWS] owns this file. The drawn pictures need
// the game's files: they are looked at outside the repository (docs: UI_SCREENS.md, "Les news").

namespace news_test {

namespace ne = tlc::news;
using page_test::Tick;
using tlc::Screen;

constexpr std::int64_t Frame = 16'667;

// Some of the desk, as the table of screen_context.cpp has it.
struct Dab {
    int x, y;
    unsigned colour;
};
constexpr std::array<Dab, 16> Desk{{{16, 698, 0x0041BA}, {1554, 722, 0xD0E5F4}, {1900, 1032, 0x002A60}, {152, 714, 0x91B7D3},
                                                          {1764, 840, 0x34AED6}, {152, 1058, 0x001C60}, {1892, 704, 0x0045BD}, {1876, 672, 0x8BABD3},
                                                          {24, 1058, 0x002C99}, {1250, 738, 0xAFDDFF}, {32, 906, 0x002CDE}, {1626, 706, 0xA5C9E1},
                                                          {80, 722, 0x004FE1}, {152, 906, 0x001F7E}, {16, 954, 0x002CBA}, {1796, 856, 0x001C4C}}};

Bytes Studio(std::size_t seen) {
    context_test::Image image;
    for (std::size_t i = 0; i < seen; ++i)
        image.Fill(8, 8, Desk[i].x, Desk[i].y, Desk[i].colour);
    return image.rgba;
}
// Event_NewsTelop_00: the white strip with the logo's ball, its blue shadow below.
Bytes Report(int width, bool shadow = true, unsigned strip = 0xFFFFFF) {
    context_test::Image image;
    if (shadow)
        image.Fill(width, 112, 78 + width / 2, 104, 0x0050FA);
    for (int y = 32; y < 144; ++y)
        for (int x = 30 + (y - 32) / 4; x < 30 + width + (y - 32) / 4; ++x)
            image.Set(x, y, strip);
    image.Centre(98, 98, 110, 87, [&](int x, int y) { return std::hypot(x - 110, y - 87) < 49 ? 0x0058FFu : image.Get(x, y); });
    return image.rgba;
}

void TestSigns() {
    using context_test::SeeBoth;
    CHECK(SeeBoth(Studio(16)).screen == Screen::News && SeeBoth(Studio(10)).screen == Screen::News); // something stands before some
    CHECK(SeeBoth(Studio(9)).screen == Screen::Unknown && SeeBoth(Studio(0)).screen == Screen::Unknown);
    CHECK(SeeBoth(Report(640)).screen == Screen::News && SeeBoth(Report(300)).screen == Screen::News); // as long as its title
    CHECK(SeeBoth(Report(640, false)).screen == Screen::Unknown);
    CHECK(SeeBoth(Report(640, true, 0xFFF3CD)).screen != Screen::News); // a cream name bar is at the same place
    CHECK(std::string_view{tlc::ScreenName(Screen::News)} == "news" && !tlc::IsShop(Screen::News) && !tlc::NothingDone(Screen::News));
}

void TestFollow() {
    namespace nav = tlc::nav;
    using context_test::World;
    {
        World w; // at once; studio, wipes and reports are one context; back to the player's last tab
        w.nav.Tab(w.now, nav::Items), w.Run(3000);
        w.See(Screen::News), w.Run(100);
        CHECK(w.host.page == nav::News);
        const int turns = w.host.turns;
        for (int i = 0; i < 20; ++i) // a wipe, a full picture of a report: nothing recognised
            w.See(Screen::Unknown), w.Run(2500), w.See(Screen::News), w.Run(1200);
        w.See(Screen::Wipe), w.Run(1500), w.See(Screen::Drawer), w.Run(1500);
        CHECK(w.host.page == nav::News && w.host.turns == turns);
        w.See(Screen::Island), w.Run(1500);
        CHECK(w.host.page == nav::Items);
    }
    {
        World w; // never seen to end: half a minute
        w.See(Screen::News), w.Run(100);
        w.See(Screen::Unknown), w.Run(29'000);
        CHECK(w.host.page == nav::News);
        w.Run(2000);
        CHECK(w.host.page == nav::Island);
    }
    {
        World w; // locked: nothing turns; left by hand: not again during the same news; a shop after them
        w.locked = true, w.See(Screen::News), w.Run(3000);
        CHECK(w.host.page == nav::Island);
        w.locked = false, w.Run(100);
        CHECK(w.host.page == nav::News);
        w.nav.Tab(w.now, nav::Relations), w.Run(5000);
        CHECK(w.host.page == nav::Relations);
        w.See(Screen::ShopClothes), w.Run(500);
        CHECK(w.host.page == nav::Shop);
    }
    {
        World w; // under a finger nothing turns, and nothing is left pending
        w.host.finger = true;
        w.See(Screen::News), w.Run(1000);
        CHECK(w.host.page == nav::Island);
        w.host.finger = false;
        w.Run(2000);
        CHECK(w.host.page == nav::News);
    }
}

void TestMotion() {
    for (std::size_t i = 0; i < ne::Lines; ++i) { // without a seam, and never still
        int fastest = 0;
        for (int f = 0; f < ne::Loop; ++f)
            fastest = std::max(fastest, std::abs(ne::LineX(i, f + 1) - ne::LineX(i, f)));
        CHECK(ne::LineX(i, ne::Loop) == ne::LineX(i, 0) && fastest > 3);
        CHECK(std::abs(ne::LineX(i, ne::Loop - 1) - ne::LineX(i, 0)) <= 8);
    }
    // The blue pane covers the whole page before the studio is there: its edges lean 197 pixels each way.
    const auto covers = [](std::size_t pane, int in, int out) {
        const auto x = ne::PaneX(pane, in, out);
        return x && 620 + *x - 1130 + 197 <= 0 && 620 + *x + 1130 - 197 >= 1240;
    };
    for (int f = ne::Covered; f <= 500; ++f)
        CHECK(covers(2, f, -1));
    CHECK(covers(2, 500, 0) && !ne::PaneX(2, 15, -1) && !ne::PaneX(0, 25, -1));
    for (std::size_t i = 0; i < ne::Panes; ++i)
        CHECK(!ne::PaneX(i, 500, ne::Out));
    CHECK(ne::Frames == 180 && ne::Turn % ne::Step == 0);
}

void TestPage() {
    std::size_t bytes = 0;
    for (std::size_t i = 0; i < ne::Pieces; ++i) {
        const auto s = ne::SizeOf(i);
        CHECK(s.w > 0 && s.h > 0 && s.w * s.h * 4 <= 16 * 1024 * 1024);
        bytes += std::size_t(s.w) * std::size_t(s.h) * 4;
    }
    CHECK(bytes < 32 * 1024 * 1024); // less than an epoch of the host's cache: they are never asked for twice in one visit
    {
        tlc::NewsPage page; // hidden: nothing is asked for
        Tick tick;
        tick.shown = false;
        page.Publish(tick);
        CHECK(tick.texts.empty() && tick.ints.empty() && !page.Loaded(tick));
        tick.shown = true, tick.art = false;
        page.Publish(tick);
        CHECK(tick.texts.empty() && !page.Loaded(tick));
    }
    { // asked for from the page before: the stills, and only the panes are waited for; then the same keys, whatever was sent
        tlc::NewsPage page;
        Tick tick;
        tick.shown = false, tick.coming = true, tick.away = "news:";
        page.Publish(tick);
        const auto keys = page.Opening();
        CHECK(keys.size() == ne::Stills && keys[0] == "module:tlc:news:0#1" && !page.Loaded(tick) && tick.ints.empty() && tick.texts.empty());
        tick.away = "globe:", tick.Next(Frame), page.Publish(tick);
        CHECK(page.Loaded(tick));
        tick.tag = "#2", tick.shown = true, tick.coming = false, tick.Next(Frame), page.Publish(tick);
        CHECK(page.Loaded(tick) && page.Opening().empty() && tick.ints["news.pane1"] == 1);
        CHECK(tick.texts["news.still0"] == "module:tlc:news:0#1" && tick.texts["news.want0"] == "module:tlc:news:globe:0#1");
        tick.shown = false, tick.Next(Frame), page.Publish(tick);
        CHECK(page.Opening().empty() && !page.Loaded(tick)); // and forgotten when it does not come
        tick.coming = true, tick.Next(Frame), page.Publish(tick);
        CHECK(page.Opening().front() == "module:tlc:news:0#2");
    }
    { // all its pictures are there: the wipe, the studio, the globe
        tlc::NewsPage page;
        Tick tick;
        std::set<std::string> globes;
        std::string first, before;
        int still = 0;
        for (int f = 0; f < 60 + 2 * ne::Turn; ++f, tick.Next(Frame)) {
            page.Publish(tick);
            CHECK(page.Loaded(tick) && !tick.texts.contains("news.want0"));
            CHECK(tick.ints["news.ready"] == (f >= ne::Covered) && tick.ints["news.wave"] == (f < ne::Covered)); // nothing moves under the studio
            CHECK(tick.moving == (f <= ne::In + ne::Out));
            bool pane = false;
            for (const char* name : {"news.pane0", "news.pane1", "news.pane2", "news.pane3"})
                pane |= tick.ints[name] != 0;
            CHECK(pane == (f < ne::In + ne::Out));
            const auto& globe = tick.texts["news.globe"];
            CHECK(globe.starts_with("module:tlc:news:globe:") && globe.ends_with("#1"));
            globes.insert(globe);
            if (f == ne::In)
                first = globe;
            if (f >= ne::In && f < ne::In + ne::Turn)
                still = globe == before ? still + 1 : 0;
            CHECK(still <= ne::Step); // 30 pictures a second
            if (f == ne::In + ne::Turn + 1)
                CHECK(globe == first); // a turn in six seconds
            before = globe;
        }
        CHECK(globes.size() == std::size_t(ne::Frames));
        // Left and opened again: from its wipe.
        tick.shown = false, tick.Next(Frame), page.Publish(tick);
        CHECK(tick.ints.empty() && !page.Loaded(tick));
        tick.shown = true, tick.Next(Frame), page.Publish(tick);
        CHECK(tick.ints["news.ready"] == 0 && tick.ints["news.pane1"] == 1);
    }
    // Files that are missing or damaged: without the globe, the studio and the letters all the same; without the
    // studio, the page's plain ground. The blue does not stay in either case.
    for (const char* lost : {"module:tlc:news:globe:", "module:tlc:news:4"}) {
        const bool studio = std::string_view{lost}.ends_with("globe:");
        tlc::NewsPage page;
        Tick tick;
        tick.away = lost;
        bool opened = false;
        for (int f = 0; f < 600; ++f, tick.Next(Frame)) {
            page.Publish(tick);
            CHECK(tick.texts.contains("news.globe") == !studio);
            if (tick.now - 1'000'000 < ne::GiveUp)
                CHECK(tick.ints["news.ready"] == 0 && (f < ne::Covered || tick.ints["news.pane2"] == 1));
            opened = f > ne::In && tick.ints["news.pane2"] == 0 && tick.ints["news.ready"] == studio && tick.ints["news.wave"] == !studio;
        }
        CHECK(opened);
    }
    { // the last pictures of the globe are late: the studio opens on a globe that waits, then it turns
        tlc::NewsPage page;
        Tick tick;
        tick.away = "module:tlc:news:globe:17";
        for (int f = 0; f < 240; ++f, tick.Next(Frame)) {
            page.Publish(tick);
            CHECK(tick.texts["news.globe"] == "module:tlc:news:globe:0#1");
            CHECK(tick.ints["news.ready"] == (tick.now - 1'000'000 >= ne::Patience || tick.ints["news.pane2"] == 1) || f < ne::Covered);
        }
        tick.away.clear();
        page.Publish(tick), tick.Next(Frame * ne::Step), page.Publish(tick);
        CHECK(tick.texts["news.globe"] == "module:tlc:news:globe:1#1");
    }
    { // the pictures do not come: sixteen are asked for, no more; nothing hides the page for ever
        tlc::NewsPage page;
        Tick tick;
        tick.here = false;
        for (int f = 0; f < 600; ++f, tick.Next(Frame)) {
            page.Publish(tick);
            CHECK(!page.Loaded(tick) && tick.ints["news.ready"] == 0 && tick.texts.size() == ne::Slots);
            CHECK(tick.texts["news.want0"] == "module:tlc:news:0#1" && tick.texts["news.want15"] == "module:tlc:news:globe:2#1");
        }
    }
}

// The widgets are where the code thinks, under the bar's buttons, and ask for everything that is shown.
void TestWidgets() {
    const auto find = [](std::string_view id) {
        const auto w = std::ranges::find_if(motion_test::Layout, [&](const auto& l) { return l.page == "news" && l.id == id; });
        CHECK(w != motion_test::Layout.end());
        return w == motion_test::Layout.end() ? motion_test::LayoutWidget{} : *w;
    };
    const auto globe = find("news.globe"), soft = find("news.soft"), shade = find("news.shade"), letters = find("news.letters"), bg = find("bg.news");
    CHECK(globe.x == ne::GlobeX - ne::Radius && globe.y == ne::GlobeY - ne::Radius && globe.w == 2 * ne::Radius && globe.h == globe.w);
    CHECK(soft.x == globe.x + 1 && soft.y == globe.y + 1 && soft.w == globe.w && soft.h == globe.h && soft.src_bind == globe.src_bind);
    CHECK(shade.x == globe.x && shade.y == globe.y && shade.w == ne::SizeOf(ne::Shade).w && shade.h == ne::SizeOf(ne::Shade).h);
    CHECK(letters.w == ne::SizeOf(ne::Letters).w && letters.h == ne::SizeOf(ne::Letters).h && 2 * letters.x + letters.w == 1240);
    CHECK(bg.w == 1240 && bg.h == 1080 && bg.src_bind == "news.still" + std::to_string(ne::Backdrop) && bg.tint_bind == "news.fx");
    for (std::size_t i = 0; i < ne::Lines; ++i) {
        const auto n = std::to_string(i);
        const auto line = find("news.line" + n), ring = find("news.ring" + n);
        CHECK(line.y == ring.y && line.h == ring.h && line.x_bind == "news.line" + n + "_x" && std::abs(line.x + line.w / 2 - ne::GlobeX) <= 1);
        CHECK(line.src_bind == "news.still" + std::to_string(ne::Line0 + i) && ring.src_bind == "news.still" + std::to_string(ne::Ring0 + i));
    }
    int wants = 0;
    for (const auto& w : motion_test::Layout)
        wants += w.page == "news" && w.src_bind == "news.want{i}" ? w.repeat : 0;
    CHECK(wants == int(ne::Slots));
}

// Through the module: the news open the page, the island closes it; the lock does not start on it.
void TestModule() {
    namespace nav = tlc::nav;
    context_test::ModuleRun m;
    m.Tick();
    CHECK(m.ext->on_action(m.inst, "logo_skip", 0) && m.Until(nav::Island, 1000));
    CHECK(m.ext->on_action(m.inst, "tab", nav::Relations) && m.Until(nav::Relations, 1000));
    m.frame = Studio(16);
    CHECK(m.Until(nav::News, 4000));
    m.Tick();
    CHECK(m.host.ints["nav.tab"] == nav::News && m.host.ints["fx.ile"] == 0);
    m.frame = Report(500);
    CHECK(!m.Until(nav::Relations, 1500) && m.binds.page == nav::News);
    CHECK(m.ext->on_action(m.inst, "page_home", 0) && m.Until(nav::Relations, 1000)); // the button of every page without a tab
    CHECK(!m.Until(nav::News, 1500));
}

} // namespace news_test

void TestNewsPage() {
    std::puts("the page of the news");
    news_test::TestSigns();
    news_test::TestFollow();
    news_test::TestMotion();
    news_test::TestPage();
    news_test::TestWidgets();
    news_test::TestModule();
}
