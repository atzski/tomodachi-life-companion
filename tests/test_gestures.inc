// SPDX-License-Identifier: GPL-3.0-or-later
// island_gestures.h against a game that is only a few rules: what the keys do there, what its picture says. No Eden.
namespace gestures_test {
using namespace tlc;
namespace g = tlc::gestures;
using nav::Us;
using pad::Key;

// The game, as the films show it. Anything a plan must never do sets `harm`.
struct Game {
    enum class At { Island, List, Menu, Opened, Talk, Discs, Drawer, MiiMenu, Carry } at = At::Island;
    std::vector<std::uint32_t> order{0, 1, 2, 3, 4, 5};
    int hand = 0;          // in the list, the menu, the discs
    int opens_on = 0;      // the line the menu opens on
    std::optional<std::uint32_t> with, held;
    bool harm = false, guide = true, lost_b = false, grabs = true, line_missing = false;
    int presses = 0, line = -1, down = -1, backs = 0;

    void Press(Key k) {
        ++presses;
        const int by = k == Key::Right || k == Key::Down ? 1 : k == Key::Left || k == Key::Up ? -1 : 0;
        switch (at) {
        case At::Island:
            if (k == Key::Y)
                at = At::List, hand = 0;
            else if (k == Key::X)
                at = At::Menu, hand = opens_on;
            else if (k == Key::A)
                down = 0; // what it does depends on how long
            break;
        case At::List:
            hand = std::clamp(hand + by, 0, int(order.size()) - 1);
            if (k == Key::A)
                with = order[std::size_t(hand)];
            else if (k == Key::B && (++backs, !std::exchange(lost_b, false)))
                at = held ? At::Carry : At::Island;
            break;
        case At::Menu:
            hand = (hand + by + 9) % 9;
            if (k == Key::A)
                line = hand, harm |= hand < 1 || hand > 4, at = At::Opened;
            break;
        case At::Talk:
            if (k == Key::X)
                at = At::Discs, hand = 0;
            else if (k == Key::Y)
                at = At::MiiMenu;
            else
                harm = true;
            break;
        case At::Discs:
            hand = std::clamp(hand + by, 0, 2);
            if (k == Key::A)
                at = At::Drawer;
            break;
        case At::Carry:
            if (k == Key::Y)
                at = At::List, hand = 0;
            else
                harm = true; // A lets go: the player's
            break;
        case At::Opened:
        case At::Drawer: // A may buy or give, X goes to the shop
        case At::MiiMenu:
            harm = true;
        }
    }
    // A on somebody: held long enough, he is taken; let go before, he talks.
    void Holding(std::optional<Key> k) {
        if (at != At::Island || !with || down < 0)
            return;
        if (k != Key::A)
            at = At::Talk;
        else if (++down == 40 && grabs)
            at = At::Carry, held = with;
        if (at != At::Island)
            down = -1;
    }
};

struct World {
    Game game;
    pad::Driver driver;
    g::SightPtr sight = std::make_shared<g::Sight>();
    std::shared_ptr<mii_list::Journey> journey;
    std::shared_ptr<g::Meeting> meeting;
    Us now = 1'000'000;
    pad::Picture seen;
    std::optional<Key> before;
    std::optional<std::pair<int, Screen>> force; // from that tick on, the picture is this

    void Look() {
        pad::Picture p{Screen::Unknown, seen.sample + 1, now};
        using At = Game::At;
        switch (game.at) {
        case At::Island: p.screen = Screen::Island; break;
        case At::List: p.screen = Screen::Drawer; break;
        case At::Menu: p.screen = Screen::XMenu; break;
        case At::Opened: p.screen = Screen::Residents; break;
        case At::Talk: p.screen = Screen::MiiTouch; break;
        case At::Drawer: p.screen = Screen::Drawer; break;
        default: break;
        }
        auto& s = *sight;
        if (!driver.Busy())
            s.arm = g::Sight::Arm::None;
        s.sample = p.sample, s.screen = p.screen;
        s.grab = game.at == At::Island && game.with && game.guide;
        s.carry = game.at == At::Carry;
        s.menu = {}, s.discs = {};
        if (game.at == At::Menu)
            s.menu = {game.hand, std::uint8_t(game.line_missing ? 0b10110 : 0b11110)};
        if (game.at == At::Discs)
            s.discs = {true, g::Gift(game.hand)};
        s.Judge(p);
        const auto current = meeting ? meeting->Current() : journey;
        if (game.at == At::List && current) {
            p.screen = Screen::MiiList;
            const auto who = game.order[std::size_t(game.hand)];
            current->look = {game.hand % 6, who, game.with == who}, current->sample = p.sample;
        }
        seen = p;
    }
    void Tick(int n) {
        now += 16'667;
        if (n % 30 == 0)
            Look();
        if (force && n >= force->first)
            seen.screen = force->second;
        driver.Step(now, seen);
        const auto key = driver.Down();
        if (key && key != before)
            game.Press(*key);
        game.Holding(key);
        before = key;
    }
    bool Run(std::vector<pad::Step> steps, pad::Owner owner, Us limit = g::MeetLimit) {
        const auto arm = sight->arm; // set by the plan, in the same action of the player
        Look();
        sight->arm = arm;
        if (!driver.Start(owner, now, now, std::move(steps), limit))
            return false;
        for (int n = 1; n < 60 * 90 && driver.Busy(); ++n)
            Tick(n);
        CHECK(!driver.Busy() && !driver.Down() && !game.harm);
        return driver.Last().why == pad::Why::Done;
    }
    std::shared_ptr<mii_list::Journey> To(std::uint32_t who) {
        return std::make_shared<mii_list::Journey>(game.order, who, mii_list::Places{});
    }
};

inline void Tour() {
    std::vector<g::Tour::Person> all{{10, 0}, {11, 5}, {12, 0}, {13, 6}, {14, 7}};
    g::Tour t;
    CHECK(t.Left(all) == 3);
    auto c = t.Next(all, 13); // the one after who is followed
    CHECK(c.go == 14u && c.left == 2);
    t.Ended(true, false);
    c = t.Next(all, std::nullopt); // goes round
    CHECK(c.go == 11u);
    t.Ended(false, true); // the player did something else: not a failure
    c = t.Next(all, 14);
    CHECK(c.go == 11u);
    t.Ended(false, false);
    c = t.Next(all, 11); // not reached: once more
    CHECK(c.go == 11u);
    t.Ended(false, false);
    c = t.Next(all, std::nullopt);
    CHECK(c.go == 13u && c.left == 0);
    t.Ended(true, false);
    c = t.Next(all, std::nullopt); // and said at the end
    CHECK(!c.go && c.missed == 1 && c.any);
    CHECK(t.Next(all, 10).go == 11u); // again, from a new touch
    t.Ended(true, false);
    all[1].matter = 99; // another bubble: to be seen again
    CHECK(t.Left(all) == 3);
    for (auto& p : all)
        p.matter = 0;
    c = t.Next(all, 10);
    CHECK(!c.go && !c.any && c.missed == 0);
    CHECK(!g::Tour{}.Next({}, 3).go);
    Resident r{};
    CHECK(g::MatterOf(r, false) == 0 && g::MatterOf(r, true) != 0);
}

inline void Shortcuts() {
    for (const int from : {0, 1, 8, 3})
        for (const auto line : {g::Line::Residents, g::Line::Builder, g::Line::Houses, g::Line::Encyclopedia}) {
            World w;
            w.game.opens_on = from;
            CHECK(w.Run(*g::Shortcut(line, Screen::Island, w.sight), pad::Owner::Gesture));
            CHECK(w.game.line == int(line));
        }
    World missing;
    missing.game.line_missing = true;
    CHECK(!missing.Run(*g::Shortcut(g::Line::Builder, Screen::Island, missing.sight), pad::Owner::Gesture));
    CHECK(missing.game.line == -1 && missing.game.presses == 1);
    World w;
    for (const int line : {0, 5, 6, 7, 8})
        CHECK(!g::Shortcut(g::Line(line), Screen::Island, w.sight));
    CHECK(!g::Shortcut(g::Line::Builder, Screen::Building, w.sight));
    w.sight->foot = g::Foot::B; // in a house
    CHECK(!g::Shortcut(g::Line::Houses, Screen::Island, w.sight) && g::Shortcut(g::Line::Builder, Screen::Island, w.sight));
    // Something else comes up: nothing more is pressed.
    World other;
    other.force = {45, Screen::ShopFood};
    CHECK(!other.Run(*g::Shortcut(g::Line::Encyclopedia, Screen::Island, other.sight), pad::Owner::Gesture));
    CHECK(other.driver.Last().why == pad::Why::Unexpected && other.game.line == -1);
}

inline void Visits() {
    for (const bool lost : {false, true}) {
        for (const auto gift : {g::Gift::Food, g::Gift::Clothes, g::Gift::Treasure}) {
            World w;
            w.game.lost_b = lost;
            w.journey = w.To(4);
            // One B only, whatever happens: in a room a second one leaves the house (film).
            CHECK(w.Run(g::VisitFor({gift}, w.journey, mii_list::Start::Place, w.sight), pad::Owner::GoTo) == !lost && w.game.backs == 1);
            CHECK(w.game.with == 4u && (lost ? w.game.at == Game::At::List : w.game.at == Game::At::Drawer && w.game.hand == int(gift)));
        }
        if (lost)
            break;
        World w;
        w.journey = w.To(2);
        CHECK(w.Run(g::VisitFor({}, w.journey, mii_list::Start::Place, w.sight), pad::Owner::GoTo));
        CHECK(w.game.at == Game::At::MiiMenu && w.game.with == 2u);
    }
    World facing;
    facing.game.at = Game::At::Talk;
    CHECK(facing.Run(g::FacingFor({g::Gift::Clothes}, facing.sight), pad::Owner::Gesture) && facing.game.at == Game::At::Drawer);
    // The footer never says that the hand is on them: A is not pressed on the island.
    World blind;
    blind.game.guide = false;
    blind.journey = blind.To(1);
    CHECK(!blind.Run(g::VisitFor({}, blind.journey, mii_list::Start::Place, blind.sight), pad::Owner::GoTo));
    CHECK(blind.game.at == Game::At::Island);
}

inline void Meetings() {
    for (const bool second : {false, true}) {
        World w;
        w.meeting = std::make_shared<g::Meeting>(g::Meeting{w.To(3), w.To(1)});
        CHECK(w.Run(g::Meet(w.meeting, mii_list::Start::Place, w.sight, second), pad::Owner::GoTo));
        CHECK(w.game.held == 3u && w.meeting->held && w.meeting->near == second && w.game.at == Game::At::Carry);
        CHECK(!second || w.game.with == 1u);
    }
    World w; // he does not let himself be taken: the game talks with him instead
    w.game.grabs = false;
    w.meeting = std::make_shared<g::Meeting>(g::Meeting{w.To(3), w.To(1)});
    CHECK(!w.Run(g::Meet(w.meeting, mii_list::Start::Place, w.sight, true), pad::Owner::GoTo));
    CHECK(!w.meeting->held && !w.game.held);
    World gone; // the module lets go of the meeting
    gone.journey = gone.To(3);
    {
        auto m = std::make_shared<g::Meeting>(g::Meeting{gone.journey, gone.To(1)});
        CHECK(!gone.Run(g::Meet(std::exchange(m, nullptr), mii_list::Start::Place, gone.sight, true), pad::Owner::GoTo));
    }
}

inline void PhotoView() {
    World w;
    w.game.with = 2;
    CHECK(w.Run(g::Photo(w.sight), pad::Owner::Gesture) && w.game.presses == 1);
    World nobody;
    CHECK(!nobody.Run(g::Photo(nobody.sight), pad::Owner::Gesture) && nobody.game.presses == 0);
    World touched; // until the next touch
    touched.game.with = 2;
    touched.Look();
    CHECK(touched.driver.Start(pad::Owner::Gesture, touched.now, touched.now, g::Photo(touched.sight)));
    for (int n = 1; n < 200; ++n)
        touched.Tick(n);
    CHECK(touched.driver.Down() == Key::ZR);
    touched.driver.Touched();
    touched.Tick(200);
    CHECK(!touched.driver.Down() && !touched.driver.Busy());
}

inline void Readers() { // nothing is read in pictures of one colour
    for (const int v : {0, 120, 239, 255}) {
        const std::vector<std::uint8_t> frame(1920 * 1080 * 4, std::uint8_t(v));
        CHECK(!g::ReadMenu(frame.data()).line && g::ReadMenu(frame.data()).icons == 0 && g::ReadFoot(frame.data()) == g::Foot::None);
        CHECK(!g::ReadGrab(frame.data()) && !g::ReadNamePlate(frame.data()) && !g::ReadCarry(frame.data()) && !g::ReadDiscs(frame.data()).there);
    }
}

inline void Run() {
    Tour();
    Shortcuts();
    Visits();
    Meetings();
    PhotoView();
    Readers();
}
} // namespace gestures_test
