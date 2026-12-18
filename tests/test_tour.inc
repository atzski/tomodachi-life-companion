// SPDX-License-Identifier: GPL-3.0-or-later
// All the pages together, through the module and one model of the host's pictures: a FIFO, one worker, 128
// asked for at most, 64 MiB of pictures, the least recently drawn forgotten without a word (eden-duo
// mod_module_services.cpp). On the real save and the player's game; nothing without them.

namespace tour_test {

namespace nav = tlc::nav;

struct Pictures {
    static constexpr std::size_t Budget = 64 * 1024 * 1024, MostPending = 128;
    std::vector<std::string> queue;
    std::map<std::string, std::pair<std::size_t, int>> cache; // bytes, last tick drawn
    std::map<std::string, int> failures;
    std::size_t bytes = 0, most = 0;
    int tick = 0, again = 0;
    std::map<std::string, int> loads;

    bool Has(const std::string& key) const { return cache.contains(key); }
    void Ask(const std::vector<std::string>& names) {
        ++tick;
        for (const auto& name : names) {
            if (const auto it = cache.find(name); it != cache.end())
                it->second.second = tick;
            else if (!name.empty() && queue.size() < MostPending && failures[name] < 5 && std::ranges::find(queue, name) == queue.end())
                queue.push_back(name);
        }
        most = std::max(most, queue.size());
    }
    void Work(const EdenDsmodModuleExtensions& ext, void* inst, FakeHost& host) {
        if (queue.empty())
            return;
        const auto name = queue.front();
        queue.erase(queue.begin());
        Received pic;
        if (!ext.load_image(inst, &host.api, name.c_str(), &pic, &Sink)) {
            ++failures[name];
            return;
        }
        again += loads[name]++ > 0;
        while (bytes + pic.px.size() > Budget && !cache.empty()) {
            const auto old = std::ranges::min_element(cache, {}, [](const auto& c) { return c.second.second; });
            bytes -= old->second.first;
            cache.erase(old);
        }
        cache[name] = {pic.px.size(), tick};
        bytes += pic.px.size();
    }
    std::size_t Weight(const std::vector<std::string>& names) const {
        std::size_t sum = 0;
        for (const auto& name : std::set<std::string>(names.begin(), names.end()))
            if (const auto it = cache.find(name); it != cache.end())
                sum += it->second.first;
        return sum;
    }
};

void Run(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
    static constexpr std::array Names{"ile", "habitants", "relations", "objets", "batir", "boutique", "atelier", "news", "journal", "dessin", "mii", "logo"};
    const auto home = std::filesystem::path{dir}; // only read
    const auto own = std::filesystem::temp_directory_path() / "tlc_tour"; // the companion's folder
    std::error_code error;
    std::filesystem::remove_all(own, error);
    std::filesystem::create_directories(own / "portraits");
    SetPortraitFolder(own / "portraits");
    std::optional<context_test::ModuleRun> run{std::in_place};
    auto& m = *run;
    m.frame = context_test::Hud();
    m.host.UseRomfs(romfs);
    m.host.Put({{"Player.sav", Slurp(home / "Player.sav")}, {"Mii.sav", Slurp(home / "Mii.sav")}, {"Map.sav", Slurp(home / "Map.sav")}});
    eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH)->configure(m.inst, &m.host.save);
    EdenDsmodHostExtensions base{};
    base.struct_size = sizeof base;
    base.decode_astc = &EdenAstc;
    m.ext->configure(m.inst, &base);
    Pictures pictures;
    const auto page = [&] { return std::string{Names[std::size_t(m.binds.page)]}; };
    // One tick, then one picture. `bare`: the page that opens shows itself before what it opens with.
    int bare = 0;
    const auto tick = [&](const std::vector<std::string>& opens) {
        const auto was = page();
        m.Tick();
        if (page() != was)
            return; // the next tick is the first of the new page
        pictures.Ask(ShownPictures(m.host));
        if (m.host.ints["fx." + page()] > 0)
            for (const auto& name : opens)
                bare += !m.host.texts.contains(name) || !pictures.Has(m.host.texts[name]);
        pictures.Work(*m.ext, m.inst, m.host);
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    };
    const auto settle = [&](int seconds, const std::vector<std::string>& opens = {}) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        for (int still = 0; still < 10 && std::chrono::steady_clock::now() < end;) {
            tick(opens);
            still = pictures.queue.empty() && std::ranges::all_of(ShownPictures(m.host), [&](const auto& k) { return k.empty() || pictures.Has(k); }) ? still + 1 : 0;
        }
        const auto names = ShownPictures(m.host);
        const bool all = std::ranges::all_of(names, [&](const auto& k) { return k.empty() || pictures.Has(k); });
        std::printf("tour: %s, %.1f MiB on the page, %zu asked for at most, %d sent twice\n", page().c_str(),
                    double(pictures.Weight(names)) / 1048576, pictures.most, pictures.again);
        pictures.most = 0;
        CHECK(all && pictures.Weight(names) <= Pictures::Budget);
    };
    const auto reach = [&](int to, int seconds, const std::vector<std::string>& opens = {}) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        while (m.binds.page != to && std::chrono::steady_clock::now() < end)
            tick(opens);
        return m.binds.page == to;
    };
    // The building page opened before the game's art is there: its ground only, until it has its cards.
    tick({});
    CHECK(m.ext->on_action(m.inst, "logo_skip", 0) && reach(nav::Island, 5));
    CHECK(m.ext->on_action(m.inst, "open_build", 0) && reach(nav::Build, 5));
    {
        const auto start = std::chrono::steady_clock::now();
        const auto since = [&] { return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count(); };
        bare = 0;
        double drawn = 0;
        while (since() < 60 && drawn == 0) {
            tick({"build.k0.src", "build.f0.src"});
            if (!m.host.ints["build.works"])
                bare = 0; // none of its pictures is asked for yet: its ground only
            else if (m.host.ints["fx.batir"] > 0)
                drawn = since();
        }
        std::printf("tour: building opened at once, drawn after %.1f s\n", drawn);
        CHECK(drawn > 0 && (bare == 0 || drawn > 11)); // it waits 12 s at most: a slow PC
    }
    CHECK(m.ext->on_action(m.inst, "page_home", 0) && reach(nav::Island, 30));
    settle(60);
    for (int to = 1; to < nav::TabCount; ++to) {
        CHECK(m.ext->on_action(m.inst, "tab", to) && reach(to, 5));
        settle(60);
    }
    // The building page opened by hand once its tables are there: nothing before its cards and its categories.
    CHECK(m.ext->on_action(m.inst, "open_build", 0) && reach(nav::Build, 5));
    settle(60);
    CHECK(m.host.ints["build.works"] == 1);
    CHECK(m.ext->on_action(m.inst, "page_home", 0) && reach(nav::Items, 5));
    settle(60);
    CHECK(m.ext->on_action(m.inst, "open_build", 0) && reach(nav::Build, 5));
    bare = 0;
    settle(60, {"build.k0.src", "build.f0.src"});
    CHECK(bare == 0);
    // A card of a thing open when the game opens a shop: neither it nor the list of another shop follows.
    CHECK(m.ext->on_action(m.inst, "page_home", 0) && reach(nav::Items, 5));
    settle(60);
    CHECK(m.ext->on_action(m.inst, "item_open", 0));
    for (int i = 0; i < 40; ++i)
        tick({});
    CHECK(m.host.ints["inv.has_card"] == 1);
    for (const auto& paper : {context_test::Papers[0], context_test::Papers[1], context_test::Papers[2]}) {
        m.frame = context_test::Shop(paper);
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(8);
        while ((m.binds.page != nav::Shop || m.host.ints["shop.which"] != int(paper.screen) - int(tlc::Screen::ShopFood)) &&
               std::chrono::steady_clock::now() < end)
            tick({});
        CHECK(m.binds.page == nav::Shop);
        settle(60);
        CHECK(m.host.ints["inv.has_card"] == 0 && m.host.ints["shop.has_card"] == 0 && m.host.ints["shop.live"] == 1);
        bool open = false; // its card, still there when the next shop comes
        for (int i = 0; i < 400 && !open; ++i, tick({}))
            open = m.ext->on_action(m.inst, "shop_ware", 0) && m.ext->on_action(m.inst, "shop_tip", 0);
        CHECK(open);
        for (int i = 0; i < 20; ++i)
            tick({});
    }
    m.frame = context_test::Building();
    CHECK(reach(nav::Build, 8));
    settle(60);
    CHECK(m.host.ints["shop.has_card"] == 0);
    m.frame = context_test::Hud();
    CHECK(reach(nav::Items, 45));
    settle(60);
    CHECK(m.host.ints["inv.has_card"] == 0);
    // Its own page for the creations, and back on the category that was there.
    const auto shelf = m.host.texts["inv.paper"];
    CHECK(m.ext->on_action(m.inst, "items_shelf", std::int64_t(tlc::ItemsShelf::Creations)) && reach(nav::Workshop, 5));
    settle(60);
    CHECK(m.ext->on_action(m.inst, "page_home", 0) && reach(nav::Items, 5));
    settle(60);
    CHECK(m.host.texts["inv.paper"] == shelf);
    CHECK(std::ranges::none_of(pictures.failures, [](const auto& f) { return f.second >= 5; }));
    // The news: the panes of their wipe are there when their page shows, the rest comes behind them; and back.
    m.frame = news_test::Studio(16);
    bare = 0;
    CHECK(reach(nav::News, 30)); // two drawings of its globe first: 3 s each here
    settle(60, {"news.still0", "news.still2"});
    CHECK(bare == 0 && m.host.ints["news.ready"] == 1 && m.host.texts.contains("news.globe"));
    m.frame = context_test::Hud();
    CHECK(reach(nav::Items, 10));
    settle(60);
    // The building page away from the editor: nothing can be pressed, and the game is closed on it.
    CHECK(m.ext->on_action(m.inst, "open_build", 0) && reach(nav::Build, 5));
    settle(60);
    CHECK(m.host.ints["build.where"] == 1 && !m.ext->on_action(m.inst, "build_card", 0) && !m.ext->on_action(m.inst, "build_place", 0));
    // [JOURNAL] Opened by its button; nothing to tell of the first save ever seen, whose file is there.
    CHECK(m.host.ints["journal.can_open"] == 1 && m.ext->on_action(m.inst, "journal_open", 0) && reach(nav::Journal, 5));
    settle(60);
    CHECK(m.host.ints["journal.empty"] == 1 && m.host.ints["journal.count"] == 0 && m.host.texts["journal.open_src"].ends_with(":0"));
    CHECK(std::ranges::count_if(std::filesystem::directory_iterator{own}, [](const auto& f) { return f.path().filename().string().starts_with("journal_"); }) == 1);
    CHECK(m.ext->on_action(m.inst, "page_home", 0) && reach(nav::Items, 5));
    run.reset();
    SetPortraitFolder("");
    std::filesystem::remove_all(own, error);
}

} // namespace tour_test

void TestTour(const char* save_dir, const char* romfs) {
    if (save_dir && romfs)
        tour_test::Run(save_dir, romfs);
}
