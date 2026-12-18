// SPDX-License-Identifier: GPL-3.0-or-later
// C2: the content's ListSwitch through the module, without a save nor the game's files. A tab fades
// the content out ("ui.fx", src/transitions.h), turns the page by "nav.tab" once it is gone, fades it
// in once the host shows that page; "ui.beat" keeps the host at 60 Hz meanwhile. A finger kept down
// (no page) gives the content back after 300 ms; a page turned without us is followed; a category of
// things fades its tiles only ("inv.fx").

namespace switch_test {

// "ui.fx" or "inv.fx": the opacity, 0 to 255.
int AlphaOf(FakeHost& host, const char* name) {
    const auto a = host.ints[name];
    CHECK(a >= 0 && a <= tlc::fx::FxOpaque);
    return int(a);
}
// The least a curve of n frames lasts after an action: it starts at the tick on the screen, one frame
// before at most, and is over at the tick nearest its end, half a frame early at most.
constexpr auto FramesMs(int n) {
    return std::chrono::milliseconds((n - 1) * 1000 / 60 - 9);
}
// The tab that is lit, the only one; SIZE_MAX otherwise.
std::size_t TabOn(FakeHost& host) {
    std::size_t on = SIZE_MAX;
    int lit = 0;
    for (std::size_t k = 0; k < 4; ++k) {
        const auto& key = host.texts["tab" + std::to_string(k) + ".src"];
        CHECK(key == "module:tlc:tab:" + std::to_string(k) + (key.ends_with(":on" + DefaultTag) ? ":on" : ":off") + DefaultTag);
        if (key.ends_with(":on" + DefaultTag))
            on = k, ++lit;
    }
    return lit == 1 ? on : SIZE_MAX;
}

void TestModuleSwitch() {
    using namespace std::chrono_literals;
    using Steady = std::chrono::steady_clock;
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    FakeHost host;
    void* inst = api->create(&host.api, "{}");
    const auto tick = [&] {
        host.ints.clear();
        host.texts.clear();
        api->sample(inst, &host.api);
    };
    const auto opaque = [&] { return host.ints["ui.fx"] == tlc::fx::FxOpaque && host.ints["inv.fx"] == (host.page == "objets" ? tlc::fx::FxOpaque : 0); };
    tick();
    CHECK(host.ints["nav.tab"] == 0 && opaque() && host.ints["ui.beat"] == 0);
    CHECK(!host.ints.contains("nav.residents") && !host.ints.contains("nav.map"));
    CHECK(!ext->on_action(inst, "tab", 0) && !ext->on_action(inst, "tab", 4) && !ext->on_action(inst, "tab", -1));

    // Out: never brighter; the page turns once the content is gone (4 frames), not before.
    auto t = Steady::now();
    CHECK(ext->on_action(inst, "tab", 2));
    tick();
    CHECK(host.ints["nav.tab"] == 0 && host.ints["ui.beat"] == 1); // 60 Hz from now
    CHECK(TabOn(host) == 2); // the tab asked for lights at once, on the page that leaves
    int last = 255, smallest = 1000;
    CHECK(TickUntil(*api, inst, host, 1, [&] {
        const int a = AlphaOf(host, "ui.fx");
        CHECK(TabOn(host) == 2 && host.ints["tab0.s"] == 1000);
        smallest = std::min(smallest, int(host.ints["tab2.s"]));
        CHECK(a <= last && (host.ints["nav.tab"] == 0 || a == 0));
        CHECK(host.ints["inv.fx"] == 0 && host.ints["fx.ile"] == host.ints["ui.fx"]); // the tiles are on their page only
        last = a;
        return host.ints["nav.tab"] == 2;
    }));
    CHECK(Steady::now() - t >= FramesMs(4) && smallest < 1000);
    // The page is there: in, 6 frames, never darker, then at rest.
    host.page = "relations";
    t = Steady::now();
    last = 0;
    CHECK(TickUntil(*api, inst, host, 1, [&] {
        const int a = AlphaOf(host, "ui.fx");
        CHECK(a >= last && host.ints["nav.tab"] == 2);
        last = a;
        return opaque();
    }));
    CHECK(Steady::now() - t >= FramesMs(6));
    // Its press goes on across the pages, then ends at its size.
    CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["tab2.s"] == 1000; }) && TabOn(host) == 2);
    tick();
    const auto still = host.ints["ui.beat"];
    CHECK(!TickUntil(*api, inst, host, 1, [&] { return host.ints["ui.beat"] != still; })); // at rest

    // A finger kept down: the host does not turn the page; the content comes back after 300 ms.
    t = Steady::now();
    CHECK(ext->on_action(inst, "tab", 1));
    int beats = 0;
    auto beat = host.ints["ui.beat"];
    CHECK(TickUntil(*api, inst, host, 2, [&] {
        beats += host.ints["ui.beat"] != beat;
        beat = host.ints["ui.beat"];
        return host.ints["nav.tab"] == 1 && opaque();
    }));
    CHECK(Steady::now() - t >= FramesMs(18) && beats >= 2); // 60 Hz all along (a group moves 120 ms)
    host.page = "habitants"; // the finger lifts: the page turns, at once
    tick();
    CHECK(host.ints["nav.tab"] == 1 && opaque());
    // A page turned without us: nav.tab follows it.
    host.page = "objets";
    tick();
    CHECK(host.ints["nav.tab"] == 3 && opaque());

    // A tab in the middle of the fade in: out again from where it is, never brighter.
    CHECK(ext->on_action(inst, "tab", 0));
    CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == 0; }));
    host.page = "ile";
    CHECK(TickUntil(*api, inst, host, 1, [&] { return AlphaOf(host, "ui.fx") >= 104 && !opaque(); }));
    last = AlphaOf(host, "ui.fx");
    CHECK(ext->on_action(inst, "tab", 3));
    tick();
    CHECK(AlphaOf(host, "ui.fx") <= last && host.ints["nav.tab"] == 0);
    CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == 3; }));
    host.page = "objets";
    CHECK(TickUntil(*api, inst, host, 1, opaque));

    // A category of things: its tiles only (Menu_Item_00), 4 frames out then 6 in.
    CHECK(ext->on_action(inst, "items_shelf", 0)); // the one shown: nothing moves
    tick();
    CHECK(opaque());
    t = Steady::now();
    CHECK(ext->on_action(inst, "items_shelf", 5));
    bool gone = false;
    CHECK(TickUntil(*api, inst, host, 1, [&] {
        CHECK(host.ints["ui.fx"] == tlc::fx::FxOpaque && host.ints["nav.tab"] == 3);
        gone = gone || host.ints["inv.fx"] == 0;
        return gone && opaque();
    }));
    CHECK(Steady::now() - t >= FramesMs(4) + FramesMs(6));
    // A tab while the tiles switch: the category is taken at once, the tiles go with the content.
    CHECK(ext->on_action(inst, "items_shelf", 2));
    tick();
    CHECK(ext->on_action(inst, "tab", 1));
    tick();
    CHECK(host.ints["inv.fx"] == host.ints["ui.fx"]);
    // Elsewhere than on its page, a category is taken at once.
    host.page = "habitants";
    CHECK(TickUntil(*api, inst, host, 1, opaque));
    CHECK(ext->on_action(inst, "items_shelf", 4));
    tick();
    CHECK(opaque());
    api->destroy(inst);
}

} // namespace switch_test

void TestSwitch() {
    switch_test::TestModuleSwitch();
}
