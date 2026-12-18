// SPDX-License-Identifier: GPL-3.0-or-later
// shop_gestures.h and brush_gestures.h against a simulated game. Names and things are invented. [SHOP] [BUILD]
namespace places_gestures_test {
using namespace tlc;
using pad::Key;


struct World { // ticks of 1/60 s, a picture twice a second, 60 ms old when it is read
    pad::Driver driver;
    pad::Us now = 10'000 * pad::Ms;
    pad::Picture seen;
    std::vector<Key> keys;
    std::optional<Key> last;
    Screen screen = Screen::Unknown;
    std::function<void(Key)> press;
    std::function<void()> look; // a picture is read
    int tick = 0;
    void Tick() {
        now += 16'667;
        if (++tick % 30 == 0) {
            seen = {screen, seen.sample + 1, now - 60 * pad::Ms};
            if (look)
                look();
        }
        driver.Step(now, seen);
        const auto down = driver.Down();
        if (down && down != last)
            keys.push_back(*down), press(*down);
        last = down;
    }
    void Run(int most = 60 * 60) {
        while (driver.Busy() && most-- > 0)
            Tick();
        CHECK(!driver.Busy());
        Tick(), Tick();
        CHECK(!driver.Down());
    }
};

struct Counter {
    World w;
    int columns, at = 0;
    bool wraps = false, mute = false;
    std::vector<std::uint32_t> order;
    std::vector<shop::Article> articles;
    std::shared_ptr<shop::ShelfPlaces> places = std::make_shared<shop::ShelfPlaces>();
    shop::ShopReading reading;
    shop::Store store;
    Counter(shop::Store s, int n, unsigned seed) : columns{shop::GameGridOf(s)->columns}, store{s} {
        for (int i = 0; i < n; ++i)
            order.push_back(100 + i), articles.push_back({std::uint32_t(100 + i), 1, "n" + std::to_string(i)});
        std::ranges::shuffle(order, std::mt19937{seed}); // not the order of our page
        w.screen = shop::ScreenOf(s);
        w.press = [this](Key k) {
            CHECK(k == Key::Up || k == Key::Down || k == Key::Left || k == Key::Right);
            const int size = int(order.size()), row = at / columns, c = at % columns, rows = (size + columns - 1) / columns;
            if (k == Key::Left && c > 0) --at;
            if (k == Key::Right && c + 1 < columns && at + 1 < size) ++at;
            if (k == Key::Up) at = row ? at - columns : wraps ? std::min(size - 1, (rows - 1) * columns + c) : at;
            if (k == Key::Down) at = row + 1 < rows ? std::min(size - 1, at + columns) : wraps ? c : at;
        };
        w.look = [this] {
            const auto h = order[std::size_t(at)];
            reading = {mute ? shop::ShopReading::Name::None : shop::ShopReading::Name::Known, at % columns, h * 7919ull, h};
        };
    }
    shop::Sought Go(std::uint32_t target) {
        auto seek = std::make_shared<shop::Seek>();
        seek->owner = pad::Owner::Shop, seek->store = store, seek->target = target, seek->articles = articles, seek->places = places;
        seek->read = [this] { return reading; };
        w.keys.clear();
        if (!w.driver.Start(pad::Owner::Shop, w.now, w.now, shop::Seek::Steps(seek), shop::SeekLimit))
            return shop::Sought::Under;
        w.Run();
        return seek->result;
    }
};

void Shops() {
    using shop::Sought;
    using shop::Store;
    int worst = 0;
    for (const auto store : {Store::Food, Store::Clothes, Store::Interior})
        for (const int n : {1, 2, 5, 16, 20, 37})
            for (const bool wraps : {false, true})
                for (unsigned seed = 1; seed <= 6; ++seed) {
                    Counter s{store, n, seed};
                    s.wraps = wraps;
                    s.at = int(seed * 7) % n;
                    for (const auto to : {100u, 100u + unsigned(n) / 2, 100u + unsigned(n) - 1}) {
                        const auto got = s.Go(to);
                        CHECK(got == Sought::There && s.order[std::size_t(s.at)] == to);
                        if (got != Sought::There)
                            std::printf("  store %d n %d wraps %d seed %u: %d\n", int(store), n, int(wraps), seed, int(got));
                        worst = std::max(worst, int(s.w.keys.size()));
                    }
                }
    std::printf("shops: %d keys at most\n", worst);
    Counter s{Store::Food, 16, 3};
    CHECK(s.Go(105) == Sought::There);
    s.at = 0;
    (void)s.Go(105);
    const auto first = s.w.keys.size();
    s.at = 0;
    CHECK(s.Go(105) == Sought::There && s.w.keys.size() <= first && s.w.keys.size() <= 6); // it knows the way now
    std::ranges::reverse(s.order); // sorted again by the player
    s.at = 3;
    CHECK(s.Go(112) == Sought::There);
    // Nothing is pressed: another category, no bubble, a shop left out, two of one name, a name we have not.
    s.articles[5].category = 2;
    s.at = 0;
    const auto shown = s.order[0] == 105 ? 106u : 105u;
    s.articles[s.order[0] - 100].category = 1;
    CHECK(s.Go(shown) == (shown == 105 ? Sought::Elsewhere : Sought::There));
    if (shown == 105)
        CHECK(s.w.keys.empty());
    s.mute = true;
    CHECK(s.Go(107) == Sought::Under && s.w.keys.empty() && s.w.driver.Last().why == pad::Why::TooLong);
    s.mute = false;
    CHECK(s.Go(999) == Sought::Under && s.w.keys.empty());
    s.articles[8].name = s.articles[7].name;
    CHECK(s.Go(107) == Sought::Under && s.w.keys.empty());
    CHECK(!shop::GameGridOf(Store::Building) && !shop::GameGridOf(Store::Treasure) && !shop::GameGridOf(Store::Goods));
    // An article the save has and the shop has not: it gives up by itself.
    Counter gone{Store::Food, 9, 2};
    gone.articles.push_back({500, 1, "gone"});
    CHECK(gone.Go(500) == Sought::NotThere);
    // The screen changes: not a key more.
    Counter left{Store::Food, 30, 4};
    auto press = left.w.press;
    left.w.press = [&, n = 0](Key k) mutable { press(k); if (++n == 3) left.w.screen = Screen::XMenu; };
    left.articles.push_back({500, 1, "gone"});
    CHECK(left.Go(500) != Sought::There && left.w.keys.size() <= 3 + std::size_t(shop::MostSeekBurst) && left.w.driver.Last().why == pad::Why::Unexpected);
}

struct Floor {
    World w;
    brush::Stroke stroke{true};
    int x = 0, y = 0;
    bool shown = true;
    std::vector<std::pair<int, int>> painted;
    Floor() {
        w.screen = Screen::Building;
        w.press = [this](Key k) {
            CHECK(shown);
            if (k == Key::A) painted.emplace_back(x, y);
            x += (k == Key::Right) - (k == Key::Left), y += (k == Key::Down) - (k == Key::Up);
            CHECK(k == Key::A || k == Key::Up || k == Key::Down || k == Key::Left || k == Key::Right);
        };
        w.look = [this] { stroke.See(w.seen.sample, shown); };
    }
    void Ticks(int n) { while (n--) w.Tick(); }
};
void Brush() {
    constexpr int C = brush::CellSide;
    {
        Floor f;
        f.stroke.Down(f.w.driver, pad::Owner::Brush, f.w.now, 300, 300);
        for (int i = 1; i <= 30; ++i)
            f.Ticks(2), f.stroke.Move(f.w.driver, f.w.now, 300 + i * C / 10, 300);
        f.Ticks(60 * 6);
        CHECK(f.x == 3 && f.y == 0 && f.painted.empty() && !f.w.driver.Busy());
    }
    {
        Floor f;
        f.stroke.Paint(true);
        f.stroke.Down(f.w.driver, pad::Owner::Brush, f.w.now, 300, 300);
        f.stroke.Move(f.w.driver, f.w.now, 300 + 2 * C, 300 + C);
        f.Ticks(60 * 8);
        CHECK(f.painted.size() == 4 && f.painted.front() == std::pair(0, 0) && f.painted.back() == std::pair(2, 1));
        // Lifted on the way: no key more.
        f.stroke.Move(f.w.driver, f.w.now, 300 + 12 * C, 300 + C);
        f.Ticks(70);
        f.stroke.Up(f.w.driver);
        const auto n = f.w.keys.size();
        f.Ticks(1);
        CHECK(!f.w.driver.Down());
        f.Ticks(200);
        CHECK(f.w.keys.size() == n && !f.w.driver.Busy());
        f.stroke.Move(f.w.driver, f.w.now, 900, 900); // nobody holds it
        f.Ticks(60);
        CHECK(f.w.keys.size() == n);
    }
    {
        Floor f; // the brush goes away: nothing, until another touch
        f.stroke.Paint(true);
        f.shown = false;
        f.stroke.Down(f.w.driver, pad::Owner::Brush, f.w.now, 300, 300);
        f.stroke.Move(f.w.driver, f.w.now, 300 + 5 * C, 300);
        f.Ticks(200);
        CHECK(f.w.keys.empty() && !f.w.driver.Busy() && !f.stroke.Ahead());
    }
    {
        Floor f; // as delivered
        f.stroke = brush::Stroke{};
        f.stroke.Paint(true);
        f.stroke.Down(f.w.driver, pad::Owner::Brush, f.w.now, 300, 300);
        f.stroke.Move(f.w.driver, f.w.now, 900, 300);
        f.Ticks(200);
        CHECK(f.w.keys.empty() == !brush::Enabled);
    }
}


void Run() {
    Shops();
    Brush();
}

} // namespace places_gestures_test
