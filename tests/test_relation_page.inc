// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. The page of relations through the module, on
// a real save: every tick of its motions must be one frame of the curves, whatever the PC's pace; and
// the model of the host (HostScreen) must end on the web that is published.

namespace relation_page {

namespace mo = tlc::motion;
using tlc::RelationNode;

std::int64_t Packed(double x, double y) {
    return std::int64_t(std::lround(x)) << 32 | (std::int64_t(std::lround(y)) & 0xFFFFFFFF);
}

// The page only, with a tenth of the wave: what changes at every tick, without slowing the ticks here.
std::vector<motion_test::LayoutWidget> Widgets() {
    auto out = motion_test::Layout;
    std::erase_if(out, [](const auto& w) { return w.page != "relations"; });
    for (auto& w : out)
        if (w.id.starts_with("bg.edge"))
            w.repeat = 31;
    return out;
}

struct Session {
    const EdenDsmodModuleApi* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const EdenDsmodModuleExtensions* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    FakeHost host;
    void* inst = nullptr;
    std::set<std::string> pictures;
    bool no_graphs = false; // the host is late with the webs, but for this one
    std::string only;
    motion_test::HostScreen screen{Widgets()};
    std::chrono::steady_clock::time_point next = std::chrono::steady_clock::now(), start = next;
    std::string graph;     // the last tick's
    bool turned = false;   // it has changed at this tick
    std::int64_t generation = 0;
    bool saved = false;    // a new save, and the web has not changed since
    int beats = 0;
    std::int64_t beat = 0, card_fx = 0, hero_x = -1;
    int moved = 0; // ticks at which the card or the two faces have moved
    std::chrono::steady_clock::time_point beaten = start, last = start;
    // The module reads its clock somewhere between `asked` and the end of sample(): the widest the PC has left between
    // two ticks since it was last put back to 0, and the time that has passed at least since the tick before.
    std::chrono::steady_clock::time_point asked = start;
    std::chrono::steady_clock::duration widest{};

    Session(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
        host.UseRomfs(romfs);
        host.Put({{"Player.sav", Slurp(dir / "Player.sav")}, {"Mii.sav", Slurp(dir / "Mii.sav")}, {"Map.sav", Slurp(dir / "Map.sav")}});
        inst = api->create(&host.api, "{}");
        eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH)->configure(inst, &host.save);
        EdenDsmodHostExtensions base{};
        base.struct_size = sizeof base;
        base.decode_astc = &EdenAstc;
        ext->configure(inst, &base);
        screen.here.emplace();
    }
    ~Session() { api->destroy(inst); }

    bool Act(const char* action, std::int64_t argument) { return ext->on_action(inst, action, argument); }
    std::int64_t I(const char* name) { return host.ints[name]; }
    void Load() {
        for (const auto& name : ShownPictures(host)) {
            Received pic;
            if (name.empty() || pictures.contains(name) || (no_graphs && name != only && name.starts_with("module:tlc:graph:")))
                continue;
            if (ext->load_image(inst, &host.api, name.c_str(), &pic, &Sink))
                pictures.insert(name), screen.Land(name);
        }
    }
    void Tick() {
        next = std::max(next, asked); // a PC that comes late: one frame at least before the next tick all the same
        motion_test::WaitTick(next);
        host.ints.clear();
        host.texts.clear();
        host.floats.clear();
        const auto before = std::exchange(asked, std::chrono::steady_clock::now());
        api->sample(inst, &host.api);
        widest = std::max(widest, std::chrono::steady_clock::now() - before);
        screen.Draw(host.page, host.ints, host.texts,
                    std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        // The host draws what moves only if it is kept awake: a beat in the 153 ms before, as Beats asks
        // (and the time the PC took before this tick).
        const auto at = std::chrono::steady_clock::now();
        if (I("ui.beat") != beat)
            ++beats, beaten = at;
        beat = I("ui.beat");
        const auto fx = I("rel.fx"), x = I("rel.h0") ? I("rel.h0x") : -1;
        if (fx != card_fx || (x != hero_x && x >= 0 && hero_x >= 0)) {
            ++moved;
            CHECK(at - beaten <= std::chrono::milliseconds(153) + (at - last));
        }
        card_fx = fx, hero_x = x, last = at;
        // The web never changes while any of it can be seen; but once after a new save, when the host has its picture.
        const auto& now = host.texts["rel.graph"];
        turned = now != graph;
        saved |= std::exchange(generation, I("tlc.generation")) != I("tlc.generation");
        if (!saved && host.page == "relations" && !graph.empty() && !now.empty() && now != graph)
            CHECK(I("rel.web_fx") == 0);
        saved &= !turned;
        graph = now;
    }
    // So many ticks in the middle of a motion that lasts `frames`: `wanted`, or all that a busy PC had the time for.
    bool Enough(std::size_t seen, std::size_t wanted, int frames) const {
        const auto time = std::chrono::microseconds(mo::FrameStart(frames));
        return seen >= std::min(wanted, std::size_t(std::max<std::int64_t>(0, time / std::max(widest, decltype(widest){1}) - 1)));
    }
    template <class F>
    bool Until(F done, int seconds = 5, bool load = true) {
        const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
        while (std::chrono::steady_clock::now() < end) {
            Tick();
            if (load)
                Load();
            if (done())
                return true;
        }
        return false;
    }
    // Nothing moves, nothing is awaited: the screen shows what is published.
    bool Rest(std::int64_t down) {
        int steady = 0;
        const bool still = Until([&] {
            const bool now = I("rel.web_fx") == 255 && I("rel.web_dy") == down && I("rel.h0") == 0 && I("rel.ahead") > 0 &&
                   (I("rel.has_pair") == 0 || I("rel.fx") == 255) && std::ranges::all_of(ShownPictures(host), [&](const auto& n) {
                       return n.empty() || pictures.contains(n);
                   });
            steady = now ? steady + 1 : 0;
            return steady == 8; // the last pictures have settled, another change would have begun
        });
        const auto shown = screen.Shown("graph");
        CHECK(shown && shown->key == host.texts["rel.graph"] && shown->tint == 255);
        return still;
    }
};

void Run(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
    tlc::Island island;
    {
        const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
        const auto p = tlc::SaveContainer::Parse(files[0]), m = tlc::SaveContainer::Parse(files[1]), a = tlc::SaveContainer::Parse(files[2]);
        if (p && m && a)
            island = tlc::DecodeIsland(&*p, &*m, &*a);
    }
    CHECK(island.residents && island.residents->size() > 1);
    if (!island.residents)
        return;
    const auto& residents = *island.residents;
    const std::size_t count = residents.size();
    std::vector<std::vector<std::size_t>> ties(count); // indices, as `around`
    std::vector<tlc::RelationLayout> layouts;
    for (std::size_t i = 0; i < count; ++i) {
        for (const auto k : tlc::ShownBonds(island, residents[i]))
            ties[i].push_back(std::size_t(std::ranges::find(residents, (*residents[i].bonds)[k].slot, &tlc::Resident::slot) - residents.begin()));
        layouts.push_back(tlc::LayOutRelations(ties[i].size()));
    }
    const auto place = [&](std::size_t of, std::size_t in) { // of's place in in's web
        const auto it = std::ranges::find(ties[in], of);
        return it == ties[in].end() ? SIZE_MAX : std::size_t(it - ties[in].begin());
    };
    // Someone with two people around at least, the first of whom has a tie back and someone else.
    std::size_t a = SIZE_MAX, b = SIZE_MAX, far_from = SIZE_MAX, far_to = SIZE_MAX;
    for (std::size_t i = 0; i < count; ++i) {
        if (a == SIZE_MAX && ties[i].size() >= 2)
            for (const auto j : ties[i])
                if (b == SIZE_MAX && place(i, j) != SIZE_MAX && ties[j].size() >= 2)
                    a = i, b = j;
        for (std::size_t j = 0; j < count; ++j)
            if (i != j && place(j, i) == SIZE_MAX)
                far_from = i, far_to = j;
    }
    CHECK(a != SIZE_MAX);
    if (a == SIZE_MAX)
        return;
    const std::size_t in_a = place(b, a), in_b = place(a, b), other = in_a == 0 ? 1 : 0;

    Session s{dir, romfs};
    auto& host = s.host;
    CHECK(s.Until([&] { return s.I("ui.ready") == 1 && s.I("tlc.residents") > 0; }, 15));
    // The page opens: its web comes in, it does not pop.
    host.page = "relations";
    CHECK(s.Act("rel_focus", std::int64_t(a)));
    std::size_t entering = 0;
    std::int64_t before = 0;
    auto hidden = std::chrono::steady_clock::now(); // the last tick that shows nothing of it
    constexpr int Inside = int(std::ranges::count_if(mo::GraphIn, [](int v) { return v > 0 && v < 255; }));
    CHECK(s.Until([&] {
        CHECK(s.I("rel.web_fx") >= before);
        before = s.I("rel.web_fx");
        entering += before > 0 && before < 255;
        if (before == 0) { // drawing takes longer than the motion here: not during it
            hidden = std::chrono::steady_clock::now(), s.widest = {};
            s.Load();
        }
        return before == 255;
    }, 15, false));
    // Whatever the pace of the PC: all there no sooner than the curve says, and seen on the way as often as it could be.
    static_assert(Inside >= 6);
    CHECK(std::chrono::steady_clock::now() - hidden >= std::chrono::microseconds(mo::FrameStart(Inside)));
    CHECK(s.Enough(entering, 3, Inside));
    constexpr int Down = tlc::DockedRise, Half = tlc::RelationFaceSide / 2;
    CHECK(s.Rest(Down));
    const auto tap = [&](const RelationNode& n) { return s.Act("rel_tap", Packed(n.x, n.y + double(s.I("rel.web_dy")))); };
    const auto row_on = [&](std::size_t i) {
        return host.texts["r" + std::to_string(i) + ".row"].find("row+") != std::string::npos;
    };
    const auto rise = [](int frame) { return int(std::lround(Down * mo::At(tlc::RelationRise, frame) / 1000.0)); };

    // Open: the ring answers at the next tick, then the card and the web move together, one frame a tick.
    const auto ring_at = [&](const RelationNode& n) {
        return s.I("rel.has_sel") == 1 && s.I("rel.sel_x") + Half == std::lround(n.x) &&
               s.I("rel.sel_y") + Half == std::lround(n.y) + s.I("rel.web_dy");
    };
    CHECK(tap(layouts[a].around[in_a]));
    s.Tick();
    CHECK(ring_at(layouts[a].around[in_a]) && s.I("rel.sel_fx") == 255 && s.pictures.contains(host.texts["rel.sel"]));
    std::set<int> seen;
    const auto opening = [&] {
        CHECK(ring_at(layouts[a].around[in_a]) && s.I("rel.web_fx") == 255);
        if (s.I("rel.has_pair") == 0)
            return false;
        bool one = false;
        for (int f = 0; f <= 8 && !one; ++f)
            if (s.I("rel.fx") == mo::PairIn[std::size_t(f)] && s.I("rel.pair_s") == mo::PairInScale[std::size_t(f)] &&
                s.I("rel.web_dy") == Down - rise(f))
                one = true, seen.insert(f);
        CHECK(one && s.I("rel.pair_live") == 1 && s.I("rel.pair_dy") == 0);
        return s.I("rel.fx") == 255;
    };
    s.widest = {};
    CHECK(s.Until(opening, 5, false) && s.Enough(seen.size(), 3, mo::Last(mo::PairIn)));
    CHECK(s.Rest(0));
    const auto first_card = host.texts["rel.pair"];

    // Another face: the ring at once; the card leaves, changes once gone, comes back; the web stays up.
    CHECK(tap(layouts[a].around[other]));
    s.Tick();
    std::string card = first_card;
    before = 255;
    // A PC that comes late finds the first card already gone, and the other one at its start.
    CHECK(ring_at(layouts[a].around[other]) && (s.I("rel.pair_live") == 0 || host.texts["rel.pair"] != first_card));
    const auto change = [&] {
        CHECK(s.I("rel.web_dy") == 0);
        if (const auto now = host.texts["rel.pair"]; !now.empty() && now != card) {
            CHECK(s.I("rel.fx") == 0 && card == first_card);
            card = now;
            before = 0;
        }
        CHECK(card == first_card ? s.I("rel.fx") <= before : s.I("rel.fx") >= before);
        before = s.I("rel.fx");
        return card != first_card && before == 255;
    };
    change();
    CHECK(s.Until(change));

    // The field: the card takes no more taps, leaves, and the web goes down.
    CHECK(s.Act("rel_tap", Packed(2, 2)));
    s.widest = {};
    s.Tick();
    CHECK(s.I("rel.pair_live") == 0 && s.I("rel.fx") < 255 && !s.Act("rel_pair", 0));
    // Still there while it leaves, if the PC came back in time for that.
    CHECK(s.I("rel.has_pair") == 1 ? s.I("rel.fx") > 0 : s.I("rel.fx") == 0 && s.widest >= std::chrono::microseconds(mo::FrameStart(mo::Last(mo::PairOut) - 1)));
    before = 255;
    CHECK(s.Until([&] {
        CHECK(s.I("rel.fx") <= before && s.I("rel.sel_fx") <= before);
        before = s.I("rel.fx");
        bool one = false;
        for (int f = 0; f <= 8; ++f)
            one |= s.I("rel.web_dy") == rise(f);
        CHECK(one);
        return s.I("rel.web_dy") == Down;
    }));
    CHECK(s.I("rel.has_pair") == 0 && s.I("rel.has_sel") == 0);
    CHECK(s.Rest(Down));

    // A glide from `from` to `to`: each tick is one frame, its two ends are the two webs.
    const auto glide = [&](std::size_t from, std::size_t to, int down) {
        const auto &old = layouts[from], &now = layouts[to];
        const auto out = old.around[place(to, from)];
        const auto back = place(from, to);
        std::set<int> frames;
        const auto old_graph = s.graph;
        s.widest = {};
        const bool ended = s.Until([&] {
            CHECK(row_on(to));
            if (s.I("rel.h0") == 0)
                return true;
            CHECK(s.I("rel.h1") == (back != SIZE_MAX));
            const auto is = [&](const char* face, const RelationNode& p, const RelationNode& q, int f) {
                const double part = mo::Glide[std::size_t(f)] / 1000.0;
                const auto at = [&](const char* what) { return s.I((std::string("rel.") + face + what).c_str()); };
                return std::abs(double(at("x") + Half) - (p.x + (q.x - p.x) * part)) <= .51 &&
                       std::abs(double(at("y") + Half) - (p.y + down + (q.y + Down - p.y - down) * part)) <= .51 &&
                       std::abs(double(at("s")) - 1000 * (p.diameter + (q.diameter - p.diameter) * part) / q.diameter) <= .51;
            };
            bool one = false;
            for (int f = 0; f <= 20 && !one; ++f)
                one = is("h0", out, now.middle, f) && (back == SIZE_MAX || is("h1", old.middle, now.around[back], f)) &&
                      s.I("rel.web_fx") == (f < 5 ? mo::PosOut[std::size_t(f)] : s.turned ? 0 : mo::NameIn[std::size_t(f)]) &&
                      (host.texts["rel.graph"] == old_graph) == (f < 5) && s.I("rel.web_dy") == (f < 5 ? down : Down) &&
                      (frames.insert(f), true);
            CHECK(one);
            return false;
        }, 5, false);
        CHECK(ended && s.I("rel.web_fx") == 255 && s.graph != old_graph && s.Enough(frames.size(), 5, mo::Last(mo::Glide))); // 20 here, fewer on a busy PC
        return frames.size();
    };
    // By its face, twice in a row; by a row of the list; by the card.
    CHECK(tap(layouts[a].around[in_a]) && tap(layouts[a].around[in_a]));
    const auto by_face = glide(a, b, Down);
    CHECK(s.Rest(Down));
    CHECK(s.Act("rel_focus", std::int64_t(a)));
    const auto by_list = glide(b, a, Down);
    CHECK(s.Rest(Down));
    CHECK(tap(layouts[a].around[in_a]) && s.Until([&] { return s.I("rel.fx") == 255; }) && s.Rest(0));
    CHECK(s.Act("rel_pair", Packed(20, 20)));
    const auto by_card = glide(a, b, 0);
    CHECK(s.Rest(Down));
    CHECK(s.moved >= std::min(20, int(by_face + by_list + by_card) / 2)); // the beats were looked at on the way
    std::printf("real recentres: %zu, %zu and %zu of 21 frames shown\n", by_face, by_list, by_card);

    // Someone without a tie: the web leaves, then comes back, alone.
    if (far_from != SIZE_MAX) {
        CHECK(s.Act("rel_focus", std::int64_t(far_from)));
        s.Tick();
        CHECK(s.Rest(Down) && s.Act("rel_focus", std::int64_t(far_to)));
        const auto old_graph = s.graph;
        CHECK(s.Until([&] {
            const auto fx = s.I("rel.web_fx");
            CHECK(s.I("rel.h0") == 0 && row_on(far_to));
            CHECK(std::ranges::any_of(s.graph == old_graph ? mo::Curve{mo::GraphOut} : mo::Curve{mo::GraphIn}, [&](int v) { return v == fx; }));
            return s.graph != old_graph && fx == 255;
        }));
    } else {
        std::puts("real recentres: everyone knows everyone, no change without a glide");
    }

    // A tap during a glide, where a face will be: it is read once the new web is there.
    CHECK(s.Act("rel_focus", std::int64_t(a)));
    s.Tick();
    CHECK(s.Rest(Down) && s.Act("rel_focus", std::int64_t(b)));
    CHECK(s.Until([&] { return s.I("rel.h0") == 1 && s.I("rel.web_fx") == 0; }));
    const auto target = layouts[b].around[in_b];
    CHECK(s.Act("rel_tap", Packed(2, 2)) && s.Act("rel_tap", Packed(target.x, target.y + Down))); // the last one counts
    CHECK(s.Until([&] { return s.I("rel.has_sel") == 1; }) && ring_at(target) && row_on(b));
    CHECK(s.Until([&] { return s.I("rel.fx") == 255; }) && s.Rest(0));

    // Another page in the middle of a glide: back here, the new web, at rest.
    CHECK(s.Act("rel_tap", Packed(2, 2)) && s.Rest(Down) && s.Act("rel_focus", std::int64_t(a)));
    CHECK(s.Until([&] { return s.I("rel.h0") == 1; }));
    host.page = "ile";
    s.Tick();
    s.Tick();
    s.graph.clear();
    host.page = "relations";
    s.Tick();
    CHECK(s.I("rel.h0") == 0 && s.I("rel.web_fx") == s.I("ui.fx") && s.I("rel.web_dy") == Down && row_on(a));
    CHECK(s.Until([&] { return s.I("ui.fx") == 255; }) && s.Rest(Down));

    // Two rows in a row: the last one takes the middle in the end.
    CHECK(s.Act("rel_focus", std::int64_t(b)));
    s.Tick();
    const std::size_t last = [&] {
        for (std::size_t i = 0; i < count; ++i)
            if (i != a && i != b)
                return i;
        return a;
    }();
    CHECK(s.Act("rel_focus", std::int64_t(last)));
    s.Tick();
    CHECK(row_on(last) && s.Rest(Down));
    const auto end_graph = s.graph;
    CHECK(s.Act("rel_focus", std::int64_t(a)));
    s.Tick();
    CHECK(s.Rest(Down) && s.graph != end_graph);

    // A new save in the middle of a glide: it ends at once, on the new island.
    const auto generation = s.I("tlc.generation");
    host.Put(SyntheticSave(1200));
    bool to_b = false;
    CHECK(s.Until([&] {
        if (s.I("tlc.generation") != generation)
            return true;
        if (s.I("rel.h0") == 0)
            CHECK(s.Act("rel_focus", std::int64_t((to_b = !to_b) ? b : a)));
        return false;
    }, 20));
    CHECK(s.I("rel.h0") == 0 && s.I("rel.has_pair") == 0);
    CHECK(s.Until([&] { return s.I("rel.web_fx") == 255 && s.I("rel.h0") == 0; }));

    if (last != a) { // who is in the middle of the first island only, its card open
        Session elsewhere{dir, romfs};
        CHECK(elsewhere.Until([&] { return elsewhere.I("ui.ready") == 1 && elsewhere.I("tlc.residents") > 0; }, 15));
        elsewhere.host.page = "relations";
        // A tap during a glide, then a row: the tap was for the web that is not shown after all.
        CHECK(elsewhere.Act("rel_focus", std::int64_t(b)));
        CHECK(elsewhere.Until([&] { return elsewhere.I("rel.web_fx") == 255; }, 15) && elsewhere.Rest(Down));
        CHECK(elsewhere.Act("rel_focus", std::int64_t(a)));
        CHECK(elsewhere.Until([&] { return elsewhere.I("rel.h0") == 1 && elsewhere.I("rel.web_fx") == 0; }));
        CHECK(elsewhere.Act("rel_tap", Packed(layouts[last].middle.x, layouts[last].middle.y + Down)));
        CHECK(elsewhere.Act("rel_focus", std::int64_t(last)));
        CHECK(elsewhere.Rest(Down) && elsewhere.I("nav.tab") == 2 && elsewhere.I("rel.has_pair") == 0);
        const auto synthetic = [] { // the slots of the island to come
            const auto files = SyntheticSave(1200);
            const auto p = tlc::SaveContainer::Parse(files.at("Player.sav")), m = tlc::SaveContainer::Parse(files.at("Mii.sav")),
                       c = tlc::SaveContainer::Parse(files.at("Map.sav"));
            return p && m && c ? tlc::DecodeIsland(&*p, &*m, &*c).residents.value_or(std::vector<tlc::Resident>{})
                               : std::vector<tlc::Resident>{};
        }();
        std::size_t gone = SIZE_MAX;
        for (std::size_t i = 0; i < count; ++i)
            if (!ties[i].empty() && std::ranges::find(synthetic, residents[i].slot, &tlc::Resident::slot) == synthetic.end())
                gone = i;
        CHECK(gone != SIZE_MAX);
        if (gone != SIZE_MAX) {
            CHECK(elsewhere.Act("rel_focus", std::int64_t(gone)));
            elsewhere.Tick();
            CHECK(elsewhere.Rest(Down));
            const auto& face = layouts[gone].around[0];
            CHECK(elsewhere.Act("rel_tap", Packed(face.x, face.y + Down)));
            CHECK(elsewhere.Until([&] { return elsewhere.I("rel.fx") == 255; }) && elsewhere.Rest(0));
            const auto old = elsewhere.I("tlc.generation");
            elsewhere.host.Put(SyntheticSave(1200));
            CHECK(elsewhere.Until([&] { return elsewhere.I("tlc.generation") != old; }, 20));
            CHECK(elsewhere.I("rel.has_pair") == 0 && elsewhere.I("rel.has_sel") == 0 && elsewhere.I("rel.fx") == 0);
        }
    }

    // A host that is late with the web: the faces wait in their places, and nothing beats.
    Session late{dir, romfs};
    late.no_graphs = true;
    CHECK(late.Until([&] { return late.I("ui.ready") == 1 && late.I("tlc.residents") > 0; }, 15));
    late.host.page = "relations";
    CHECK(late.Act("rel_focus", std::int64_t(a)));
    late.Tick();
    late.only = late.graph;
    CHECK(late.Until([&] { return late.I("rel.web_fx") == 255; }));
    for (int i = 0; i < 60; ++i) { // the faces
        late.Tick();
        late.Load();
    }
    const auto& n = layouts[a].around[in_a];
    const auto waits = std::chrono::steady_clock::now();
    bool waited = true;
    CHECK(late.Act("rel_tap", Packed(n.x, n.y + Down)) && late.Act("rel_tap", Packed(n.x, n.y + Down)));
    for (int i = 0; i < 30; ++i)
        late.Tick();
    late.beats = 0;
    for (int i = 0; i < 20; ++i) {
        late.Tick();
        if (std::chrono::steady_clock::now() - waits > std::chrono::milliseconds(2900)) { // PictureWait: a PC too slow
            waited = false;
            break;
        }
        CHECK(late.I("rel.web_fx") == 0 && late.I("rel.h0") == 1 && late.I("rel.h0s") == 1000);
        CHECK(late.I("rel.h0x") + Half == std::lround(layouts[b].middle.x) && late.I("rel.h0y") + Half == std::lround(layouts[b].middle.y) + Down);
    }
    CHECK(late.beats == 0);
    late.only = late.graph; // this one alone: the others would take longer than the motion
    late.Load();
    std::set<std::int64_t> coming;
    late.widest = {};
    CHECK(late.Until([&] {
        coming.insert(late.I("rel.web_fx"));
        return late.I("rel.h0") == 0;
    }, 5, false));
    CHECK((!waited || late.Enough(coming.size(), 3, mo::Last(mo::Glide))) && late.I("rel.web_fx") == 255);
    late.no_graphs = false;
    CHECK(late.Rest(Down));
}

} // namespace relation_page

void TestRelationPage(const char* save_dir, const char* romfs, const char*) {
    // Nothing changes place on the page without a picture of its own size: the two faces and the ring.
    for (const auto& w : motion_test::Layout)
        if (w.page == "relations" && (w.id.starts_with("rel.hero") || w.id == "rel.sel"))
            CHECK(w.w == tlc::RelationFaceSide && w.h == tlc::RelationFaceSide && w.x == 300 && w.y == 8 && !w.hold);
    const auto at = [](const char* id) { return std::ranges::find(motion_test::Layout, id, &motion_test::LayoutWidget::id); };
    CHECK(at("pair") != motion_test::Layout.end() && at("pair")->x == 300 + tlc::PairX && at("pair")->y == 8 + tlc::PairY &&
          at("pair")->w == tlc::PairWidth && at("pair")->h == tlc::PairHeight);
    for (const char* order[2]{"rel.field", "graph"}; const char* id : {"rel.sel", "rel.hero1", "rel.hero0", "rel.tap", "pair", "pair.tap"}) {
        CHECK(at(order[0]) < at(order[1]) && at(order[1]) < at(id)); // in drawing order
        order[0] = order[1], order[1] = id;
    }
    if (save_dir && romfs)
        relation_page::Run(save_dir, romfs);
}
