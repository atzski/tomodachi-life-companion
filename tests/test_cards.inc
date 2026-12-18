// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. Package D: the cards, the sheet and the
// lists in motion, tick by tick through the module, on the real save and the user's game. What is
// checked is the shape of each motion (nothing jumps, a picture changes only while it is not seen);
// the curves themselves are in test_motion.inc. With `out`, the frames of a few motions are written
// there (outside the repository), to be put together and looked at.

namespace cards_test {

namespace mo = tlc::motion;

void TestFoodTurn() {
    // Turned back at any frame, both lists go on within 46 of where they are: less than one frame of
    // the curves (75).
    for (const bool to_foods : {true, false}) {
        for (int f = 0; f <= 10; ++f) {
            const int g = mo::FoodTurn(to_foods, f);
            const int foods = mo::At(to_foods ? mo::FoodOutFoods : mo::FoodInFoods, f);
            const int ranking = mo::At(to_foods ? mo::FoodOutRanking : mo::FoodInRanking, f);
            CHECK(std::abs(mo::At(to_foods ? mo::FoodInFoods : mo::FoodOutFoods, g) - foods) <= 46);
            CHECK(std::abs(mo::At(to_foods ? mo::FoodInRanking : mo::FoodOutRanking, g) - ranking) <= 46);
        }
        CHECK(mo::FoodTurn(to_foods, 10) == 0); // at rest: from the start
    }
}

// The module and its host on the user's files, one real tick at a time; the pictures are drawn on
// their own thread, as the host does: the ticks never wait for them.
struct Stage {
    using Steady = std::chrono::steady_clock;
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const EdenDsmodModuleExtensions* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    FakeHost host;
    void* inst = nullptr;
    std::mutex mutex; // the four below
    std::map<std::string, Received> pictures;
    std::set<std::string> asked;
    std::vector<std::string> queue; // the first one last
    bool stop = false;
    std::thread worker;
    std::map<std::string, Bytes> files;
    Steady::time_point next = Steady::now();
    std::filesystem::path out;

    Stage(const std::filesystem::path& dir, const std::filesystem::path& romfs, const char* out_dir) {
        if (out_dir)
            out = out_dir;
        host.UseRomfs(romfs);
        host.api.log = [](void*, std::uint32_t, const char*) {}; // from several threads here
        for (const char* name : {"Player.sav", "Mii.sav", "Map.sav"})
            files[name] = Slurp(dir / name);
        host.Put(files);
        inst = api->create(&host.api, "{}");
        eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH)->configure(inst, &host.save);
        EdenDsmodHostExtensions base{};
        base.struct_size = sizeof base;
        base.decode_astc = &EdenAstc;
        ext->configure(inst, &base);
        worker = std::thread{[this] {
            for (;;) {
                std::string name;
                {
                    std::scoped_lock lock{mutex};
                    if (stop)
                        return;
                    if (!queue.empty())
                        name = std::move(queue.back()), queue.pop_back();
                }
                Received pic;
                if (name.empty())
                    std::this_thread::sleep_for(std::chrono::milliseconds(2));
                else if (ext->load_image(inst, &host.api, name.c_str(), &pic, &Sink)) {
                    std::scoped_lock lock{mutex};
                    pictures[name] = std::move(pic);
                } else {
                    std::scoped_lock lock{mutex};
                    asked.erase(name); // again at the next tick
                }
            }
        }};
    }
    ~Stage() {
        {
            std::scoped_lock lock{mutex};
            stop = true;
        }
        worker.join();
        api->destroy(inst);
    }

    void Tick() {
        motion_test::WaitTick(next);
        host.ints.clear();
        host.texts.clear();
        host.floats.clear();
        api->sample(inst, &host.api);
    }
    bool late = false; // the host asks for nothing more
    void Load() { // what the page shows or prepares
        if (late)
            return;
        std::scoped_lock lock{mutex};
        for (const auto& name : ShownPictures(host))
            if (!name.empty() && asked.insert(name).second)
                queue.insert(queue.begin(), name);
    }
    bool Has(const std::string& name) {
        std::scoped_lock lock{mutex};
        return pictures.contains(name);
    }
    bool Act(const char* name, std::int64_t argument = 0) { return ext->on_action(inst, name, argument) != 0; }
    std::int64_t I(const std::string& name) { return host.ints[name]; }
    std::string T(const std::string& name) { return host.texts.contains(name) ? host.texts[name] : std::string{}; }

    // The key of a card without its epoch (module.cpp, EpochTag).
    std::string Plain(const std::string& name) { const auto key = T(name); return key.substr(0, key.find('#')); }

    template <class F>
    bool Until(int seconds, F done) {
        const auto end = Steady::now() + std::chrono::seconds(seconds);
        while (Steady::now() < end) {
            Tick();
            Load();
            if (done())
                return true;
        }
        return false;
    }
    // Ticks until `done`, each seen by `see`; for a few seconds at most. With a name and `out`, every
    // frame is written: what is published, and its time.
    template <class See, class Done>
    bool Watch(const char* name, See see, Done done) {
        const auto start = Steady::now();
        const bool write = name && !out.empty();
        for (int frame = 0; Steady::now() - start < std::chrono::seconds(4); ++frame) {
            Tick();
            if (write) {
                char file[64];
                std::snprintf(file, sizeof file, "strip_%s_%02d.txt", name, frame);
                std::ofstream f{out / file, std::ios::binary};
                f << "ms\t" << std::chrono::duration_cast<std::chrono::milliseconds>(Steady::now() - start).count() << '\n';
                for (const auto& [k, v] : host.ints)
                    f << k << '\t' << v << '\n';
                for (const auto& [k, v] : host.texts)
                    f << k << "\t\"" << v << '\n';
            }
            see();
            Load();
            if (done()) {
                if (write)
                    Save();
                return true;
            }
        }
        return false;
    }
    // The same island with a coin more or less (Player.Money), as the game would save it: true once shown.
    template <class See>
    bool NewSave(See see) {
        auto& player = files["Player.sav"];
        const std::uint32_t hash = tlc::Murmur3("Player.Money");
        std::uint8_t name[4];
        std::memcpy(name, &hash, 4);
        const auto at = std::ranges::search(player, name).begin();
        if (player.end() - at < 8)
            return false;
        at[4] ^= 1;
        host.Put(files);
        const auto generation = I("tlc.generation");
        return Until(12, [&] {
            see();
            return I("tlc.generation") != generation;
        });
    }
    void Save() { // the pictures of the page, as test_main.cpp names them
        std::scoped_lock lock{mutex};
        for (const auto& [key, pic] : pictures) {
            auto name = key;
            std::ranges::replace(name, ':', '_');
            std::ofstream f{out / (name + ".rgba"), std::ios::binary};
            f.write(reinterpret_cast<const char*>(&pic.w), 4).write(reinterpret_cast<const char*>(&pic.h), 4);
            f.write(reinterpret_cast<const char*>(pic.px.data()), std::streamsize(pic.px.size()));
        }
    }
    void Rest(int ticks = 30) {
        for (int i = 0; i < ticks; ++i)
            Tick(), Load();
    }
};

// Never goes the other way.
struct Slope {
    int way;
    std::optional<std::int64_t> last;
    void See(std::int64_t v) {
        CHECK(!last || (v - *last) * way >= 0);
        last = v;
    }
};
// A picture that changes only on a tick where its opacity is 0, whatever came before.
struct Swap {
    std::string key;
    int count = 0;
    void See(const std::string& now, std::int64_t alpha) {
        if (!key.empty() && !now.empty() && now != key) {
            CHECK(alpha == 0);
            ++count;
        }
        if (!now.empty())
            key = now;
    }
};
// The least a curve of n frames can last after an action (as switch_test::FramesMs).
auto Least(int n) {
    return std::chrono::milliseconds((n - 1) * 1000 / 60 - 9);
}

void TestItems(Stage& s) {
    s.host.page = "objets";
    s.Act("items_shelf", 0);
    CHECK(s.Until(10, [&] { return s.I("inv.count") >= 3 && s.I("inv.fx") == 255; }));
    s.Rest();
    const auto count = s.I("inv.count");
    const auto card_of = [&](std::int64_t i) { return "module:tlc:card:" + s.T("inv.t" + std::to_string(i)).substr(16); };

    // Open: the veil from the tap on, the card grows and comes once its picture is here.
    const auto opens = [&](const char* name, std::int64_t index) {
        CHECK(s.Act("item_open", index));
        Slope veil{1, {}}, card{1, {}}, scale{1, {}};
        int values = 0;
        CHECK(s.Watch(name, [&] {
            CHECK(s.I("inv.has_card") == 1 && s.I("inv.card_live") == 1 && s.I("inv.card_dx") == 0);
            CHECK(s.I("inv.card_fx") == s.I("inv.body_fx"));
            values += card.last != s.I("inv.card_fx");
            veil.See(s.I("inv.veil")), card.See(s.I("inv.card_fx")), scale.See(s.I("inv.card_s"));
        }, [&] { return s.I("inv.card_fx") == 255; }));
        CHECK(s.I("inv.veil") == 200 && s.I("inv.card_s") == 1000 && s.Plain("inv.card") == card_of(index));
        return values;
    };
    const int shown = opens("item_open", 0);
    s.Rest();
    CHECK(s.I("inv.left_fx") == 0 && s.T("inv.arrow_left").empty() && s.I("inv.right_fx") == 255);

    // The next one: the card and its veil stay, its thing goes left, the next comes from the right.
    const auto steps = [&](const char* name, int way, std::int64_t to) {
        CHECK(s.Act("item_step", way));
        Swap swap;
        bool out = false, in = false;
        CHECK(s.Watch(name, [&] {
            CHECK(s.I("inv.card_fx") == 255 && s.I("inv.veil") == 200 && s.I("inv.card_s") == 1000);
            const auto x = s.I("inv.card_dx") * way;
            swap.See(s.Plain("inv.card"), s.I("inv.body_fx"));
            CHECK(std::abs(x) <= 66 && (swap.count ? x >= 0 : x <= 0));
            out |= x < 0, in |= x > 0;
        }, [&] { return swap.count > 0 && s.I("inv.body_fx") == 255; }));
        CHECK(out && in && swap.count == 1 && s.I("inv.card_dx") == 0 && s.Plain("inv.card") == card_of(to));
    };
    steps("item_next", 1, 1);
    s.Rest();
    // A double step: the last one asked for in the end, nothing seen changing on the way.
    {
        CHECK(s.Act("item_step", 1));
        s.Tick();
        CHECK(s.Act("item_step", -1) && s.Act("item_step", 1));
        Swap swap;
        CHECK(s.Watch(nullptr, [&] { swap.See(s.Plain("inv.card"), s.I("inv.body_fx")); },
                      [&] { return s.Plain("inv.card") == card_of(2) && s.I("inv.body_fx") == 255; }));
        s.Rest();
        CHECK(s.Plain("inv.card") == card_of(2) && s.I("inv.card_dx") == 0);
    }
    steps(nullptr, -1, 1);
    s.Rest();
    // The end of the list: its arrow fades (6 frames), and is back at once with the step back.
    for (std::int64_t i = 2; i < count; ++i) {
        CHECK(s.Act("item_step", 1));
        if (i + 1 < count) {
            s.Rest(20);
            continue;
        }
        Slope right{-1, {}};
        int grey = 0;
        CHECK(s.Watch(nullptr, [&] {
            right.See(s.I("inv.right_fx"));
            grey += s.I("inv.right_fx") > 0 && s.I("inv.right_fx") < 255;
        }, [&] { return s.I("inv.right_fx") == 0; }));
        CHECK(grey >= 2 && s.T("inv.arrow_right").empty());
    }
    CHECK(!s.Act("item_step", 1) && s.Act("item_step", -1));
    s.Tick();
    CHECK(s.I("inv.right_fx") == 255 && !s.T("inv.arrow_right").empty());
    s.Rest();

    // Closed: the thing stays in the card until it has gone, and the taps reach the page meanwhile.
    const auto closes = [&](const char* name, auto close) {
        const auto key = s.Plain("inv.card");
        const auto start = Stage::Steady::now();
        CHECK(close());
        Slope card{-1, {}}, veil{-1, {}}, scale{-1, {}};
        int values = 0;
        std::int64_t last = 1000;
        CHECK(s.Watch(name, [&] {
            CHECK(s.I("inv.card_live") == 0);
            if (s.I("inv.has_card") == 0)
                return;
            values += card.last != s.I("inv.card_fx");
            card.See(s.I("inv.card_fx")), veil.See(s.I("inv.veil")), scale.See(last = s.I("inv.card_s"));
            CHECK(s.Plain("inv.card") == key || s.Plain("inv.card").empty());
        }, [&] { return s.I("inv.has_card") == 0; }));
        CHECK(Stage::Steady::now() - start >= Least(10) && last < 900);
        CHECK(s.Plain("inv.card").empty() && s.I("inv.card_fx") == 0 && s.I("inv.veil") == 0);
        return values;
    };
    const int gone = closes("item_close", [&] { return s.Act("item_close"); });
    std::printf("cards: %d opacities while a thing's card opens, %d while it closes\n", shown, gone);
    CHECK(shown >= 7 && gone >= 6);

    // Closed while it opens, opened again while it closes: from where it is.
    CHECK(s.Act("item_open", 1));
    CHECK(s.Until(2, [&] { return s.I("inv.card_fx") > 60; }));
    if (const auto seen = s.I("inv.card_fx"), dark = s.I("inv.veil"); seen < 255) {
        CHECK(s.Act("item_close"));
        s.Tick();
        CHECK(s.I("inv.card_fx") <= seen && s.I("inv.veil") <= dark);
    }
    const auto before = s.I("inv.card_fx");
    CHECK(s.Act("item_open", 1));
    Slope back{1, before};
    CHECK(s.Watch(nullptr, [&] { back.See(s.I("inv.card_fx")); }, [&] { return s.I("inv.card_fx") == 255; }));
    s.Rest();
    // Another thing while it closes: after it, never in its place.
    CHECK(s.Act("item_close"));
    s.Tick(), s.Tick();
    CHECK(s.Act("item_open", 0));
    Swap swap;
    CHECK(s.Watch(nullptr, [&] { swap.See(s.Plain("inv.card"), s.I("inv.card_fx")); },
                  [&] { return s.Plain("inv.card") == card_of(0) && s.I("inv.card_fx") == 255; }));
    CHECK(swap.count == 1);
    s.Rest();

    // Another order: the card leaves, the word changes at once, the things once they are gone.
    const auto first = s.T("inv.t0");
    std::vector<std::string> order;
    for (std::int64_t i = 0; i < count; ++i)
        order.push_back(s.T("inv.t" + std::to_string(i)));
    const auto sort = s.I("inv.sort");
    CHECK(s.Act("items_sort"));
    bool zero = false;
    CHECK(s.Watch("sort", [&] {
        CHECK(s.I("inv.sort") == sort + 1 && s.I("inv.card_live") == 0);
        std::vector<std::string> now;
        for (std::int64_t i = 0; i < count; ++i)
            now.push_back(s.T("inv.t" + std::to_string(i)));
        zero |= s.I("inv.fx") == 0;
        CHECK(now == order || zero);
    }, [&] { return zero && s.I("inv.fx") == 255; }));
    s.Rest();
    // Opened on the list that leaves: the card finds its thing in the new order.
    CHECK(s.Act("items_sort"));
    s.Tick();
    const auto asked = card_of(count - 1);
    CHECK(s.Act("item_open", count - 1));
    CHECK(s.Until(3, [&] { return s.I("inv.card_fx") == 255; }));
    CHECK(s.Plain("inv.card") == asked);

    // A new save with the same things keeps the card open.
    bool kept = true;
    CHECK(s.NewSave([&] { kept &= s.I("inv.has_card") == 1 && s.I("inv.card_fx") == 255 && s.Plain("inv.card") == asked; }));
    s.Rest();
    CHECK(kept && s.I("inv.card_live") == 1 && s.Plain("inv.card") == asked);
    // Another category: the card leaves with its curve. Another page: at once.
    closes(nullptr, [&] { return s.Act("items_shelf", 1); });
    CHECK(s.T("shelf1.src") == "module:tlc:shelf:1:on" && s.T("shelf0.src") == "module:tlc:shelf:0:off" && s.I("shelf1.s") == 1000);
    // Its icon is pressed (Button_CategoryIcon_00) and lights on the way, one at a time.
    CHECK(s.Act("items_shelf", 2));
    std::int64_t smallest = 1000;
    bool lit = false;
    CHECK(s.Watch("shelf", [&] {
        int on = 0;
        for (int k = 0; k < int(tlc::ItemsShelfCount); ++k)
            on += s.T("shelf" + std::to_string(k) + ".src").ends_with(":on");
        CHECK(on == 1 && s.I("shelf1.s") == 1000 && (!lit || s.T("shelf2.src").ends_with(":on")));
        lit |= s.T("shelf2.src").ends_with(":on");
        smallest = std::min(smallest, s.I("shelf2.s"));
    }, [&] { return lit && s.I("shelf2.s") == 1000 && s.I("inv.shelf") == 2 && s.I("inv.fx") == 255; }));
    CHECK(smallest < 1000);
    CHECK(s.Act("items_shelf", 0));
    CHECK(s.Until(3, [&] { return s.I("inv.count") == count && s.I("inv.fx") == 255; }));
    CHECK(s.Act("item_open", 0));
    CHECK(s.Until(3, [&] { return s.I("inv.card_fx") == 255; }));
    s.host.page = "ile";
    s.Tick();
    s.host.page = "objets";
    s.Tick();
    CHECK(s.I("inv.has_card") == 0 && s.I("inv.veil") == 0 && s.Plain("inv.card").empty());
}

void TestPlace(Stage& s) {
    s.host.page = "ile";
    const Bytes files[]{s.files["Player.sav"], s.files["Mii.sav"], s.files["Map.sav"]};
    const auto p = tlc::SaveContainer::Parse(files[0]), m = tlc::SaveContainer::Parse(files[1]),
               a = tlc::SaveContainer::Parse(files[2]);
    CHECK(p && m && a);
    if (!p || !m || !a)
        return;
    const auto island = tlc::DecodeIsland(&*p, &*m, &*a);
    CHECK(s.Until(60, [&] { return s.Has(s.T("tlc.map")); }));
    // The whole island on the widget, then one tap per kind of object until two have a card.
    s.host.views = {{"@view_zoom:terrain", 1}, {"@view_pan_x:terrain", 0}, {"@view_pan_y:terrain", 0}};
    s.Rest();
    std::vector<std::pair<std::int64_t, std::string>> taps;
    for (const auto& o : island.placed.value_or(std::vector<tlc::PlacedObject>{})) {
        if (taps.size() == 2)
            break;
        const auto x = std::int64_t((o.cell.x + 0.5) / tlc::MapWidth * 1200), y = std::int64_t((o.cell.y + 0.5) / tlc::MapHeight * 800);
        const auto tap = x << 32 | y;
        const bool resident = s.Act("map_tap", tap); // a card is not felt: the host is told no
        s.Tick();
        if (!resident && s.T("map.card_next").empty())
            continue;
        CHECK(resident == s.T("map.card_next").empty());
        const auto key = s.T("map.card_next");
        if (s.I("nav.tab") != 0 || key.empty()) { // a house
            s.host.page = "habitants";
            s.Rest(), s.Act("tab", 0);
            s.Until(2, [&] { return s.I("nav.tab") == 0; });
            s.host.page = "ile";
            s.Rest();
            continue;
        }
        s.Until(1, [&] { return s.Has(key); });
        if (s.Has(key) && (taps.empty() || taps[0].second != s.Plain("map.card_next")))
            taps.emplace_back(tap, s.Plain("map.card_next"));
        s.Act("place_close");
        s.Rest();
    }
    CHECK(!taps.empty());
    if (taps.empty())
        return;
    // The card and its veil together, once the picture is here.
    CHECK(!s.Act("map_tap", taps[0].first));
    Slope card{1, {}}, veil{1, {}}, scale{1, {}};
    CHECK(s.Watch("place_open", [&] {
        card.See(s.I("map.card_fx")), veil.See(s.I("map.veil")), scale.See(s.I("map.card_s"));
        CHECK(s.I("map.has_card") == s.I("map.card_live"));
        CHECK((s.I("map.card_fx") == 0) == (s.I("map.veil") == 0));
    }, [&] { return s.I("map.card_fx") == 255; }));
    CHECK(s.I("map.veil") == 200 && s.I("map.card_s") == 1000);
    s.Rest();
    const auto start = Stage::Steady::now();
    CHECK(s.Act("place_close"));
    Slope out{-1, {}}, dark{-1, {}};
    bool key_kept = true;
    CHECK(s.Watch("place_close", [&] {
        CHECK(s.I("map.card_live") == 0);
        out.See(s.I("map.card_fx")), dark.See(s.I("map.veil"));
        key_kept &= s.I("map.has_card") == 0 || s.Plain("map.card") == taps[0].second;
    }, [&] { return s.I("map.has_card") == 0; }));
    CHECK(Stage::Steady::now() - start >= Least(10) && key_kept && s.Plain("map.card").empty());
    // Another object while the card leaves: after it.
    if (taps.size() > 1) {
        CHECK(!s.Act("map_tap", taps[0].first) && s.Until(2, [&] { return s.I("map.card_fx") == 255; }));
        CHECK(s.Act("place_close"));
        s.Tick(), s.Tick();
        CHECK(!s.Act("map_tap", taps[1].first));
        Swap swap;
        CHECK(s.Watch(nullptr, [&] { swap.See(s.Plain("map.card"), s.I("map.card_fx")); },
                      [&] { return s.Plain("map.card") == taps[1].second && s.I("map.card_fx") == 255; }));
        CHECK(swap.count == 1);
    } else {
        CHECK(!s.Act("map_tap", taps[0].first) && s.Until(2, [&] { return s.I("map.card_fx") == 255; }));
    }
    // A new save: shut at once, its object may be gone.
    CHECK(s.NewSave([] {}));
    CHECK(s.I("map.has_card") == 0 && s.I("map.veil") == 0);
    // The wave and the host rest once nothing moves.
    s.Rest();
    const auto beat = s.I("ui.beat");
    for (int i = 0; i < 20; ++i) {
        s.Tick();
        CHECK(s.I("ui.beat") == beat);
    }
}

void TestSheet(Stage& s) {
    s.host.page = "habitants";
    CHECK(s.Until(5, [&] { return s.I("sel.open") == 1 && s.I("sel.fx") == 255; }));
    const auto residents = s.I("tlc.residents");
    CHECK(residents >= 2);
    if (residents < 2)
        return;
    CHECK(s.Act("resident_open", 0));
    CHECK(s.Until(3, [&] { return s.T("r0.row").find("row+") != std::string::npos && s.I("sel.fx") == 255; }));
    s.Rest();
    // From a sheet to another: the old one goes, the new one comes, each with its own pictures.
    const auto turns = [&](const char* name, std::int64_t to) {
        const auto old = s.T("sel.sheet");
        CHECK(s.Act("resident_open", to));
        Swap sheet;
        int first_dark = 0;
        CHECK(s.Watch(name, [&] {
            sheet.See(s.T("sel.sheet"), s.I("sel.fx"));
            CHECK(s.I("sel.open") == 1);
            first_dark += s.I("sel.fx") > 0 && s.I("sel.fx") < 255;
        }, [&] { return sheet.count == 1 && s.I("sel.fx") == 255; }));
        CHECK(first_dark >= 4 && s.T("sel.sheet") != old);
    };
    turns("sheet", 1);
    s.Rest();
    turns(nullptr, 0);
    s.Rest();
    // Another one asked for, then the first again while it leaves: back, never darker.
    const auto old = s.T("sel.sheet");
    const auto plain = [](const std::string& key) { return key.substr(0, key.find('#')); };
    CHECK(s.Act("resident_open", 1));
    if (s.Until(2, [&] { return s.I("sel.fx") < 255; }) && plain(s.T("sel.sheet")) == plain(old)) {
        CHECK(s.Act("resident_open", 0));
        CHECK(s.Until(2, [&] { return s.I("sel.fx") == 255; }));
        s.Rest();
        CHECK(plain(s.T("sel.sheet")) == plain(old));
    }

    // A third one asked for while the first leaves for the second, and the host is late with it: the first
    // comes back and waits, rather than nothing.
    if (residents > 2) {
        const auto shown = plain(s.T("sel.sheet"));
        CHECK(s.Act("resident_open", 1));
        CHECK(s.Until(2, [&] { return s.I("sel.fx") < 255; }));
        s.late = true;
        CHECK(s.Act("resident_open", 2));
        int back = 0;
        for (int i = 0; i < 40; ++i) {
            s.Tick();
            back += s.I("sel.fx") == 255;
        }
        CHECK(back >= 20 && plain(s.T("sel.sheet")) == shown);
        s.late = false;
        CHECK(s.Until(5, [&] { return plain(s.T("sel.sheet")) != shown && s.I("sel.fx") == 255; }));
        s.Rest();
        CHECK(s.T("r2.row").find("row+") != std::string::npos);
    }

    // The relations and the foods: one goes, then the other comes; the finger follows the one asked for.
    const auto foods = [&](const char* name, bool to) {
        CHECK(s.Act("sheet_switch"));
        Slope rank{to ? -1 : 1, {}}, food{to ? 1 : -1, {}};
        CHECK(s.Watch(name, [&] {
            CHECK(s.I("sel.relations") == !to && (s.I("sel.foods") == 1) == (s.I("sel.food_fx") > 0));
            CHECK(s.I("sel.rank_fx") == 0 || s.I("sel.food_fx") == 0);
            CHECK(s.I("sel.fx") == 255);
            rank.See(s.I("sel.rank_fx")), food.See(s.I("sel.food_fx"));
        }, [&] { return s.I(to ? "sel.food_fx" : "sel.rank_fx") == 255; }));
    };
    foods("foods", true);
    s.Rest();
    foods(nullptr, false);
    s.Rest();

    // The balloon of a piece: it grows from its foot, then goes; another piece's takes its place.
    const auto m = tlc::SaveContainer::Parse(s.files["Mii.sav"]);
    const auto p = tlc::SaveContainer::Parse(s.files["Player.sav"]), a = tlc::SaveContainer::Parse(s.files["Map.sav"]);
    if (!m || !p || !a)
        return;
    const auto all = tlc::DecodeIsland(&*p, &*m, &*a).residents.value_or(std::vector<tlc::Resident>{});
    std::size_t who = 0, worn = 0;
    for (std::size_t i = 0; i < all.size(); ++i)
        if (const auto n = all[i].outfit ? std::min(all[i].outfit->size(), tlc::OutfitIconMax) : 0; n > worn)
            who = i, worn = n;
    CHECK(worn > 0);
    if (worn == 0)
        return;
    s.Act("resident_open", std::int64_t(who));
    CHECK(s.Until(3, [&] { return s.T("r" + std::to_string(who) + ".row").find("row+") != std::string::npos; }));
    // The sheet itself too: it may be drawn again, under another epoch.
    CHECK(s.Until(5, [&] { return s.I("sel.slot") == std::int64_t(all[who].slot) && s.I("sel.fx") == 255; }));
    s.Rest();
    const auto tap = [&](std::size_t k) {
        const auto at = tlc::OutfitIconRect(worn, k);
        return s.Act("sheet_piece", std::int64_t(at.x + at.side / 2 - tlc::PieceZoneLeft) << 32 |
                                        std::int64_t(at.y + at.side / 2 - tlc::PieceZoneTop));
    };
    CHECK(tap(0));
    Slope grow{1, {}};
    CHECK(s.Watch("piece_open", [&] {
        if (s.I("sel.has_piece"))
            grow.See(s.I("sel.piece_s"));
        CHECK(s.I("sel.piece_fx") == 0 || s.I("sel.piece_fx") == 255);
    }, [&] { return s.I("sel.has_piece") == 1 && s.I("sel.piece_s") == 1000; }));
    s.Rest();
    if (worn > 1) {
        const auto key = s.T("sel.piece");
        CHECK(tap(1));
        CHECK(s.Watch(nullptr, [&] { CHECK(s.I("sel.piece_fx") == 255); }, // never a hole between the two
                      [&] { return s.T("sel.piece") != key && s.I("sel.piece_s") == 1000; }));
        CHECK(tap(0));
        s.Rest();
    }
    const auto key = s.T("sel.piece");
    CHECK(tap(0)); // the same one: it closes
    Slope leave{-1, {}};
    int sizes = 0;
    CHECK(s.Watch("piece_close", [&] {
        if (s.I("sel.has_piece") == 0)
            return;
        sizes += leave.last != s.I("sel.piece_s");
        leave.See(s.I("sel.piece_s"));
        CHECK(s.T("sel.piece") == key);
    }, [&] { return s.I("sel.has_piece") == 0; }));
    CHECK(sizes >= 5 && s.T("sel.piece").empty());
}

} // namespace cards_test

void TestCards(const char* save_dir, const char* romfs, const char* out) {
    cards_test::TestFoodTurn();
    if (!save_dir || !romfs)
        return;
    cards_test::Stage stage{save_dir, romfs, out};
    stage.host.page = "ile";
    CHECK(stage.Until(15, [&] { return stage.I("ui.ready") == 1 && stage.I("tlc.residents") > 0; }));
    stage.Rest();
    cards_test::TestPlace(stage);
    cards_test::TestItems(stage);
    cards_test::TestSheet(stage);
}
