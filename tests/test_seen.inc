// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. [SEEN] What residents have to say. Made-up names only.

namespace walk_test {
tlc::Picture Portrait(std::array<int, 3> hair); // test_walk.inc
}

void TestThoughts(const char* romfs) {
    using namespace tlc::thoughts;
    const Table table{{11, tlc::Murmur3("None")}, {12, tlc::Murmur3("Normal")}, {13, tlc::Murmur3("Relation")},
                      {14, tlc::Murmur3("Depress")}, {15, tlc::Murmur3("Love")}, {16, tlc::Murmur3("Fight")}, {17, 5}};
    tlc::Resident r{};
    const auto kind = [&](std::optional<std::uint32_t> id, std::optional<std::uint64_t> end = std::nullopt) {
        r.trouble = id, r.trouble_end = end;
        return KindOf(r, &table, 1000);
    };
    CHECK(!kind(std::nullopt) && !kind(0u) && !kind(11u)); // not read, nothing, and nothing to show
    CHECK(kind(12u) == Kind::Normal && kind(13u) == Kind::Relation && kind(14u) == Kind::Depress);
    CHECK(kind(15u) == Kind::Love && kind(16u) == Kind::Fight);
    CHECK(kind(17u) == Kind::Unknown && kind(99u) == Kind::Unknown); // a bubble, of no known colour
    CHECK(kind(12u, 0) == Kind::Normal && kind(12u, 1001) == Kind::Normal);
    CHECK(!kind(12u, 1000) && !kind(12u, 999) && !kind(99u, 5));
    r.trouble = 12, r.trouble_end.reset();
    CHECK(KindOf(r, nullptr, 1000) == Kind::Unknown); // the table cannot be read

    // The loop: a drawing every 5 frames, six units up at its half.
    CHECK(DrawingAt(0) == 0 && DrawingAt(4) == 0 && DrawingAt(5) == 1 && DrawingAt(79) == 15 && DrawingAt(80) == 0);
    CHECK(Drawings % Scribbles == 0 && Loop % Turn == 0);
    // Its two dots: from the head, at the bottom left, to the bubble, growing; one leaves as the other is half way.
    for (int f = 0; f < Turn; ++f)
        for (const int which : {0, 1}) {
            const auto d = DotAt(which, f), later = DotAt(which, f + 1);
            const int age = (f + which * Turn / 2) % Turn;
            CHECK(d.x <= -19 + .01f && d.x >= -59.01f && d.y <= -32 + .01f && d.y >= -72.01f && d.size >= 0 && d.size <= 39.01f);
            CHECK(age >= 75 || (later.x >= d.x && later.y >= d.y && later.size >= d.size));
        }
    CHECK(DotAt(0, 0).size == 0 && DotAt(1, Turn / 2).size == 0 && DotAt(1, 0).size > 15);
    CHECK(tlc::motion::At(Breath, 0) == 1000 && tlc::motion::At(Breath, 40) == 1040 && tlc::motion::At(Breath, 80) == 1000);
    CHECK(tlc::motion::At(Float, 0) == 0 && tlc::motion::At(Float, 80) == -47 && tlc::motion::At(Float, 160) == 0);
    // One already there does not come in; one that comes does, and leaves before another takes its place.
    Bubble b;
    auto s = b.Step(Kind::Love, 500);
    CHECK(s && s->alpha == 255 && s->scale == 1000 && s->kind == Kind::Love);
    s = b.Step(Kind::Fight, 600);
    CHECK(s && s->kind == Kind::Love && s->alpha == 255);
    s = b.Step(Kind::Fight, 602);
    CHECK(s && s->kind == Kind::Love && s->alpha > 0 && s->alpha < 255);
    s = b.Step(Kind::Fight, 604);
    CHECK(s && s->kind == Kind::Fight && s->alpha == 0 && s->scale == 800);
    s = b.Step(Kind::Fight, 614);
    CHECK(s && s->alpha == 255 && s->scale > 900 && s->scale < 1000);
    CHECK(b.Step(Kind::Fight, 624)->scale == 1000 && b.Step(std::nullopt, 700) && !b.Step(std::nullopt, 704));
    Bubble none;
    CHECK(!none.Step(std::nullopt, 0) && none.Step(Kind::Normal, 10)->alpha == 0);

    const auto key = KeyOf(Kind::Depress, 2, RowSide);
    const auto back = ReadKey(key);
    CHECK(back && back->kind == Kind::Depress && back->drawing == 2 && back->side == RowSide);
    for (const char* bad : {"", "1", "6:0:48", "0:16:48", "0:0:4", "0:0:300", "0:0:48x", "0:0", "-1:0:48", "0::48"})
        CHECK(!ReadKey(std::string{MarkKey} + bad));

    if (!romfs)
        return;
    const auto read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        auto data = Slurp(std::filesystem::path{romfs} / path);
        return data.empty() ? std::nullopt : std::optional{tlc::ByteVector(data.begin(), data.end())};
    };
    const auto real = Load(read);
    CHECK(real && real->size() > 100);
    std::set<std::uint32_t> types;
    for (const auto& [id, type] : real.value_or(Table{}))
        types.insert(type);
    CHECK(types.size() == 6); // the six known words, nothing else
    for (const char* word : {"None", "Normal", "Relation", "Depress", "Love", "Fight"})
        CHECK(types.contains(tlc::Murmur3(word)));
    const auto art = tlc::GameArt::Load(read);
    CHECK(art != nullptr);
    if (!art)
        return;
    // Nothing is cut by the edge of the square, and the middle of the bubble has its colour or the scribble's.
    for (int k = 0; k <= int(Kind::Fight); ++k)
        for (const int side : {RowSide, SheetSide}) {
            for (int d = 0; d < Drawings; ++d) {
                const auto pic = art->Marker(Kind(k), d, side);
                CHECK(pic && int(pic->width) == side && int(pic->height) == side);
                std::size_t edge = 0, ink = 0;
                for (int y = 0; pic && y < side; ++y)
                    for (int x = 0; x < side; ++x) {
                        const auto a = pic->rgba[std::size_t(y * side + x) * 4 + 3];
                        ink += a > 200;
                        edge += (x == 0 || y == 0 || x == side - 1 || y == side - 1) && a > 8;
                    }
                CHECK(edge == 0 && ink > std::size_t(side * side / 4));
            }
        }
    { // the bubble breathes, not the scribble: the same drawing of it, small and large
        const auto extent = [&](int drawing, bool dark) {
            const auto pic = art->Marker(Kind::Relation, drawing, 200);
            int x0 = 200, x1 = -1;
            for (int y = 40; pic && y < 130; ++y) // above the dots
                for (int x = 0; x < 200; ++x) {
                    const auto* p = &pic->rgba[std::size_t(y * 200 + x) * 4];
                    if (p[3] == 255 && (p[0] < 60) == dark)
                        x0 = std::min(x0, x), x1 = std::max(x1, x);
                }
            return x1 - x0 + 1;
        };
        CHECK(extent(0, true) == extent(8, true) && extent(0, true) > 70);
        CHECK(extent(0, false) + 4 <= extent(8, false) && extent(8, false) < 200);
    }
    CHECK(!art->Marker(Kind::Normal, Drawings, 48) && !art->Marker(Kind::Normal, 0, 0));
}

// The place on the card: the layout's; the letters of `name` there, on the colour of a header, in a whole picture.
void PaintCard(Bytes& frame, const tlc::NameCrop& card, int seed) {
    using Crop = tlc::NameCrop;
    const std::uint8_t ground[3]{std::uint8_t(120 + seed * 37 % 130), std::uint8_t(140 + seed * 53 % 110), std::uint8_t(90 + seed * 71 % 150)};
    for (int y = 0; y < Crop::Height; ++y)
        for (int x = 0; x < Crop::Width; ++x) {
            auto* to = frame.data() + (std::size_t(Crop::Top + y) * 1920 + std::size_t(Crop::Left + x)) * 4;
            const auto* from = card.At(x, y);
            int near = 255; // the game's outline is white, 4.5 px wide; beyond it, the header
            for (int j = -4; j <= 4; ++j)
                for (int i = -4; i <= 4; ++i)
                    if (i * i + j * j <= 20 && x + i >= 0 && y + j >= 0 && x + i < Crop::Width && y + j < Crop::Height)
                        near = std::min(near, int(card.At(x + i, y + j)[0]));
            for (int k = 0; k < 3; ++k)
                to[k] = near < 160 ? from[k] : ground[k];
            to[3] = 255;
        }
}

// The same by other means than CardNames::Draw: letter after letter, each with its outline over the one before and up
// to half a pixel from its place, as on real cards.
tlc::NameCrop UnevenCard(const tlc::GameArt& art, const std::string& name, unsigned seed) {
    using Crop = tlc::NameCrop;
    tlc::GameArt::Canvas card{art, Crop::Width, Crop::Height};
    std::ranges::fill(card.px, tlc::draw::White);
    constexpr float Size = tlc::CardNameScale * 48;
    float x = tlc::CardNameX - Crop::Left - card.Width(name, Size) / 2;
    for (std::size_t from = 0, to = 0; from < name.size(); from = to) {
        for (to = from + 1; to < name.size() && (std::uint8_t(name[to]) & 0xC0) == 0x80;)
            ++to;
        const auto letter = name.substr(from, to - from);
        seed = seed * 1103515245 + 12345;
        const float dx = float(seed >> 16 & 63) / 63 * 0.6f - 0.3f, dy = float(seed >> 22 & 63) / 63 * 0.75f - 0.56f;
        const float at = x + dx, line = tlc::CardNameY - Crop::Top + dy;
        for (int k = 0; k < 32; ++k) // the outline: the letter in white all around itself
            for (const float r : {2.f, 4.f}) {
                const float turn = float(k) * 0.19635f;
                card.Text(at + r * std::cos(turn), line + r * std::sin(turn), letter, {tlc::CardNameScale, tlc::draw::White});
            }
        card.Text(at, line, letter, {tlc::CardNameScale, tlc::draw::Ink});
        x += card.Width(letter, Size);
    }
    return {card.Finish().rgba};
}

void TestCardNames(const char* romfs) {
    CHECK(tlc::Trimmed("  ab c ") == "ab c" && tlc::Trimmed("\u00A0\u3000ab\u2003\u200B") == "ab" && tlc::Trimmed("\u3000").empty());
    CHECK(tlc::Trimmed("\xC3") == "\xC3" && tlc::Trimmed("é") == "é" && tlc::Trimmed("").empty());
    CHECK(!tlc::NameCrop::Ink{}.MayBeName());
    if (!romfs)
        return;
    const auto read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        auto data = Slurp(std::filesystem::path{romfs} / path);
        return data.empty() ? std::nullopt : std::optional{tlc::ByteVector(data.begin(), data.end())};
    };
    const auto art = tlc::GameArt::Load(read);
    if (!art)
        return;
    const std::vector<std::string> names{"Alpha", "Alphä", "Alphb", "Bêta", "Beta", "Gamma", "Il Dodo", "Zoé", "Zoe", "Mimi\u3000", "Mimo", "Nono", "Nono", "W"};
    tlc::CardNames match{art, names};
    Bytes frame(tlc::FrameBytes, 90);
    CHECK(!tlc::CutCardName(frame.data()).Letters().MayBeName());
    for (std::size_t i = 0; i < names.size(); ++i)
        for (const float dx : {0.f, 0.5f}) {
            PaintCard(frame, tlc::CardNames::Draw(*art, std::string(tlc::Trimmed(names[i])), dx, dx / 2), int(i));
            const auto crop = tlc::CutCardName(frame.data());
            const auto who = match.Read(crop);
            if (names[i] == "Nono") // two of them: nobody
                CHECK(!who);
            else
                CHECK(who == i);
            CHECK(crop.Letters().hash == tlc::CutCardName(frame.data()).Letters().hash);
        }
    // One who is not in the save, however close, and a card half faded in.
    const auto whole = [&] {
        const auto crop = tlc::CutCardName(frame.data());
        return crop.Whole(crop.Letters());
    };
    for (const char* absent : {"Alphc", "Bèta", "Gamm", "Gammas", "Zo", "Mime", "I"}) {
        PaintCard(frame, tlc::CardNames::Draw(*art, absent), 5);
        CHECK(!match.Read(tlc::CutCardName(frame.data())) && whole()); // clearly someone else
        // Under a hand as the game's (white, its edge in the navy of the letters), or a speech bubble: not clearly.
        const auto card = frame;
        const auto fill = [&](int x0, int y0, int x1, int y1, std::array<std::uint8_t, 3> c) {
            for (int y = y0; y < y1; ++y)
                for (int x = x0; x < x1; ++x)
                    std::ranges::copy(c, frame.begin() + std::ptrdiff_t((std::size_t(y) * 1920 + std::size_t(x)) * 4));
        };
        for (int x = 270; x < 320; x += 6)
            for (int y = 60; y < 120; y += 6) {
                fill(x - 4, y - 4, x + 18, y + 64, {0, 34, 64});
                fill(x, y, x + 14, y + 60, {255, 255, 255});
                CHECK(!whole());
                frame = card;
            }
        fill(100, 70, 600, 132, {255, 255, 255});
        CHECK(!whole());
        fill(285, 90, 291, 112, {0, 34, 64}), fill(301, 90, 307, 112, {0, 34, 64}); // and its text
        CHECK(!whole());
    }
    for (const int fade : {50, 70, 85}) {
        PaintCard(frame, tlc::CardNames::Draw(*art, "Gamma"), 3);
        for (auto& b : frame)
            b = std::uint8_t((int(b) * fade + 90 * (100 - fade)) / 100);
        CHECK(fade == 85 || !whole());
        const auto who = match.Read(tlc::CutCardName(frame.data()));
        CHECK(!who || (fade == 85 && who == 5u)); // nearly there: the right one may be read already
    }
    // Letters at places of their own: still the right one, and nobody when the save has only a close name.
    for (std::size_t i = 0; i < names.size(); ++i)
        for (unsigned seed = 1; seed <= 3; ++seed) {
            const auto crop = UnevenCard(*art, std::string(tlc::Trimmed(names[i])), seed * 7919 + unsigned(i));
            const auto who = match.Read(crop);
            CHECK(names[i] == "Nono" ? !who : who == i);
            auto others = names;
            std::erase(others, names[i]);
            CHECK(!tlc::CardNames(art, others).Read(crop) && !crop.Whole(crop.Letters())); // white all over: no card
            PaintCard(frame, crop, int(i));
            CHECK(whole());
        }
    // Elsewhere than on the card's line: not read at all.
    PaintCard(frame, tlc::CardNames::Draw(*art, "Gamma", 20), 3);
    CHECK(!match.Read(tlc::CutCardName(frame.data())));
    // Capital I and small l are drawn alike: together, neither is named.
    tlc::CardNames twins{art, {"Ilo", "llo", "Ola"}};
    CHECK(!twins.Read(tlc::CardNames::Draw(*art, "Ilo")) && !twins.Read(tlc::CardNames::Draw(*art, "llo")));
    CHECK(twins.Read(tlc::CardNames::Draw(*art, "Ola")) == 2u);
}

void TestVisit() {
    namespace nav = tlc::nav;
    tlc::seen::Visit v;
    v.Read(1, 7);
    CHECK(!v.Claim(0) && v.Doubting());
    v.Read(1, 7); // the same copy is no second reading
    CHECK(!v.Claim(0));
    v.Read(2, 7);
    CHECK(v.Claim(0) && v.Claim(0)->subject == 7 && v.Claim(0)->page == nav::Residents && !v.Doubting());
    v.Read(3, std::nullopt); // a bubble over the card: nothing, then the same one at once
    CHECK(!v.Claim(0));
    v.Read(4, 7);
    CHECK(v.Claim(0));
    v.Read(5, 9); // someone else, once, then nobody, then once again: two readings in a row or nothing
    CHECK(!v.Claim(0));
    v.Read(6, std::nullopt);
    v.Read(7, 9);
    CHECK(!v.Claim(0));
    v.Read(5, 9); // a late answer
    CHECK(!v.Claim(0));
    v.Read(8, 9);
    CHECK(v.Claim(0) && v.Claim(0)->subject == 9);
    v.Forget();
    v.Read(9, 9);
    CHECK(!v.Claim(0));

    // A name clearly written that is nobody's: it ends that visit, and nothing else.
    constexpr int Facing = int(tlc::Screen::MiiTouch) + 1;
    v.Read(10, 9);
    v.Read(11, std::nullopt, 77);
    CHECK(v.Claim(Facing) && v.Claim(Facing)->kind == 0 && v.Claim(Facing)->sample == 11);
    CHECK(!v.Claim(0) && !v.Claim(int(tlc::Screen::ShopClothes) + 1));
    v.Read(12, std::nullopt, 78); // other letters: it starts again
    CHECK(!v.Claim(Facing));
    v.Read(13, std::nullopt, 78);
    CHECK(v.Claim(Facing) && v.Claim(Facing)->sample == 13);
    v.Read(14, std::nullopt);
    CHECK(!v.Claim(Facing));

    // The pages. One picture every 600 ms; `say` is what it shows for `ms`.
    struct Game {
        nav::ContextNav n;
        nav::Us now = 10'000'000;
        std::uint64_t sample = 0;
        int page = nav::Items;
        Game() { n.Start(page); }
        static nav::Claim Who(std::uint32_t slot, std::uint64_t s) {
            return {int(tlc::Screen::MiiTouch) + 1, nav::Residents, 1, 0, nav::ShopHold, s, slot};
        }
        void Run(int ms, std::optional<nav::Claim> say, bool locked = false, bool finger = false) {
            for (int t = 0; t < ms; t += 20, now += 20 * nav::Ms) {
                if (t % 600 == 0)
                    ++sample;
                if (say)
                    say->sample = sample;
                page = n.Step(now, say, page, locked, finger);
            }
        }
    };
    const nav::Claim nothing{};
    {
        Game g;
        g.Run(2000, nothing);
        CHECK(g.page == nav::Items && !g.n.Subject(nav::Residents));
        g.Run(200, Game::Who(3, 0));
        CHECK(g.page == nav::Residents && g.n.Subject(nav::Residents) == 3u);
        g.Run(20'000, std::nullopt); // a conversation
        CHECK(g.page == nav::Residents && g.n.Subject(nav::Residents) == 3u);
        g.Run(200, Game::Who(5, 0)); // another one, the page stays
        CHECK(g.page == nav::Residents && g.n.Subject(nav::Residents) == 5u);
        g.Run(500, nothing);
        CHECK(g.page == nav::Residents);
        g.Run(1000, nothing); // two readings and 600 ms: the player's own tab
        CHECK(g.page == nav::Items && !g.n.Subject(nav::Residents) && g.n.Home() == nav::Items);
    }
    { // the whole visit, copy after copy, as the module adds it up
        const auto play = [](std::initializer_list<std::pair<std::optional<std::uint32_t>, std::uint64_t>> copies, bool locked = false) {
            Game g;
            tlc::seen::Visit visit;
            std::uint64_t copy = 0;
            std::string pages;
            for (const auto& [slot, stranger] : copies) {
                visit.Read(++copy, slot, stranger);
                for (int t = 0; t < 520; t += 20, g.now += 20 * nav::Ms) {
                    g.page = g.n.Step(g.now, visit.Claim(g.n.Context()), g.page, locked, false);
                    const auto who = g.n.Subject(nav::Residents);
                    const auto shown = std::string(1, who ? char('0' + *who) : g.n.Page() == nav::Residents ? '?' : '-');
                    if (pages.empty() || !pages.ends_with(shown))
                        pages += shown;
                }
            }
            return pages;
        };
        const std::optional<std::uint32_t> none;
        CHECK(play({{3, 0}, {3, 0}, {none, 70}, {none, 70}, {none, 70}}) == "-3?-"); // someone new: the sheet goes, then the page, a tick later
        CHECK(play({{3, 0}, {3, 0}, {none, 70}, {none, 0}, {none, 70}, {none, 0}, {none, 0}}) == "-3"); // never twice in a row
        CHECK(play({{3, 0}, {3, 0}, {none, 70}, {none, 71}, {none, 72}, {none, 73}}) == "-3"); // never the same twice: a fade
        CHECK(play({{3, 0}, {3, 0}, {none, 0}, {none, 0}, {none, 0}, {3, 0}}) == "-3"); // speech, the hand over the name
        CHECK(play({{3, 0}, {3, 0}, {5, 0}, {5, 0}}) == "-35"); // the one after is known: no other page in between
        CHECK(play({{3, 0}, {3, 0}, {none, 70}, {5, 0}, {5, 0}}) == "-35");
        CHECK(play({{3, 0}, {3, 0}, {none, 70}, {none, 70}, {none, 70}, {5, 0}, {5, 0}}) == "-3?-5");
        CHECK(play({{none, 70}, {none, 70}, {none, 70}, {none, 70}}) == "-"); // with nobody before
        CHECK(play({{3, 0}, {3, 0}, {none, 70}, {none, 70}, {none, 70}}, true) == "-");
    }
    { // the news start over a visit: their page, nobody followed, then the player's own tab; the resident again: their sheet
        Game g;
        g.Run(1000, Game::Who(3, 0));
        const auto news = *nav::ClaimOf(tlc::Screen::News, 0);
        g.Run(200, news);
        CHECK(g.page == nav::News && !g.n.Subject(nav::Residents));
        g.Run(10'000, std::nullopt), g.Run(600, news);
        CHECK(g.page == nav::News);
        g.Run(200, Game::Who(3, 0));
        CHECK(g.page == nav::Residents && g.n.Subject(nav::Residents) == 3u);
        g.Run(600, news), g.Run(2000, nothing);
        CHECK(g.page == nav::Items && g.n.Home() == nav::Items);
        g.Run(1000, Game::Who(3, 0)), g.Run(3000, news, true); // locked on the sheet: it stays; opened, the news
        CHECK(g.page == nav::Residents && g.n.Subject(nav::Residents) == std::nullopt);
        g.Run(200, news);
        CHECK(g.page == nav::News);
    }
    { // never back: 30 s without a readable picture end it
        Game g;
        g.Run(200, Game::Who(3, 0));
        g.Run(31'000, std::nullopt);
        CHECK(g.page == nav::Items);
    }
    { // the lock, then a finger: nothing moves; open again, it does
        Game g;
        g.Run(3000, Game::Who(3, 0), true);
        CHECK(g.page == nav::Items);
        g.Run(1000, Game::Who(3, 0), false, true);
        CHECK(g.page == nav::Items);
        g.Run(2000, Game::Who(3, 0));
        CHECK(g.page == nav::Residents);
        g.Run(3000, nothing, true); // shut meanwhile: it stays
        CHECK(g.page == nav::Residents);
        g.Run(200, nothing);
        CHECK(g.page == nav::Items);
    }
    { // the player goes elsewhere: not again for this resident, but for another
        Game g;
        g.Run(200, Game::Who(3, 0));
        g.n.Tab(g.now, nav::Island);
        g.page = nav::Island;
        g.Run(5000, Game::Who(3, 0));
        CHECK(g.page == nav::Island);
        g.Run(200, Game::Who(4, 0));
        CHECK(g.page == nav::Residents && g.n.Subject(nav::Residents) == 4u);
        g.Run(2000, nothing);
        CHECK(g.page == nav::Island);
    }
    { // the player opens another sheet on that page: it is theirs, also after the visit
        Game g;
        g.Run(200, Game::Who(3, 0));
        g.n.Touched(g.now);
        g.n.Keep();
        g.Run(4000, Game::Who(3, 0));
        CHECK(g.page == nav::Residents && !g.n.Subject(nav::Residents));
        g.Run(3000, nothing);
        CHECK(g.page == nav::Residents && g.n.Home() == nav::Residents);
    }
    // The large card of what a resident wears: inside it, apart from each other, and each under its own finger.
    CHECK(tlc::OutfitIconRect(1, 0, true).side == 286); // a whole outfit: the place of four pieces
    for (std::size_t n = 1; n <= tlc::OutfitIconMax; ++n)
        for (std::size_t i = 0; i < n; ++i) {
            const auto a = tlc::OutfitIconRect(n, i, true);
            CHECK(a.side > 0 && a.x >= tlc::OutfitLeft && a.x + a.side <= tlc::OutfitLeft + tlc::OutfitWidth);
            CHECK(a.y > tlc::OutfitTop && a.y + a.side < tlc::OutfitTop + tlc::OutfitLargeHeight);
            CHECK(tlc::OutfitPieceAt(n, a.x + a.side / 2, a.y + a.side / 2, true) == i);
        }
}

// The whole module, on the real save: what the game's card, a shop and two taps in a row do on the screen.
void TestLive(const char* save_dir, const char* romfs) {
    namespace nav = tlc::nav;
    static constexpr std::array Names{"ile", "habitants", "relations", "objets", "batir", "boutique", "atelier", "news", "journal", "dessin", "mii", "logo"};
    const std::filesystem::path dir{save_dir};
    std::map<std::string, Bytes> files{{"Player.sav", Slurp(dir / "Player.sav")}, {"Mii.sav", Slurp(dir / "Mii.sav")}, {"Map.sav", Slurp(dir / "Map.sav")}};
    const auto mii = tlc::SaveContainer::Parse(files["Mii.sav"]);
    const auto map = tlc::SaveContainer::Parse(files["Map.sav"]); // [LIVE] where their houses are
    const auto island = mii ? tlc::DecodeIsland(nullptr, &*mii, map ? &*map : nullptr) : tlc::Island{};
    CHECK(island.residents && island.residents->size() >= 3);
    if (!island.residents || island.residents->size() < 3)
        return;
    const auto& people = *island.residents;
    for (const auto& r : people) { // everyone but the first has something to say, for as long as one likes
        if (&r == &people.front()) {
            studio_test::Set(files["Mii.sav"], "Mii.Trouble.Info.Id", r.slot, 0);
            continue;
        }
        studio_test::Set(files["Mii.sav"], "Mii.Trouble.Info.Id", r.slot, tlc::Murmur3("Normal"));
        studio_test::Set(files["Mii.sav"], "Mii.Trouble.Info.EndGameTime", r.slot * 2, 0);
        studio_test::Set(files["Mii.sav"], "Mii.Trouble.Info.EndGameTime", r.slot * 2 + 1, 0);
    }
    // Their faces are made up, under the names the module gives to its files (PortraitKey): they walk.
    const auto digest = [](std::string_view island_name, std::uint32_t slot, std::string_view name) {
        std::uint64_t hash = 0xCBF29CE484222325ull;
        const auto byte = [&](std::uint8_t b) { hash = (hash ^ b) * 0x100000001B3ull; };
        const auto number = [&](std::uint64_t n) {
            for (int i = 0; i < 8; ++i)
                byte(std::uint8_t(n >> (8 * i)));
        };
        const auto text = [&](std::string_view s) {
            number(s.size());
            for (const char c : s)
                byte(std::uint8_t(c));
        };
        text(island_name), number(slot), text(name);
        return hash;
    };
    const auto own = std::filesystem::temp_directory_path() / "tlc_live";
    std::error_code error;
    std::filesystem::remove_all(own, error);
    std::filesystem::create_directories(own / "portraits");
    {
        const auto player = tlc::SaveContainer::Parse(files["Player.sav"]);
        const auto named = tlc::DecodeIsland(player ? &*player : nullptr, &*mii, nullptr);
        for (const auto& r : people)
            CHECK(tlc::SavePortrait(own / "portraits", digest(named.name.value_or(""), r.slot, r.name), walk_test::Portrait({84, 54, 40})));
    }
    SetPortraitFolder(own / "portraits");
    {
        context_test::ModuleRun m;
        // [LIVE] The first one is outside in the game, before their house; the others are in.
        live_test::Game game;
        const auto out = [&](std::size_t i, float dx) {
            CHECK(people[i].house.has_value());
            if (!people[i].house)
                return;
            game.Out(people[i].slot, tlc::live::Utf16(people[i].name), float(people[i].house->x) + dx, float(people[i].house->y) + 4);
        };
        out(0, 0.5f);
        game.Host(m.host);
        m.frame = context_test::Hud();
        m.host.UseRomfs(romfs);
        m.host.Put(files);
        eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH)->configure(m.inst, &m.host.save);
        EdenDsmodHostExtensions base{};
        base.struct_size = sizeof base;
        base.decode_astc = &EdenAstc;
        m.ext->configure(m.inst, &base);
        tour_test::Pictures pictures;
        std::optional<std::int64_t> reset;
        int bubbles = 0, bare = 0, wrong = 0;
        std::optional<std::uint32_t> only; // the one sheet that may be seen
        const auto tick = [&](int count, bool work = true) {
            for (int i = 0; i < count; ++i) {
                const int was = m.binds.page;
                m.Tick();
                auto& v = m.host.ints;
                if (m.binds.page != was)
                    return; // what was published is of the page before
                if (was == nav::Island && v["map.reset"] != reset) { // the host goes where it is told, and says so
                    reset = v["map.reset"];
                    const double z = std::clamp(m.host.floats["map.zoom"], 1., 3.);
                    m.host.views["@view_zoom:terrain"] = z;
                    m.host.views["@view_pan_x:terrain"] = std::clamp((m.host.floats["map.cx"] - .5 / z) * 1200, 0., 1200 * (1 - 1 / z));
                    m.host.views["@view_pan_y:terrain"] = std::clamp((m.host.floats["map.cy"] - .5 / z) * 800, 0., 800 * (1 - 1 / z));
                }
                for (int b = 0; was == nav::Island && b < v["walk.bubble_count"]; ++b) {
                    ++bubbles;
                    bare += v["bubble" + std::to_string(b) + ".fx"] > v["ui.fx"];
                }
                const bool curtain = v["wave.shut_a"] || v["wave.shut_b"]; // the wave is shut over the page: nothing of it is seen
                wrong += was == nav::Residents && only && !curtain && v["sel.fx"] > 0 && v["sel.slot"] != *only;
                pictures.Ask(ShownPictures(m.host));
                for (int n = 0; work && n < 4; ++n)
                    pictures.Work(*m.ext, m.inst, m.host);
                std::this_thread::sleep_for(std::chrono::milliseconds(8));
            }
        };
        const auto until = [&](int seconds, auto done) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
            while (!done() && std::chrono::steady_clock::now() < end)
                tick(1);
            return done();
        };
        const auto on = [&](int page) { return [&m, page] { return m.binds.page == page; }; };
        auto& v = m.host.ints;
        tick(1);
        CHECK(m.ext->on_action(m.inst, "logo_skip", 0) && until(10, on(nav::Island)));
        CHECK(until(200, [&] { return v["walk.count"] > 0 && v["walk.bubble_count"] > 0; }));
        tick(60);
        bubbles = 0;
        CHECK(v["walk.count"] == 1 && v["walk.bubble_count"] > 0 && m.host.Logged("TLC live: right, 1 of "));

        // A building, then at once a resident: the last tap wins, the building's card does not come over theirs.
        const auto tap = [&](std::int64_t x, std::int64_t y) { return m.ext->on_action(m.inst, "map_tap", x << 32 | y); };
        bool found = false;
        for (std::int64_t y = 20; y < 800 && !found; y += 40)
            for (std::int64_t x = 20; x < 1200 && !found; x += 40) {
                bool beside = true;
                for (int i = 0; i < v["walk.count"]; ++i)
                    beside &= std::abs(x - v["walk" + std::to_string(i) + ".x"] - 23) > 60 || std::abs(y - v["walk" + std::to_string(i) + ".y"] - 36) > 80;
                if (!beside)
                    continue;
                tap(x, y);
                tick(1, false);
                found = m.host.texts.contains("map.card_next") && !pictures.Has(m.host.texts["map.card_next"]);
                if (!found && m.host.texts.contains("map.card_next"))
                    m.ext->on_action(m.inst, "place_close", 0), tick(30);
            }
        CHECK(found);
        CHECK(tap(v["walk0.x"] + 23, v["walk0.y"] + 36));
        bool both = false;
        for (int i = 0; i < 120; ++i)
            tick(1), both |= v["map.has_card"] != 0;
        CHECK(!both && v["map.mii_live"] == 1);
        tap(1190, 790);
        tick(60);
        // A bubble, then the marker on its left: the same small card, of that resident; the house below is a sheet.
        const auto bubble_at = [&](int b) {
            const auto name = "bubble" + std::to_string(b);
            return std::pair{v[name + ".x"] + 37, v[name + ".y"] + 37};
        };
        for (const bool marker : {false, true}) {
            CHECK(v["walk.bubble_count"] > 0 && v["map.has_mii"] == 0);
            const auto zoom = m.host.views["@view_zoom:terrain"];
            const auto [x, y] = bubble_at(0);
            const auto before = reset;
            CHECK(tap(x - (marker ? std::int64_t(15 * zoom) : 0), y + (marker ? std::int64_t(12 * zoom) : 0)));
            CHECK(until(5, [&] { return v["map.mii_live"] == 1; }) && reset != before && m.binds.page == nav::Island);
            CHECK(m.host.views["@view_zoom:terrain"] == tlc::living::VisitZoom && v["walk.bubble_count"] > 0);
            tap(1190, 790);
            CHECK(until(5, [&] { return v["map.has_mii"] == 0; }));
            tick(60);
            CHECK(std::abs(m.host.views["@view_zoom:terrain"] - zoom) < 0.01); // the map went back
        }
        {   // [LIVE] One comes out with something to say: their bubble goes with them. In again. Then the memory cannot be read: all at home.
            const auto bubbles_before = v["walk.bubble_count"];
            out(1, 1.5f);
            CHECK(until(20, [&] { return v["walk.count"] == 2; }));
            tick(30);
            CHECK(v["walk.bubble_count"] == bubbles_before);
            const auto x = v["walk1.x"] + v["walk0.x"];
            for (int i = 0; i < 100; ++i) // 0.6 cell a second
                game.Move(people[1].slot, float(people[1].house->x) + 1.5f + 0.01f * float(i), float(people[1].house->y) + 4, 1, 0), tick(1);
            CHECK(v["walk1.x"] + v["walk0.x"] > x);
            game.In(people[1].slot);
            CHECK(until(20, [&] { return v["walk.count"] == 1; }));
            game.absent = live_test::Game::Manager;
            CHECK(until(20, [&] { return v["walk.count"] == 0; }));
            game.absent = 0;
            CHECK(until(20, [&] { return v["walk.count"] == 1; }));
            tick(60);
            // The game shows a room: its list still has the one outside, who is at home on the map; back on the island, outside.
            m.frame = context_test::Room();
            CHECK(until(5, [&] { return v["walk.count"] == 0; }));
            for (int i = 0; i < 200; ++i)
                tick(1), CHECK(v["walk.count"] == 0);
            for (int i = 0; i < 3; ++i) { // a pause, as when the second screen was hidden: still in that room until a picture says otherwise
                std::this_thread::sleep_for(std::chrono::milliseconds(700));
                for (int n = 0; n < 60; ++n)
                    tick(1), CHECK(v["walk.count"] == 0);
            }
            CHECK(m.host.Logged("TLC live: right; in a house, 1 of "));
            m.frame = context_test::Hud();
            CHECK(until(20, [&] { return v["walk.count"] == 1; }));
            tick(60);
        }

        // Another sheet was the last one open: turned to for the one the game shows, the page never shows it.
        const auto art = tlc::GameArt::Load([&](const std::string& path) -> std::optional<tlc::ByteVector> {
            auto data = Slurp(std::filesystem::path{romfs} / path);
            return data.empty() ? std::nullopt : std::optional{tlc::ByteVector(data.begin(), data.end())};
        });
        CHECK(art != nullptr);
        const auto card = [&](std::size_t i) {
            m.frame = Bytes(tlc::FrameBytes, 90);
            PaintCard(m.frame, tlc::CardNames::Draw(*art, people[i].name), int(i));
        };
        CHECK(m.ext->on_action(m.inst, "tab", nav::Residents) && until(5, on(nav::Residents)));
        CHECK(m.ext->on_action(m.inst, "resident_open", 1));
        CHECK(until(20, [&] { return v["sel.slot"] == people[1].slot && v["sel.fx"] == 255; }));
        CHECK(m.ext->on_action(m.inst, "tab", nav::Island) && until(5, on(nav::Island)));
        tick(60);
        only = people[2].slot;
        card(2);
        CHECK(until(10, on(nav::Residents)));
        CHECK(until(20, [&] { return v["sel.fx"] == 255 && v["sel.visit"] != 0; }) && v["sel.slot"] == *only && wrong == 0);
        // With someone who is not in the save: their name is whole, under the hand it is not. The sheet goes with the page.
        const auto facing = [&](const std::string& name) {
            context_test::Image scene;
            scene.Discs();
            m.frame = scene.rgba;
            PaintCard(m.frame, tlc::CardNames::Draw(*art, name), 5);
        };
        facing(people[2].name);
        tick(120);
        CHECK(m.binds.page == nav::Residents && v["sel.slot"] == *only);
        facing("Wxyz");
        for (int y = 84; y < 150; ++y) // the hand
            for (int x = 296; x < 330; ++x)
                for (int k = 0; k < 3; ++k)
                    m.frame[(std::size_t(y) * 1920 + std::size_t(x)) * 4 + std::size_t(k)] = x < 300 || y < 88 ? std::array{0, 34, 64}[std::size_t(k)] : 255;
        tick(240);
        CHECK(m.binds.page == nav::Residents && v["sel.slot"] == *only);
        facing("Wxyz");
        CHECK(until(10, on(nav::Island)));
        tick(60);
        card(2);
        CHECK(until(10, on(nav::Residents)) && until(20, [&] { return v["sel.fx"] == 255 && v["sel.slot"] == *only; }) && wrong == 0);
        only.reset();
        // The news over that visit: at once, and the sheet that was there before comes back behind them; then, from the
        // island, their page is turned to with its wipe. Left by hand, it does not come again.
        m.frame = news_test::Studio(16);
        CHECK(until(5, on(nav::News)));
        CHECK(until(20, [&] { return v["news.ready"] == 1 && v["news.pane2"] == 0; }) && v["fx.habitants"] == 0);
        m.frame = news_test::Report(500);
        tick(60);
        CHECK(m.binds.page == nav::News && v["sel.visit"] == 0);
        m.frame = context_test::Hud();
        CHECK(until(10, on(nav::Island)));
        tick(60);
        m.frame = news_test::Studio(16);
        bool ahead = false;
        CHECK(until(10 * Slow, [&] { return ahead |= v["kit.ahead"] == std::int64_t(tlc::news::Stills), m.binds.page == nav::News; }) && ahead);
        tick(3, false);
        CHECK(v["news.pane1"] == 1 && v["fx.news"] > 0);
        CHECK(m.ext->on_action(m.inst, "page_home", 0) && until(5, on(nav::Island)));
        tick(150);
        CHECK(m.binds.page == nav::Island && v["kit.ahead"] == 0);
        card(2);
        CHECK(until(10, on(nav::Residents)));
        // No copy of the game's picture any more: as for a shop, the page goes back by itself.
        m.host.frame = nullptr;
        const auto start = std::chrono::steady_clock::now();
        CHECK(until(40, on(nav::Island)));
        CHECK(std::chrono::steady_clock::now() - start > std::chrono::seconds(25)); // not at the first copy that fails
        m.frame = context_test::Hud();
        m.host.frame = &m.frame;
        tick(120);

        // A shop, then the plan: the page has what it opens with when it is turned to.
        m.frame = context_test::Shop(context_test::Papers[1]); // clothes: a save always has some
        CHECK(until(10, on(nav::Shop)));
        tick(1, false);
        CHECK(pictures.Has(m.host.texts["shop.paper"]) && pictures.Has(m.host.texts["shop.head"]));
        m.frame = context_test::Hud();
        CHECK(until(10, on(nav::Island)));
        tick(100);
        CHECK(m.ext->on_action(m.inst, "open_build", 0) && until(5, on(nav::Build)));
        tick(60);
        CHECK(m.ext->on_action(m.inst, "page_home", 0) && until(5, on(nav::Island)));
        tick(60);
        CHECK(m.ext->on_action(m.inst, "open_build", 0) && until(5, on(nav::Build)));
        tick(1, false);
        CHECK(pictures.Has(m.host.texts["build.f0.src"]));
        CHECK(bubbles > 100 && bare == 0);
        std::printf("live: %d bubbles seen, %zu pictures asked for at most\n", bubbles, pictures.most);
    }
    { // The game blinks its strokes over the first one, who is outside: so do we, over their head, and the number of Y has them.
        std::vector<tlc::live::Who> who;
        for (const auto& r : people)
            who.push_back({r.slot, tlc::live::Utf16(r.name)});
        live_test::Data d{{&files["Player.sav"], &files["Mii.sav"], &files["Map.sav"]}, who};
        context_test::ModuleRun m; // after it: its threads read that memory to the end
        d.game.Out(people[0].slot, who[0].name, float(people[0].house->x) + .5f, float(people[0].house->y) + 4);
        d.game.Host(m.host);
        m.frame = context_test::Hud();
        m.host.UseRomfs(romfs);
        m.host.Put(files);
        eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH)->configure(m.inst, &m.host.save);
        EdenDsmodHostExtensions base{};
        base.struct_size = sizeof base;
        base.decode_astc = &EdenAstc;
        m.ext->configure(m.inst, &base);
        tour_test::Pictures pictures;
        auto& v = m.host.ints;
        const auto until = [&](int seconds, auto done) {
            const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
            while (!done() && std::chrono::steady_clock::now() < end) {
                m.Tick();
                if (m.binds.page == nav::Island) // the whole map, as the host shows it
                    m.host.views["@view_zoom:terrain"] = 1, m.host.views["@view_pan_x:terrain"] = 0, m.host.views["@view_pan_y:terrain"] = 0;
                pictures.Ask(ShownPictures(m.host));
                for (int n = 0; n < 4; ++n)
                    pictures.Work(*m.ext, m.inst, m.host);
                std::this_thread::sleep_for(std::chrono::milliseconds(8));
            }
            return done();
        };
        const auto sign = [&](const char* kind) {
            for (int b = 0; b < v["walk.bubble_count"]; ++b)
                if (m.host.texts["bubble" + std::to_string(b) + ".src"].starts_with(std::string(tlc::signs::SignKey) + kind))
                    return b;
            return -1;
        };
        until(1, [] { return false; });
        m.ext->on_action(m.inst, "logo_skip", 0);
        CHECK(until(200, [&] { return v["walk.count"] == 1; })); // nobody has anything to say in that memory
        until(3, [] { return false; });
        std::printf("signs: %lld outside, %lld bubbles, Y %lld\n", (long long)v["walk.count"], (long long)v["walk.bubble_count"], (long long)v["map.tour"]);
        CHECK(sign("") < 0 && v["map.tour"] == 0);
        d.Play(0, {"Feeling", "BVIconAIMiniGame"});
        CHECK(until(10, [&] { return sign("1:") >= 0; }) && v["map.tour"] == 1 && m.host.texts["map.tour_src"] == "module:tlc:tour:1");
        const auto name = "bubble" + std::to_string(sign("1:"));
        std::printf("signs: figure %lld,%lld, strokes %lld,%lld, scale %lld, figures %lld\n", (long long)v["walk0.x"], (long long)v["walk0.y"], (long long)v[name + ".x"],
                    (long long)v[name + ".y"], (long long)v[name + ".s"], (long long)v["walk.s"]);
        CHECK(std::abs(v[name + ".x"] + 37 - v["walk0.x"] - 23) < 12 && v[name + ".y"] + 37 < v["walk0.y"] + 30);
        std::set<std::string> drawings;
        bool dark = false, bright = false;
        for (int i = 0; i < 200; ++i)
            until(0, [] { return true; }), m.Tick(), std::this_thread::sleep_for(std::chrono::milliseconds(8)),
                drawings.insert(m.host.texts[name + ".src"]), dark |= v[name + ".fx"] == 0,
                bright |= v[name + ".fx"] == 255;
        std::printf("signs: %zu drawings\n", drawings.size());
        CHECK(drawings.size() >= 3 && dark && bright);
        d.Play(0, {"Feeling"});
        CHECK(until(10, [&] { return sign("") < 0; }) && v["map.tour"] == 0);
        // Something is built and nothing is saved: the map has it all the same, once. A map that is nearly empty is being loaded.
        const auto map = tlc::SaveContainer::Parse(files["Map.sav"]);
        const auto keys = *map->Words("MapObject.ActorKey"), columns = *map->Words("MapObject.Location.GridPosX");
        const auto from = std::size_t(std::ranges::find_if(keys, [](auto k) { return k != 0; }) - keys.begin());
        const auto to = std::size_t(std::ranges::find(keys, 0u) - keys.begin());
        const auto generation = v["tlc.generation"];
        until(8, [] { return false; });
        CHECK(v["tlc.generation"] == generation);
        d.Set("MapObject.Location.GridPosX", columns[from] + 3, to), d.Set("MapObject.Location.GridPosY", (*map->Words("MapObject.Location.GridPosY"))[from], to);
        d.Set("MapObject.ActorKey", keys[from], to);
        const auto drawn = [&] { return std::ranges::count_if(m.host.log, [](const std::string& l) { return l.starts_with("TLC map drawn"); }); };
        const auto before = drawn();
        CHECK(until(20, [&] { return drawn() > before; }));
        until(12, [] { return false; });
        std::printf("built: map drawn %lld times, generation %lld\n", (long long)(drawn() - before), (long long)v["tlc.generation"]);
        CHECK(v["tlc.generation"] == generation && m.binds.page == nav::Island && v["walk.count"] == 1 && drawn() - before <= 2);
        for (std::size_t i = 0; i < keys.size(); ++i)
            d.Set("MapObject.ActorKey", 0u, i);
        const auto after = drawn();
        until(12, [] { return false; });
        CHECK(drawn() == after);
    }
    SetPortraitFolder("");
    std::filesystem::remove_all(own, error);
}

void TestSeen(const char* save_dir, const char* romfs) {
    if (save_dir && romfs)
        TestLive(save_dir, romfs);
    TestThoughts(romfs);
    TestVisit();
    TestCardNames(romfs);
}
