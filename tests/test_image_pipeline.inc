// SPDX-License-Identifier: GPL-3.0-or-later
// The way pictures reach the screen: keys of the previous snapshot, and the host's one queue of
// pictures (eden-duo mod_module_services.cpp: a FIFO, one worker, nothing dropped), played here by
// QueueHost to check that the graph of relations follows the resident in the middle.

// The host's queue, as GetModuleImage and StartModuleAssetWorker do it: only pictures of widgets
// on screen are asked for, a key at most once at a time, one picture drawn after the other, in
// the order asked; a failed key is asked again later, never after five failures.
struct QueueHost {
    std::vector<std::string> queue;          // oldest first
    std::map<std::string, bool> pending, cache; // as sets
    std::map<std::string, int> failures;
    int loads = 0;

    void Ask(const std::vector<std::string>& names) {
        for (const auto& name : names) {
            if (name.empty() || cache.contains(name) || pending.contains(name) || failures[name] >= 5)
                continue;
            pending[name] = true;
            queue.push_back(name);
        }
    }
    // One picture, the oldest asked for.
    void Work(const EdenDsmodModuleExtensions& ext, void* inst, FakeHost& host) {
        if (queue.empty())
            return;
        const auto name = queue.front();
        queue.erase(queue.begin());
        pending.erase(name);
        Received pic;
        ++loads;
        if (ext.load_image(inst, &host.api, name.c_str(), &pic, &Sink))
            cache[name] = true;
        else
            ++failures[name];
    }
};

void TestImagePipeline(const char* save_dir, const char* romfs) {
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    const auto* save = eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH);
    CHECK(api && ext && save);
    if (!api || !ext || !save)
        return;
    const auto lines = [](FakeHost& host, std::string_view part) {
        return std::ranges::count_if(host.log, [&](const std::string& l) { return l.find(part) != std::string::npos; });
    };

    // A key of the previous snapshot still gives its picture after a new save; one older does not.
    {
        FakeHost host;
        if (romfs)
            host.UseRomfs(romfs);
        void* inst = api->create(&host.api, "{}");
        save->configure(inst, &host.save);
        // The island's title and money: a picture whose key changes with the money.
        const auto money = [&] {
            return host.texts.contains("tlc.title") ? host.texts["tlc.title"] : host.texts["tlc.heading"];
        };
        host.Put(SyntheticSave(1100));
        CHECK(TickUntil(*api, inst, host, 8, [&] { return host.ints["tlc.ready"] == 1; }));
        const auto first = money();
        host.Put(SyntheticSave(2200));
        CHECK(TickUntil(*api, inst, host, 8, [&] { return money() != first; }));
        const auto second = money();
        CHECK(first.starts_with("module:tlc:") && second.starts_with("module:tlc:") && first != second);
        CHECK(lines(host, "TLC snapshot revision") >= 2);
        Received pic;
        const bool old = ext->load_image(inst, &host.api, first.c_str(), &pic, &Sink);
        CHECK(old == (romfs != nullptr)); // without the game's files nothing is drawn, but it is known
        const auto kind = first.substr(11, first.find(':', 11) - 11);
        CHECK(lines(host, "TLC image " + kind + " " + first.substr(first.size() - 8)) == 1);
        CHECK(lines(host, "asked=1 current=0") == 1);
        CHECK(lines(host, "Alpha") == 0 && lines(host, "Test") == 0); // no name in these lines
        host.Put(SyntheticSave(3300));
        CHECK(TickUntil(*api, inst, host, 8, [&] { return money() != second; }));
        CHECK(!ext->load_image(inst, &host.api, first.c_str(), &pic, &Sink)); // two saves ago
        CHECK(ext->load_image(inst, &host.api, second.c_str(), &pic, &Sink) == (romfs != nullptr));
        CHECK(lines(host, "asked=1 current=0") == 2);
        api->destroy(inst);
    }
    if (!romfs)
        return;

    // The relations page after the page of things: the host's queue is full of pictures of things.
    // Once the graphs drawn in advance have arrived, a row's neighbour shows its own graph at once.
    FakeHost host;
    host.UseRomfs(romfs);
    if (save_dir) {
        const std::filesystem::path dir{save_dir};
        host.Put({{"Player.sav", Slurp(dir / "Player.sav")}, {"Mii.sav", Slurp(dir / "Mii.sav")}, {"Map.sav", Slurp(dir / "Map.sav")}});
    } else {
        host.Put(SyntheticSave(4400));
    }
    void* inst = api->create(&host.api, "{}");
    save->configure(inst, &host.save);
    EdenDsmodHostExtensions base{};
    base.struct_size = sizeof base;
    base.decode_astc = &EdenAstc;
    ext->configure(inst, &base);
    QueueHost queue;
    std::string shown; // the graph widget keeps its last picture while the next one waits (src_hold)
    const auto frame = [&](bool work) {
        host.ints.clear();
        host.texts.clear();
        host.floats.clear();
        api->sample(inst, &host.api);
        queue.Ask(ShownPictures(host));
        if (host.page == "relations" && queue.cache.contains(host.texts["rel.graph"]))
            shown = host.texts["rel.graph"];
        if (work)
            queue.Work(*ext, inst, host);
    };
    CHECK(TickUntil(*api, inst, host, 10, [&] { return host.ints["tlc.ready"] == 1; }));
    for (int i = 0; i < 600 && host.ints["ui.ready"] == 0; ++i)
        frame(true);
    CHECK(host.ints["ui.ready"] == 1);
    const auto residents = host.ints["tlc.residents"];
    CHECK(residents >= 2);

    host.page = "objets";
    for (int i = 0; i < 8; ++i) // a few pictures of things drawn, many more still asked for
        frame(true);
    const auto stale = queue.queue.size();
    host.page = "relations";
    int waited = 0;
    for (; waited < 400 && (host.texts["rel.graph"].empty() || shown != host.texts["rel.graph"]); ++waited)
        frame(true);
    CHECK(!shown.empty() && shown == host.texts["rel.graph"]);
    std::printf("image queue: %zu stale pictures, the first graph after %d pictures\n", stale, waited);

    // Waits for the queue to empty: the graphs in advance arrive one after the other.
    const auto settle = [&] {
        for (int i = 0; i < 400; ++i) {
            frame(true);
            if (queue.queue.empty() && host.ints["rel.ahead"] > 0) {
                frame(false); // rel.ahead may open one more
                if (queue.queue.empty())
                    return true;
            }
        }
        return false;
    };
    std::size_t at_once = 0, moves = 0;
    const auto move = [&](std::int64_t to) {
        CHECK(settle());
        std::size_t ahead_loaded = 0;
        for (std::int64_t j = 0; j < host.ints["rel.ahead"]; ++j)
            ahead_loaded += queue.cache.contains(host.texts["rel.g" + std::to_string(j)]);
        CHECK(ahead_loaded == std::size_t(host.ints["rel.ahead"]));
        const auto before = host.texts["rel.graph"];
        const auto loads = queue.loads;
        CHECK(ext->on_action(inst, "rel_focus", to));
        // The old web leaves first; the new one is there at once then, without a picture drawn for it.
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(2);
        do {
            frame(false);
            CHECK(host.texts["rel.graph"] == before || host.ints["rel.web_fx"] == 0);
        } while (host.texts["rel.graph"] == before && std::chrono::steady_clock::now() < end);
        ++moves;
        CHECK(host.texts["rel.graph"] != before);
        if (shown == host.texts["rel.graph"] && queue.loads == loads)
            ++at_once;
    };
    for (std::int64_t i = 1; i < residents; ++i) // down the list, one row at a time
        move(i);
    move(residents - 2); // and one up
    CHECK(at_once == moves);
    std::printf("image queue: %zu of %zu relation graphs shown at once, %d pictures drawn in all\n", at_once,
                moves, queue.loads);
    CHECK(lines(host, "TLC image graph") > 0);
    api->destroy(inst);
}
