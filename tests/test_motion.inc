// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. What moves (src/motion.h): the curves,
// the frames of a tick, a card that opens and closes; a small model of Eden Duo's redraws that says
// which picture is really on the screen; and the module's 60 Hz beat for each motion, on a real game.

namespace motion_test {

namespace mo = tlc::motion;

void TestCurves() {
    const auto same = [](mo::Curve table, std::initializer_list<int> values) {
        return std::ranges::equal(table, values);
    };
    // Read in the dumps of the RomFS animations named in motion.h, computed apart (Python).
    CHECK(same(mo::CardIn, {0, 7, 27, 55, 90, 128, 165, 200, 228, 248, 255}));
    CHECK(same(mo::CardInScale, {800, 806, 821, 843, 870, 900, 930, 957, 979, 994, 1000}));
    CHECK(same(mo::CardOut, {255, 255, 255, 244, 215, 174, 128, 81, 40, 11, 0}));
    CHECK(same(mo::CardOutScale, {1000, 994, 979, 957, 930, 900, 870, 843, 821, 806, 800}));
    CHECK(same(mo::VeilIn, {0, 6, 21, 43, 70, 100, 130, 157, 179, 194, 200}));
    CHECK(same(mo::VeilOut, {200, 194, 179, 157, 130, 100, 70, 43, 21, 6, 0}));
    CHECK(same(mo::SlideOut, {255, 191, 128, 64, 0}) && same(mo::SlideOutX, {0, -35, -67, -91, -100}));
    CHECK(same(mo::SlideIn, {0, 64, 128, 191, 255}) && same(mo::SlideInX, {100, 62, 30, 8, 0}));
    CHECK(same(mo::ArrowInvalid, {255, 239, 204, 156, 102, 48, 0}));
    CHECK(same(mo::PairIn, {0, 23, 58, 99, 143, 186, 221, 246, 255}));
    CHECK(same(mo::PairInScale, {980, 983, 985, 988, 990, 992, 995, 997, 1000}));
    CHECK(same(mo::PairOut, {255, 183, 106, 40, 0}) && same(mo::PairOutScale, {1000, 1000, 1000, 1000, 1000}));
    CHECK(same(mo::GraphIn, {0, 10, 38, 76, 121, 167, 208, 239, 255}));
    CHECK(same(mo::GraphOut, {255, 206, 119, 37, 0}));
    CHECK(same(mo::Glide, {0, 7, 28, 61, 104, 156, 216, 282, 352, 425, 500, 575, 648, 718, 784, 844, 896, 939, 972, 993, 1000}));
    CHECK(same(mo::PosOut, {255, 196, 129, 65, 18, 0}));
    CHECK(same(mo::NameIn, {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 27, 90, 165, 228, 255}));
    CHECK(same(mo::TabPress, {1000, 984, 956, 940, 958, 992, 1010, 1009, 1007, 1005, 1003, 1001, 1000}));
    CHECK(same(mo::MenuIn, {0, 7, 27, 55, 90, 128, 165, 200, 228, 248, 255}));
    CHECK(same(mo::FoodInRanking, {255, 228, 165, 90, 27, 0, 0, 0, 0, 0, 0}));
    CHECK(same(mo::FoodInFoods, {0, 0, 0, 0, 0, 0, 27, 90, 165, 228, 255}));
    CHECK(same(mo::FoodOutRanking, {0, 0, 0, 0, 0, 0, 0, 40, 128, 215, 255}));
    CHECK(same(mo::FoodOutFoods, {255, 228, 165, 90, 27, 0, 0, 0, 0, 0, 0}));
    CHECK(same(mo::FoodInPaper, {255, 248, 228, 200, 165, 128, 90, 55, 27, 7, 0}));
    CHECK(same(mo::FoodOutPaper, {0, 7, 27, 55, 90, 128, 165, 200, 228, 248, 255}));
    CHECK(same(mo::BalloonIn, {0, 255, 255, 255, 255, 255, 255, 255, 255, 255, 255}));
    CHECK(same(mo::BalloonInScale, {800, 806, 821, 843, 870, 900, 930, 957, 979, 994, 1000}));
    CHECK(same(mo::BalloonOut, {255, 255, 255, 255, 255, 255, 255, 255, 0}));
    CHECK(same(mo::BalloonOutScale, {1000, 991, 969, 937, 900, 863, 831, 809, 800}));
    CHECK(mo::At(mo::CardIn, -4) == 0 && mo::At(mo::CardIn, 99) == 255 && mo::Last(mo::Glide) == 20);
    // The entrances shared with transitions.h are the same curve.
    CHECK(std::ranges::equal(mo::CardIn, tlc::fx::ProfIn) && std::ranges::equal(mo::MenuIn, tlc::fx::ProfIn));
}

// Every tick shows its own frame, even 3 ms early or late; until 0.6.0 frames 2, 5 and 8 never came.
void TestFrames() {
    using us = std::chrono::microseconds;
    for (int n = 0; n <= 20; ++n) {
        CHECK(mo::FramesOf(us(n * 16667)) == n);
        CHECK(mo::FramesOf(us(n * 16667 + 3000)) == n && mo::FramesOf(us(n * 16667 - 3000)) == n);
        CHECK(mo::FramesOf(mo::FrameStart(n)) == n);
    }
    CHECK(mo::FramesOf(std::chrono::nanoseconds(16666667)) == 1 && mo::FramesOf(std::chrono::hours(900)) == 1 << 20);
    CHECK(mo::FrameAt(std::int64_t(3600) * 24 * 1000000) == 60 * 3600 * 24); // the wave, after a day
}

void TestCard() {
    const auto tick = [](int n) { return std::int64_t(n) * 16667; };
    const auto& a = mo::CardAlpha;
    mo::Card c;
    CHECK(!c.Drawn() && !c.Live() && !c.Moving() && c.Value(tick(5), a) == 0);
    c.Leave(tick(1), a); // nothing to close
    CHECK(c.state == mo::Card::Shut);
    // The whole way in, frame by frame, then out.
    c.Enter(tick(100), a);
    for (int n = 0; n < 10; ++n) {
        c.Step(tick(100 + n), a);
        CHECK(c.Moving() && c.Live() && c.Value(tick(100 + n), a) == mo::CardIn[std::size_t(n)]);
        CHECK(c.Value(tick(100 + n), mo::CardScale) == mo::CardInScale[std::size_t(n)]);
        if (n == 4)
            c.Enter(tick(104), a); // already coming: nothing starts again
    }
    c.Step(tick(110), a);
    CHECK(c.state == mo::Card::Open && !c.Moving() && c.Value(tick(500), a) == 255 && c.Value(tick(500), mo::CardScale) == 1000);
    CHECK(c.Value(tick(500), mo::Veil) == 200);
    c.Leave(tick(600), a);
    CHECK(c.Drawn() && !c.Live());
    for (int n = 0; n < 10; ++n) {
        c.Step(tick(600 + n), a);
        CHECK(c.Drawn() && c.Value(tick(600 + n), a) == mo::CardOut[std::size_t(n)]);
    }
    c.Step(tick(610), a);
    CHECK(c.state == mo::Card::Shut && c.Value(tick(611), a) == 0 && c.Value(tick(611), mo::Veil) == 0);
    // Turned back at every frame of the way in, then of the way out: no jump the wrong way.
    for (const mo::Pace* pace : {&mo::CardAlpha, &mo::PairAlpha, &mo::GraphAlpha, &mo::BalloonAlpha}) {
        for (int f = 0; f < mo::Last(pace->in); ++f) {
            mo::Card d;
            d.Enter(tick(50), *pace);
            d.Step(tick(50 + f), *pace);
            int seen = d.Value(tick(50 + f), *pace);
            d.Leave(tick(50 + f), *pace);
            CHECK(d.Value(tick(50 + f), *pace) <= seen && !d.Live());
            for (int g = f; d.Drawn() && g < 99; ++g) {
                d.Step(tick(50 + g), *pace);
                const int now = d.Value(tick(50 + g), *pace);
                CHECK(now <= seen);
                seen = now;
            }
            CHECK(!d.Drawn() && seen == 0);
        }
        for (int f = 0; f < mo::Last(pace->out); ++f) {
            mo::Card d;
            d.state = mo::Card::Open;
            d.Leave(tick(50), *pace);
            d.Step(tick(50 + f), *pace);
            int seen = d.Value(tick(50 + f), *pace);
            d.Enter(tick(50 + f), *pace);
            CHECK(d.Value(tick(50 + f), *pace) >= seen && d.Live());
            for (int g = f; d.Moving() && g < 99; ++g) {
                d.Step(tick(50 + g), *pace);
                const int now = d.Value(tick(50 + g), *pace);
                CHECK(now >= seen);
                seen = now;
            }
            CHECK(d.state == mo::Card::Open && seen == pace->in.back());
        }
    }
}

// ---- What is on the screen -----------------------------------------------------------------------

// The widgets of the manifest, written by tools/build.py (write_layout), in drawing order.
struct LayoutWidget {
    std::string page;
    int x = 0, y = 0, w = 0, h = 0;
    std::string id, type, src, src_bind;
    bool hold = true;
    int fade_ms = 0;
    std::string x_bind, y_bind, scale_bind, tint_bind, need_bind;
    int repeat = 1;
    std::string repeat_bind;
    int dx = 0, dy = 0, cols = 0, row_dy = 0;
};
std::vector<LayoutWidget> Layout;

void ReadLayout(const std::filesystem::path& file) {
    std::ifstream f{file};
    for (std::string line; std::getline(f, line);) {
        std::istringstream in{line};
        const auto next = [&] {
            std::string s;
            std::getline(in, s, '|');
            return s;
        };
        LayoutWidget w;
        w.page = next();
        w.x = std::stoi(next()), w.y = std::stoi(next()), w.w = std::stoi(next()), w.h = std::stoi(next());
        w.id = next(), w.type = next(), w.src = next(), w.src_bind = next();
        w.hold = next() == "1", w.fade_ms = std::stoi(next());
        w.x_bind = next(), w.y_bind = next(), w.scale_bind = next(), w.tint_bind = next(), w.need_bind = next();
        w.repeat = std::stoi(next()), w.repeat_bind = next();
        w.dx = std::stoi(next()), w.dy = std::stoi(next()), w.cols = std::stoi(next()), w.row_dy = std::stoi(next());
        Layout.push_back(std::move(w));
    }
}

// The part of Eden Duo that decides what is drawn again (eden-duo 959aebb): a redraw is clipped to
// the widgets whose values changed (mod_redraw.cpp, `partial`), unless they cover 60 % of the canvas
// or a picture has just landed. A cross-fade in flight asks for a whole redraw, but `partial` does not
// look at it: with the wave always changing, the faded picture is never drawn again (0.6.0's graph).
// Each widget remembers what was last drawn at a few of its points.
class HostScreen {
public:
    struct Point {
        std::string key;       // empty: nothing
        std::int64_t tint = -1; // value of its tint_bind when it was drawn, -1 without one
        bool operator==(const Point&) const = default;
    };
    explicit HostScreen(std::vector<LayoutWidget> widgets) : widgets_{std::move(widgets)} {}

    // Pictures the host has; by default every one at once.
    std::optional<std::set<std::string>> here;
    std::function<void(const std::string&)> asks; // [LOGO]
    void Land(const std::string& key) {
        if (here && here->insert(key).second)
            landed_.insert(key);
    }

    // One published frame.
    void Draw(const std::string& page, std::map<std::string, std::int64_t>& ints,
              const std::map<std::string, std::string>& texts, double ms) {
        const bool new_page = page != page_;
        if (new_page)
            page_ = page, seen_.clear(), points_.clear();
        const bool whole_owed = std::exchange(fading_, false);
        std::vector<Rect> clips;
        std::vector<Item> items;
        for (std::size_t n = 0; n < widgets_.size(); ++n)
            if (widgets_[n].page == page)
                for (int i = 0; i < Count(widgets_[n], ints); ++i)
                    items.push_back(Read(n, i, ints, texts));
        for (const auto& item : items) {
            auto& old = seen_[{item.widget, item.index}];
            if (old.values != item.values) {
                for (const auto& r : {old.rect, item.rect})
                    if (r.w > 0 && r.h > 0)
                        clips.push_back(r);
                old = {item.values, item.rect};
            }
        }
        // Eden Duo 1.4.2 (7ccf38ac76, AttributeLandedImages): a picture that lands repaints what shows it, not the page.
        const auto landed = std::exchange(landed_, {});
        for (const auto& item : items)
            if (item.shown && landed.contains(item.key))
                clips.push_back(item.rect);
        if (clips.empty() && !new_page && !whole_owed)
            return;
        const auto area = Merge(clips);
        if (new_page || clips.empty() || area * 100 > std::int64_t(1240) * 1080 * 60)
            clips = {{0, 0, 1240, 1080}};
        for (const auto& item : items) {
            if (widgets_[item.widget].type == "image" && item.shown &&
                std::ranges::any_of(clips, [&](const Rect& c) { return Meet(c, item.rect); }))
                Paint(item, clips, ms);
            else if (!item.shown)
                points_.erase({item.widget, item.index});
        }
    }

    // What a widget shows; nullopt when its points do not agree (half old, half new).
    std::optional<Point> Shown(const std::string& id) const {
        const auto all = Points(id);
        if (all.empty())
            return Point{};
        return std::ranges::all_of(all, [&](const Point& p) { return p == all[0]; }) ? std::optional{all[0]} : std::nullopt;
    }
    std::vector<Point> Points(const std::string& id) const {
        for (const auto& [at, points] : points_)
            if (widgets_[at.first].id == id)
                return points;
        return {};
    }

private:
    static constexpr int Grid = 6;
    struct Rect {
        int x = 0, y = 0, w = 0, h = 0;
    };
    struct Item {
        std::size_t widget;
        int index;
        std::string values, key;
        std::int64_t tint;
        Rect rect;
        bool shown;
    };
    struct Seen {
        std::string values;
        Rect rect;
    };
    struct Slot {
        std::string key, from;
        double start = 0;
    };
    static bool Meet(const Rect& a, const Rect& b) {
        return a.x < b.x + b.w && b.x < a.x + a.w && a.y < b.y + b.h && b.y < a.y + a.h;
    }
    // MergeDirtyRects: what is nearly touching is one box, four at most; returns their area.
    static std::int64_t Merge(std::vector<Rect>& v) {
        const auto size = [](const Rect& r) { return std::int64_t(r.w) * r.h; };
        const auto both = [](const Rect& a, const Rect& b) {
            const int x = std::min(a.x, b.x), y = std::min(a.y, b.y);
            return Rect{x, y, std::max(a.x + a.w, b.x + b.w) - x, std::max(a.y + a.h, b.y + b.h) - y};
        };
        for (auto& r : v) {
            const int x = std::max(r.x, 0), y = std::max(r.y, 0);
            r = {x, y, std::min(r.x + r.w, 1240) - x, std::min(r.y + r.h, 1080) - y};
        }
        std::erase_if(v, [](const Rect& r) { return r.w <= 0 || r.h <= 0; });
        std::vector<Rect> out;
        for (auto r : v) { // the same boxes, without its passes over 310 edges
            for (bool again = true; again;) {
                again = false;
                for (std::size_t i = 0; i < out.size() && !again; ++i)
                    if (Meet({r.x - 24, r.y - 24, r.w + 48, r.h + 48}, out[i]))
                        r = both(r, out[i]), out.erase(out.begin() + std::ptrdiff_t(i)), again = true;
            }
            out.push_back(r);
        }
        while (out.size() > 4) {
            std::size_t a = 0, b = 1;
            auto best = std::numeric_limits<std::int64_t>::max();
            for (std::size_t i = 0; i < out.size(); ++i)
                for (std::size_t j = i + 1; j < out.size(); ++j)
                    if (const auto grow = size(both(out[i], out[j])) - size(out[i]) - size(out[j]); grow < best)
                        best = grow, a = i, b = j;
            out[a] = both(out[a], out[b]), out.erase(out.begin() + std::ptrdiff_t(b));
        }
        v = std::move(out);
        std::int64_t sum = 0;
        for (const auto& r : v)
            sum += size(r);
        return sum;
    }
    static int Count(const LayoutWidget& w, const std::map<std::string, std::int64_t>& ints) {
        const auto it = w.repeat_bind.empty() ? ints.end() : ints.find(w.repeat_bind);
        return w.repeat_bind.empty() ? w.repeat : it == ints.end() ? 0 : int(std::min<std::int64_t>(w.repeat, it->second));
    }
    Item Read(std::size_t n, int index, std::map<std::string, std::int64_t>& ints,
              const std::map<std::string, std::string>& texts) const {
        const auto& w = widgets_[n];
        const auto name = [&](std::string s) {
            if (const auto at = s.find("{i}"); at != std::string::npos)
                s.replace(at, 3, std::to_string(index));
            return s;
        };
        Item out{n, index, {}, name(w.src), -1, {w.x, w.y, w.w, w.h}, true};
        out.rect.x += w.dx * (w.cols ? index % w.cols : index);
        out.rect.y += w.cols ? w.row_dy * (index / w.cols) : w.dy * index;
        const auto number = [&](const std::string& bind, std::int64_t none) {
            const auto it = bind.empty() ? ints.end() : ints.find(name(bind));
            const auto v = it == ints.end() ? none : it->second;
            out.values += std::to_string(v) + '|';
            return v;
        };
        if (!w.src_bind.empty()) {
            const auto it = texts.find(name(w.src_bind));
            out.key = it == texts.end() ? "" : it->second;
        }
        if (const auto at = out.key.find('@'); at != std::string::npos && w.src_bind.empty()) // "src_format", "bind"
            out.key = out.key.substr(0, at) + std::to_string(ints[out.key.substr(at + 1)]);
        out.values = out.key + '|';
        out.rect.x += int(number(w.x_bind, 0)), out.rect.y += int(number(w.y_bind, 0));
        number(w.scale_bind, 1000);
        out.tint = number(w.tint_bind, -1);
        const bool negated = w.need_bind.starts_with('!');
        out.shown = w.need_bind.empty() || (number(w.need_bind.substr(negated), 0) != 0) != negated;
        out.values += out.shown ? '1' : '0';
        return out;
    }
    void Paint(const Item& item, const std::vector<Rect>& clips, double ms) {
        const auto& w = widgets_[item.widget];
        const std::pair at{item.widget, item.index};
        auto& slot = slots_[(w.id.empty() ? page_ + std::to_string(item.widget) : w.id) + '#' + std::to_string(item.index)];
        auto key = item.key;
        if (here && asks && !key.empty())
            asks(key); // [LOGO] GetImage: a frame that does not touch a widget asks for nothing of it
        if (here && !here->contains(key))
            key = w.hold ? slot.key : "";
        else if (w.hold && key != slot.key) {
            slot = {key, w.fade_ms > 0 ? slot.key : "", ms};
        }
        if (!slot.from.empty() && w.hold) {
            if (ms - slot.start >= w.fade_ms)
                slot.from.clear();
            else
                key = slot.from, fading_ = true; // opaque, under the new one
        }
        auto& points = points_[at];
        points.resize(Grid * Grid);
        for (int j = 0; j < Grid; ++j)
            for (int i = 0; i < Grid; ++i) {
                const int x = item.rect.x + item.rect.w * (2 * i + 1) / (2 * Grid);
                const int y = item.rect.y + item.rect.h * (2 * j + 1) / (2 * Grid);
                if (std::ranges::any_of(clips, [&](const Rect& c) { return Meet(c, {x, y, 1, 1}); }))
                    points[std::size_t(j * Grid + i)] = {key, item.tint};
            }
    }

    std::vector<LayoutWidget> widgets_;
    std::string page_;
    bool fading_ = false;
    std::set<std::string> landed_;
    std::map<std::pair<std::size_t, int>, Seen> seen_;
    std::map<std::pair<std::size_t, int>, std::vector<Point>> points_;
    std::map<std::string, Slot> slots_;
};

// A picture changes on a page while the wave goes on: is the new one, and only it, on the screen in
// the end? `probe` is the widget's id.
std::vector<HostScreen::Point> AfterChange(const std::vector<LayoutWidget>& widgets, const LayoutWidget& probe) {
    HostScreen screen{widgets};
    std::map<std::string, std::int64_t> ints{{"ui.ready", 1}, {"ui.opened", 1}};
    std::map<std::string, std::string> texts{{probe.src_bind, "old"}};
    if (!probe.need_bind.empty())
        ints[probe.need_bind] = 1;
    for (int frame = 0; frame < 60; ++frame) { // every second tick, as the host does at rest
        for (int i = 0; i < 310; ++i)
            ints["w" + std::to_string(i)] = 820 + (i + frame * 3) % 40;
        if (frame == 10)
            texts[probe.src_bind] = "new";
        screen.Draw(probe.page, ints, texts, frame * 33.3);
        if (frame == 9)
            CHECK(screen.Shown(probe.id) && screen.Shown(probe.id)->key == "old");
    }
    return screen.Points(probe.id);
}

void TestRedraw() {
    CHECK(!Layout.empty());
    std::size_t probes = 0;
    for (const auto& w : Layout) {
        CHECK(w.fade_ms == 0); // refused by tools/build.py
        if (w.type != "image" || w.src_bind.empty() || w.repeat > 1 || w.w <= 2 || w.id.empty())
            continue;
        if (w.w > 1240) // [NEWS] the panes of its wipe: wider than the canvas, some points are never on it
            continue;
        ++probes;
        const auto end = AfterChange(Layout, w);
        CHECK(!end.empty() && std::ranges::all_of(end, [](const auto& p) { return p.key == "new"; }));
    }
    CHECK(probes >= 20); // four pages of four tabs at least
    // The manifest of 0.6.0: the graph of the relations faded (167 ms), and the old one stayed.
    auto old = Layout;
    const auto graph = std::ranges::find(old, "graph", &LayoutWidget::id);
    CHECK(graph != old.end());
    if (graph == old.end())
        return;
    graph->fade_ms = 167, graph->hold = true;
    const auto end = AfterChange(old, *graph);
    CHECK(std::ranges::any_of(end, [](const auto& p) { return p.key == "old"; }));
    std::printf("host model: %zu pictures change whole; with 0.6.0's fade %d of %zu points of the graph stay old\n", probes,
                int(std::ranges::count(end, "old", &HostScreen::Point::key)), end.size());
}

// ---- The beat -------------------------------------------------------------------------------------

// A tick of the host, 60 Hz: sleeping is twice too long on some PCs.
void WaitTick(std::chrono::steady_clock::time_point& next) {
    next = std::max(next + std::chrono::microseconds(16667), std::chrono::steady_clock::now());
    while (std::chrono::steady_clock::now() < next)
        std::this_thread::yield();
}

// Ticks until `name` has moved and come to rest at `end`, then a while more. While it moves, "ui.beat" changes
// at least every 133 ms (8 ticks; 20 ms more here, the PC's sleep is not exact); at rest it does not.
// Returns how many different values were shown on the way.
template <class Load>
int Beats(const EdenDsmodModuleApi& api, void* inst, FakeHost& host, const char* name, std::int64_t end, Load load) {
    using Steady = std::chrono::steady_clock;
    auto next = Steady::now();
    const auto tick = [&] {
        WaitTick(next);
        host.ints.clear();
        host.texts.clear();
        host.floats.clear();
        api.sample(inst, &host.api);
    };
    std::set<std::int64_t> values;
    std::optional<std::int64_t> before;
    auto beat = host.ints["ui.beat"];
    auto beaten = Steady::now();
    bool moving = false;
    const auto limit = beaten + std::chrono::seconds(5);
    while (Steady::now() < limit) {
        load(); // pictures the module waits for; slow here, so not counted as a tick of the motion
        tick();
        const auto now = host.ints[name];
        const bool changed = before && *before != now;
        before = now;
        if (host.ints["ui.beat"] != beat || !moving)
            beat = host.ints["ui.beat"], beaten = Steady::now();
        if (changed) {
            moving = true;
            values.insert(now);
            CHECK(Steady::now() - beaten <= std::chrono::milliseconds(153));
        }
        if (moving && now == end)
            break;
    }
    CHECK(before == end);
    // At rest: whatever else moved with it has 400 ms to end, then nothing beats.
    for (int i = 0; i < 25; ++i)
        tick();
    beat = host.ints["ui.beat"];
    for (int i = 0; i < 20; ++i) {
        tick();
        CHECK(host.ints["ui.beat"] == beat);
    }
    return int(values.size());
}

void TestModuleMotion(const std::filesystem::path& dir, const std::filesystem::path& romfs) {
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    const auto* save = eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH);
    FakeHost host;
    host.UseRomfs(romfs);
    host.Put({{"Player.sav", Slurp(dir / "Player.sav")},
              {"Mii.sav", Slurp(dir / "Mii.sav")},
              {"Map.sav", Slurp(dir / "Map.sav")}});
    void* inst = api->create(&host.api, "{}");
    save->configure(inst, &host.save);
    EdenDsmodHostExtensions base{};
    base.struct_size = sizeof base;
    base.decode_astc = &EdenAstc;
    ext->configure(inst, &base);
    std::set<std::string> pictures;
    const auto load = [&] {
        for (const auto& name : ShownPictures(host)) {
            Received pic;
            if (!name.empty() && !pictures.contains(name) && ext->load_image(inst, &host.api, name.c_str(), &pic, &Sink))
                pictures.insert(name);
        }
    };
    // The first time there is something to draw, it comes in (Common_MenuBG_00 In) rather than pops.
    CHECK(TickUntil(*api, inst, host, 15, [&] {
        load();
        return host.ints["ui.ready"] == 1 && host.ints["tlc.residents"] > 0;
    }));
    CHECK(Beats(*api, inst, host, "ui.fx", 255, [] {}) >= 5 || host.ints["ui.fx"] == 255);
    // A sheet that opens from nothing.
    host.page = "habitants";
    const int sheet = Beats(*api, inst, host, "sel.fx", 255, load);
    // The button "Carte": its frames, then the page turns at the 12th, the sheet going with it.
    CHECK(ext->on_action(inst, "resident_close", 0));
    int frames = 0;
    bool sheet_kept = true;
    std::string shown;
    CHECK(TickUntil(*api, inst, host, 2, [&] {
        frames += host.texts["ui.button"] != shown;
        shown = host.texts["ui.button"];
        sheet_kept &= host.ints["nav.tab"] == 0 || host.ints["sel.open"] == 1;
        if (host.ints["tab0.s"] != 1000)
            CHECK(host.texts["tab0.src"].ends_with(":on" + FrenchTag));
        return host.ints["nav.tab"] == 0;
    }));
    CHECK(frames >= 5 && sheet_kept); // 30 Hz here on some PCs
    CHECK((host.ints["ui.fx"] == 0 || host.ints["wave.shut_a"] == 1) && host.ints["sel.open"] == 0); // faded, or behind the wave
    host.page = "ile";
    Beats(*api, inst, host, "ui.fx", 255, load);
    CHECK(host.ints["tab0.s"] == 1000);
    // A thing's card.
    host.page = "objets";
    CHECK(TickUntil(*api, inst, host, 10, [&] {
        load();
        return host.ints["inv.count"] > 0;
    }));
    CHECK(ext->on_action(inst, "item_open", 0));
    const int card = Beats(*api, inst, host, "inv.card_fx", 255, load);
    std::printf("real motion: %d and %d opacities of 11 shown while a sheet and a card come in\n", sheet, card);
    CHECK(sheet >= 7 && card >= 7);
    api->destroy(inst);
}

} // namespace motion_test

void TestMotion(const char* save_dir, const char* romfs, const char*) {
    motion_test::TestCurves();
    motion_test::TestFrames();
    motion_test::TestCard();
    motion_test::TestRedraw();
    if (save_dir && romfs)
        motion_test::TestModuleMotion(save_dir, romfs);
}
