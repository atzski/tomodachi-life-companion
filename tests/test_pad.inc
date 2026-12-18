// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. The keys the companion presses (pad_driver.h) and the way to
// a resident through the game's list (mii_list.h), against a model of the host's virtual pad and of the game. Residents
// are numbers, nobody's name.

namespace pad_test {

using namespace tlc;
using pad::In, pad::Key, pad::Owner, pad::Us, pad::Why;

// The host's side: the rules run at every tick where the key is published, each run holds it for 2 ticks
// (mod_actions.cpp: PressToken, UpdateHeldButtons, the latter first in a tick).
struct HostPad {
    std::array<int, std::size_t(Key::Count)> left{};
    void Tick(std::optional<Key> published) {
        for (int& n : left)
            n = std::max(0, n - 1);
        if (published)
            left[std::size_t(*published)] = std::max(left[std::size_t(*published)], 2);
    }
    int Down() const { return int(std::ranges::count_if(left, [](int n) { return n > 0; })); }
    bool Is(Key k) const { return left[std::size_t(k)] > 0; }
};

// The game: its island, a list of one row a page. What is not known of the real one is a switch here.
struct Game {
    std::vector<std::uint32_t> order;
    Screen screen = Screen::Island;
    int backs = 0; // B pressed
    bool deaf_b = false;
    int hand = 0, busy = 0, presses = 0, confirmed = 0;
    std::optional<std::uint32_t> with; // whom it has gone to
    bool wraps = false, pages = true, page_to_first = false, closes = false, refuses = false, deaf = false;
    Screen on_y = Screen::MiiList;
    std::optional<std::uint32_t> unreadable;
    std::array<bool, std::size_t(Key::Count)> was{};

    void Tick(const HostPad& host) {
        for (std::size_t i = 0; i < was.size(); ++i) {
            const bool down = host.left[i] > 0;
            if (down && !was[i])
                Press(Key(i));
            was[i] = down;
        }
        if (busy > 0 && --busy == 0)
            screen = next;
    }
    Screen next = Screen::Island;
    void Go(Screen to, int ticks) { screen = Screen::Unknown, next = to, busy = ticks; }
    void Press(Key key) {
        ++presses;
        if (deaf || busy)
            return;
        const int n = int(order.size());
        if (screen == Screen::Island && key == Key::Y)
            return Go(on_y, 20);
        if (screen != Screen::MiiList)
            return;
        const auto step = [&](int by) {
            const int to = hand + by;
            hand = to >= 0 && to < n ? to : wraps ? (to + n) % n : hand;
        };
        const auto page = [&](int by) {
            const int to = hand / 6 + by;
            if (pages && to >= 0 && to <= (n - 1) / 6)
                hand = page_to_first ? to * 6 : std::min(n - 1, to * 6 + hand % 6);
        };
        if (key == Key::Right) step(1);
        if (key == Key::Left) step(-1);
        if (key == Key::ZR) page(1);
        if (key == Key::ZL) page(-1);
        if (key == Key::B) ++backs, deaf_b ? void() : Go(Screen::Island, 16); // films: the game stays on whom it followed
        if (key == Key::A) {
            ++confirmed;
            if (!refuses)
                with = order[std::size_t(hand)], Go(closes ? Screen::Island : Screen::MiiList, 90);
        }
    }
};

// Both, the module's copies of the picture (two a second, some ticks late) and its reading of the name.
struct World {
    Game game;
    HostPad host;
    pad::Driver driver;
    std::shared_ptr<mii_list::Journey> journey;
    pad::Picture seen;
    struct Late {
        pad::Picture picture;
        mii_list::Look look;
        int ready;
    };
    std::optional<Late> copy;
    Us now = 1'000'000;
    int tick = 0, most_down = 0;
    std::uint64_t samples = 0;

    explicit World(Game g) : game{std::move(g)} { Run(60); }
    void Tick(bool module = true) {
        now += 16'667, ++tick;
        if (module) {
            if (copy && tick >= copy->ready) {
                seen = copy->picture;
                if (journey)
                    journey->look = copy->look, journey->sample = seen.sample;
                copy.reset();
            }
            if (tick % 33 == 0 && !copy) {
                mii_list::Look look;
                look.column = game.hand % 6;
                const auto who = game.order[std::size_t(game.hand)];
                if (who != game.unreadable)
                    look.slot = who;
                look.chosen = game.with && *game.with == who;
                copy = Late{{game.screen, ++samples, now}, look, tick + 4};
            }
            driver.Step(now, seen);
        }
        host.Tick(module ? driver.Down() : std::nullopt);
        most_down = std::max(most_down, host.Down());
        game.Tick(host);
    }
    void Run(int ticks) {
        for (int i = 0; i < ticks; ++i)
            Tick();
    }
    bool Go(std::uint32_t who, std::vector<std::uint32_t> save, mii_list::Places known = {}, bool going = false) {
        journey = std::make_shared<mii_list::Journey>(std::move(save), who, std::move(known));
        const auto from = mii_list::StartOf(seen.screen, going);
        return from && driver.Start(Owner::GoTo, now, now, mii_list::Plan(journey, *from), mii_list::SearchLimit);
    }
    // Ticks until it is over.
    int Finish(int most = 60 * 40) {
        int n = 0;
        while (driver.Busy() && n < most)
            Tick(), ++n;
        Run(4);
        CHECK(!driver.Busy() && host.Down() == 0 && most_down <= 1);
        return n;
    }
};

std::vector<std::uint32_t> Numbers(std::uint32_t n) {
    std::vector<std::uint32_t> out(n);
    for (std::uint32_t i = 0; i < n; ++i)
        out[i] = i;
    return out;
}

void TestKeys() {
    const auto island = In(Screen::Island);
    for (std::size_t i = 0; i < std::size_t(Key::Count); ++i)
        CHECK(std::string(pad::NameOf(Key(i)).action) == "pad.press." + std::string(pad::NameOf(Key(i)).bind).substr(4));
    World w{{.order = Numbers(6)}};
    // Only a fresh touch, steps that are allowed, and nobody else's turn.
    const auto tap = [&] { return std::vector{pad::Tap(Key::B, island)}; };
    CHECK(!w.driver.Start(Owner::Build, w.now - 300 * pad::Ms, w.now, tap()) && !w.driver.Start(Owner::Build, w.now + 1, w.now, tap()));
    CHECK(!w.driver.Start(Owner::None, w.now, w.now, tap()) && !w.driver.Start(Owner::Build, w.now, w.now, {}));
    for (const auto where : {pad::Anything, island, In(Screen::ShopBuilding), In(Screen::Building, Screen::Unknown), pad::Screens{0}})
        CHECK(!w.driver.Start(Owner::Build, w.now, w.now, {pad::Tap(Key::A, where)}));
    CHECK(!w.driver.Start(Owner::Build, w.now, w.now, {pad::Hold(Key::StickUp, island, pad::MostTicks + 1)}));
    w.Run(200);
    CHECK(w.game.presses == 0 && w.driver.Last().serial == 0); // nothing by itself

    // Two presses are two presses; a key goes up.
    CHECK(w.driver.Start(Owner::Build, w.now, w.now, {pad::Tap(Key::L, island), pad::Tap(Key::L, island), pad::Tap(Key::R, island)}));
    CHECK(!w.driver.Start(Owner::GoTo, w.now, w.now, tap()) && w.driver.Running() == Owner::Build);
    w.Finish();
    CHECK(w.game.presses == 3 && w.driver.Last().why == Why::Done && w.driver.Last().owner == Owner::Build);

    // A long one stops when the game shows something else, on the player's touch, and for another of its own.
    CHECK(w.driver.Start(Owner::Build, w.now, w.now, {pad::Hold(Key::StickUp, island, 150)}));
    w.Run(20);
    CHECK(w.host.Is(Key::StickUp));
    w.game.screen = Screen::XMenu;
    CHECK(w.Finish() < 60 && w.driver.Last().why == Why::Unexpected);
    w.game.screen = Screen::Island, w.Run(60);
    CHECK(w.driver.Start(Owner::Build, w.now, w.now, {pad::Hold(Key::StickUp, island, 150)}));
    w.Run(20);
    w.driver.Touched(Owner::Build);
    CHECK(w.driver.Busy());
    const int before = w.game.presses;
    CHECK(w.driver.Start(Owner::Build, w.now, w.now, {pad::Tap(Key::StickUp, island)}) && w.driver.Last().why == Why::Replaced);
    w.Run(2);
    CHECK(w.host.Down() == 0); // up first, then down again
    w.Run(60);
    CHECK(w.game.presses == before + 1);
    CHECK(w.driver.Start(Owner::Build, w.now, w.now, {pad::Hold(Key::StickUp, island, 150)}));
    w.Run(20);
    w.driver.Touched();
    CHECK(!w.driver.Busy() && w.driver.Last().why == Why::Player);
    w.Run(2);
    CHECK(w.host.Down() == 0);

    // The second screen hidden, or the module gone, in the middle of one: the host lets it go in 2 ticks.
    w.Run(20);
    CHECK(w.driver.Start(Owner::Build, w.now, w.now, {pad::Hold(Key::StickUp, island, 150)}));
    w.Run(20);
    CHECK(w.host.Is(Key::StickUp));
    w.Tick(false), w.Tick(false);
    CHECK(w.host.Down() == 0);
    for (int i = 0; i < 40; ++i)
        w.Tick(false);
    w.Tick();
    CHECK(!w.driver.Busy() && w.driver.Last().why == Why::Hidden && w.host.Down() == 0);

    // No picture any more: nothing is pressed, and it ends.
    pad::Driver blind;
    CHECK(blind.Start(Owner::Build, 0, 0, tap()));
    for (Us t = 0; t < 6000 * pad::Ms && blind.Busy(); t += 16'667)
        blind.Step(t, {}), CHECK(!blind.Down());
    CHECK(blind.Last().why == Why::TooLong);
    // A check that throws, or that adds what is not allowed.
    for (const bool throws : {true, false}) {
        World t{{.order = Numbers(6)}};
        CHECK(t.driver.Start(Owner::Build, t.now, t.now, {pad::Ask([&](const pad::Picture&, pad::Driver& d) {
            if (throws)
                throw std::runtime_error("no");
            d.Then(Owner::Build, {pad::Tap(Key::A, pad::Anything)});
            return pad::Verdict::Next;
        }, island)}));
        t.Finish();
        CHECK(t.driver.Last().why == Why::GaveUp && t.game.presses == 0);
    }
}

void TestJourney() {
    const auto Reaches = [](Game game, std::uint32_t who, std::vector<std::uint32_t> save, int seconds) {
        World w{std::move(game)};
        CHECK(w.Go(who, std::move(save)));
        const int ticks = w.Finish();
        CHECK(w.journey->arrived && w.game.with == who && w.game.confirmed == 1 && w.driver.Last().why == Why::Done);
        CHECK(ticks <= seconds * 60 + 150);
        CHECK(w.game.screen == Screen::Island && w.game.backs == int(!w.game.closes)); // one B, never two
        return w;
    };
    // Everyone, wherever the hand starts, in a list of the save's order, and whatever the game does at its ends.
    for (const std::uint32_t n : {1u, 5u, 6u, 7u, 20u, 70u})
        for (std::uint32_t who = 0; who < n; who += n > 20 ? 13 : 1)
            for (const int hand : {0, int(n) / 2, int(n) - 1})
                for (const int kind : {0, 1, 2, 3}) {
                    Game g{.order = Numbers(n), .hand = hand};
                    g.wraps = kind == 1, g.page_to_first = kind == 2, g.pages = kind != 3, g.closes = kind == 1;
                    Reaches(std::move(g), who, Numbers(n), kind == 3 ? 26 : 12);
                }
    // Another order: one moved by hand, a new neighbour whom the save does not know, all turned round, all mixed.
    auto moved = Numbers(14);
    std::rotate(moved.begin() + 2, moved.begin() + 11, moved.begin() + 12);
    auto joined = Numbers(9);
    joined.insert(joined.begin() + 3, 99);
    auto round = Numbers(12);
    std::ranges::reverse(round);
    for (const auto& order : {moved, joined, round})
        for (const auto who : order)
            if (who != 99) {
                Game g{.order = order};
                g.unreadable = 99;
                Reaches(std::move(g), who, Numbers(std::uint32_t(order == joined ? 9 : order.size())), 20);
            }
    std::uint32_t seed = 7;
    int worst = 0;
    for (int run = 0; run < 60; ++run) {
        auto mixed = Numbers(16);
        for (std::size_t i = mixed.size(); i > 1; --i)
            std::swap(mixed[i - 1], mixed[((seed = seed * 1664525u + 1013904223u) >> 8) % i]);
        World w{{.order = mixed}};
        const auto who = (seed >> 12) % 16;
        CHECK(w.Go(who, Numbers(16)));
        worst = std::max(worst, w.Finish());
        CHECK(!w.game.with || w.game.with == who); // never somebody else, found in time or not
        CHECK(w.game.confirmed <= 1);
        if (!w.journey->arrived)
            continue;
        // The next time, what was read is known.
        w.Run(90);
        CHECK(w.Go(who, Numbers(16), w.journey->finder.Known()));
        CHECK(w.Finish() < 60 * 10 && w.journey->arrived && w.game.with == who);
    }
    CHECK(worst <= 20 * 60);

    { // The list is open already: no Y; closed once there, and not when nobody is.
        Game g{.order = Numbers(6), .screen = Screen::MiiList, .hand = 4};
        CHECK(Reaches(g, 1, Numbers(6), 8).game.presses == 5);
        World w{g};
        CHECK(w.Go(42, Numbers(6))); // nobody of that list
        w.Finish();
        CHECK(!w.journey->arrived && w.game.confirmed == 0 && w.game.screen == Screen::MiiList);
    }
    { // Not in the list, which we opened: closed, nobody chosen.
        World w{{.order = Numbers(6)}};
        CHECK(w.Go(42, Numbers(6)));
        w.Finish();
        CHECK(!w.journey->arrived && w.game.confirmed == 0 && w.game.screen == Screen::Island);
    }
    { // The game will not go there.
        Game g{.order = Numbers(6)};
        g.refuses = true;
        World w{g};
        CHECK(w.Go(2, Numbers(6)));
        w.Finish();
        CHECK(!w.journey->arrived && w.game.confirmed == 1 && w.game.screen == Screen::Island);
    }
    // Anywhere else: nothing at all.
    for (const auto s : {Screen::XMenu, Screen::Unknown, Screen::ShopFood, Screen::MiiTouch, Screen::Building, Screen::Residents}) {
        World w{{.order = Numbers(6), .screen = s}};
        CHECK(!w.Go(2, Numbers(6)));
        w.Run(120);
        CHECK(w.game.presses == 0);
    }
    { // Another drawer: no name of a resident in it, not a key.
        Game g{.order = Numbers(6), .screen = Screen::MiiList};
        g.unreadable = 0;
        World w{g};
        CHECK(w.Go(2, Numbers(6)));
        w.Finish();
        CHECK(w.game.presses == 0 && w.driver.Last().why == Why::TooLong);
    }
    { // A list whose names cannot be read: closed after a few.
        Game g{.order = std::vector<std::uint32_t>(20, 99)};
        g.unreadable = 99;
        World w{g};
        CHECK(w.Go(2, Numbers(20)));
        CHECK(w.Finish() < 60 * 12 && w.game.confirmed == 0 && w.game.screen == Screen::Island);
    }
    // Somebody else is touched on the way: the last one is reached, the first never chosen after that.
    for (int at = 1; at < 300; at += 5) {
        World w{{.order = Numbers(20)}};
        CHECK(w.Go(17, Numbers(20)));
        w.Run(at);
        const bool first = w.game.confirmed != 0, going = w.driver.Running() == Owner::GoTo;
        w.driver.Touched();
        if (!w.Go(4, Numbers(20), {}, going))
            continue;
        w.Finish();
        CHECK(first || (w.journey->arrived && w.game.with == 4u && w.game.confirmed == 1));
        CHECK(!first || (w.journey->arrived && w.game.with == 4u && w.game.confirmed == 2));
    }
    // On the Thor, 17 December, 156.6 s: a touch just after our own B. The drawer is still on the last picture, the list is
    // going: the new journey opens it again instead of giving up on a screen it did not expect.
    for (int after = 0; after < 50; after += 3) {
        World w{{.order = Numbers(6)}};
        CHECK(w.Go(1, Numbers(6)));
        for (int i = 0; i < 1200 && w.game.backs == 0; ++i)
            w.Tick();
        CHECK(w.game.backs == 1);
        w.Run(after);
        const bool going = w.driver.Running() == Owner::GoTo;
        w.driver.Touched();
        CHECK(w.Go(4, Numbers(6), {}, going));
        w.Finish();
        CHECK(w.journey->arrived && w.game.with == 4u && w.game.screen == Screen::Island && w.driver.Last().why == Why::Done);
    }
    { // B is lost, or the player moves in the list meanwhile: no other B.
        World w{{.order = Numbers(6)}};
        w.game.deaf_b = true;
        CHECK(w.Go(2, Numbers(6)));
        w.Finish();
        CHECK(w.journey->arrived && w.game.backs == 1 && w.game.screen == Screen::MiiList && w.driver.Last().why == Why::TooLong);
        World m{{.order = Numbers(6)}};
        CHECK(m.Go(2, Numbers(6)));
        for (int i = 0; i < 1200 && !m.journey->arrived; ++i)
            m.Tick();
        m.game.hand = 5;
        m.copy.reset();
        m.Run(700);
        CHECK(m.game.backs == 0 && !m.driver.Busy());
    }
    // Y leads to something unexpected: one key, and that is all.
    for (const auto s : {Screen::XMenu, Screen::MiiTouch, Screen::ShopFood, Screen::Building}) {
        Game g{.order = Numbers(6)};
        g.on_y = s;
        World w{g};
        CHECK(w.Go(2, Numbers(6)));
        w.Finish();
        CHECK(w.driver.Last().why == Why::Unexpected && w.game.presses == 1);
    }
    { // Y does nothing.
        Game g{.order = Numbers(6)};
        g.deaf = true;
        World w{g};
        CHECK(w.Go(2, Numbers(6)));
        CHECK(w.Finish() < 60 * 6 && w.driver.Last().why == Why::TooLong && w.game.presses == 1);
    }
    // The player touches, the game opens something, or the module goes, at any moment of it.
    for (int at = 1; at < 330; at += 7)
        for (const int what : {0, 1, 2}) {
            World w{{.order = Numbers(20)}};
            CHECK(w.Go(17, Numbers(20)));
            w.Run(at);
            const int confirmed = w.game.confirmed;
            if (what == 0) {
                w.driver.Touched();
                w.Run(3);
            } else if (what == 1) {
                w.game.busy = 0, w.game.screen = Screen::Building;
                w.Run(90);
                const int after = w.game.presses;
                w.Run(200);
                CHECK(w.game.presses == after);
            } else {
                for (int i = 0; i < 3; ++i)
                    w.Tick(false);
            }
            CHECK(w.host.Down() == 0 && (what == 2 || !w.driver.Busy()) && w.game.confirmed == confirmed);
        }
}

// The name under the hand: one column, ink or amber.
void TestName() {
    std::vector<std::uint8_t> frame(std::size_t(1920) * 1080 * 4, 255);
    const auto paint = [&](int x0, int y0, int w, int h, std::array<int, 3> c) {
        for (int y = y0; y < y0 + h; ++y)
            for (int x = x0; x < x0 + w; ++x)
                for (std::size_t i = 0; i < 3; ++i)
                    frame[(std::size_t(y) * 1920 + std::size_t(x)) * 4 + i] = std::uint8_t(c[i]);
    };
    const auto clean = [&] { paint(0, 700, 1920, 380, {255, 240, 197}); };
    clean();
    CHECK(!mii_list::FindName(frame.data()));
    for (int c = 0; c < 6; ++c)
        for (const bool chosen : {false, true}) {
            clean();
            paint(300 + c * 260, 1010, 20, 20, chosen ? std::array{255, 184, 0} : std::array{0, 34, 64});
            const auto label = mii_list::FindName(frame.data());
            CHECK(label && label->column == c && label->chosen == chosen);
            CHECK(label && std::ranges::count(label->name.r, std::uint8_t(255)) == 400 && label->name.r[0] < 48);
        }
    clean();
    paint(300, 1010, 20, 20, {0, 34, 64});
    paint(560, 1010, 20, 20, {0, 34, 64}); // two names
    CHECK(!mii_list::FindName(frame.data()));
    // The one the game follows stays written in amber, wherever the hand is (film of 2026-12-17).
    for (const int followed : {0, 5}) {
        clean();
        paint(300 + 260 * 3, 1010, 20, 20, {0, 34, 64});
        paint(300 + 260 * followed, 1010, 20, 20, {255, 184, 0});
        const auto label = mii_list::FindName(frame.data());
        CHECK(label && label->column == 3 && !label->chosen);
    }
}

// In a shop, the cross and nothing else, whoever asks; slanted ways of the stick are one key.
void TestShopKeys() {
    for (int k = 0; k < int(Key::Count); ++k)
        for (const auto screen : {Screen::ShopFood, Screen::ShopClothes, Screen::ShopInterior, Screen::ShopGoods, Screen::ShopBuilding,
                                  Screen::ShopTreasure, Screen::ShopPaper})
            for (const auto owner : {Owner::GoTo, Owner::Build, Owner::Gesture, Owner::Shop, Owner::Brush}) {
                pad::Driver d;
                const bool cross = Key(k) >= Key::Up && Key(k) <= Key::Right;
                CHECK(d.Start(owner, 1, 1, {pad::Tap(Key(k), pad::In(screen, Screen::Building))}) == cross);
            }
    CHECK(std::string{pad::NameOf(Key::StickUpLeft).token} == "LX-LY+" && std::string{pad::NameOf(Key::StickDownRight).token} == "LX+LY-");
}

void Run() {
    TestKeys();
    TestJourney();
    TestName();
    TestShopKeys();
}

} // namespace pad_test
