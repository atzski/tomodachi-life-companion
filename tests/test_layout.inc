// SPDX-License-Identifier: GPL-3.0-or-later
// The layout of 0.6.0 (D16): the island's title as the game writes it, and the sizes of the frame,
// the title and the rows. Made-up names only.

// Pixels of `pic` with some opacity, in the columns [x0, x1).
std::size_t InkBetween(const tlc::Picture& pic, int x0, int x1) {
    std::size_t n = 0;
    for (int y = 0; y < int(pic.height); ++y)
        for (int x = x0; x < x1; ++x)
            n += pic.rgba[(std::size_t(y) * pic.width + std::size_t(x)) * 4 + 3] != 0;
    return n;
}

void TestLayout(const char* romfs) {
    // A capital at the head of the line, as the game does: ASCII and the Latin-1 letters of UTF-8.
    CHECK(tlc::UpperFirst("île") == "Île" && tlc::UpperFirst("àb") == "Àb" && tlc::UpperFirst("ébc") == "Ébc");
    CHECK(tlc::UpperFirst("abc") == "Abc" && tlc::UpperFirst("Île") == "Île" && tlc::UpperFirst("") == "");
    CHECK(tlc::UpperFirst("œuf") == "Œuf" && tlc::UpperFirst("ñu") == "Ñu" && tlc::UpperFirst("\xC5") == "\xC5");
    CHECK(tlc::UpperFirst("÷") == "÷" && tlc::UpperFirst("1a") == "1a" && tlc::UpperFirst("\xC3") == "\xC3");
    // The game's text, its one tag replaced by the name; without the game's words, the name alone.
    CHECK(tlc::IslandTitleText({}, "nom") == "Nom");
    CHECK(tlc::IslandTitleText({{"Menu_IslandInfo_00/IslandName", "é \x01"}}, "Nom") == "É Nom");
    CHECK(tlc::IslandTitleText({{"Menu_IslandInfo_00/IslandName", "\x01 Island"}}, "nom") == "Nom Island");
    CHECK(tlc::IslandTitleText({{"Menu_IslandInfo_00/IslandName", "\x01"}}, "Nom") == "Nom");
    CHECK(tlc::IslandTitleText({{"Menu_IslandInfo_00/IslandName", "\x01 \x01"}}, "Nom") == "Nom"); // not guessed at
    CHECK(tlc::IslandTitleText({{"Menu_IslandInfo_00/IslandName", "sans balise"}}, "Nom") == "Nom");
    // The page fits: frame and title over the map, rows in their column, above the tabs.
    static_assert(tlc::TitleWidth == 1200 && tlc::MapFrameWidth == 1216 && 8 + tlc::MapFrameHeight <= 948);
    static_assert(tlc::ListRowWidth + 16 <= 300 && tlc::ListRowHeight <= 88);
    static_assert(tlc::FieldY + tlc::FieldHeight + 24 < tlc::RelationsHeight - 34);

    if (!romfs)
        return;
    const auto read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        auto data = Slurp(std::filesystem::path{romfs} / path);
        return data.empty() ? std::nullopt : std::optional{tlc::ByteVector(data.begin(), data.end())};
    };
    const auto art = tlc::GameArt::Load(read, nullptr, tlc::Lang::EUfr);
    CHECK(art != nullptr);
    if (!art)
        return;
    const auto words = tlc::GameArt::LoadWords(read, "EUfr");
    CHECK(words.contains("Menu_IslandInfo_00/IslandName"));
    if (const auto it = words.find("Menu_IslandInfo_00/IslandName"); it != words.end())
        CHECK(std::ranges::count(it->second, '\x01') == 1);
    tlc::Island island;
    island.language = "EUfr";
    island.in_euros = true;
    island.money_raw = 10600;
    // Name unknown: the money alone, on the right.
    auto title = art->IslandTitle(island, words);
    CHECK(title.width == tlc::TitleWidth && title.height == tlc::TitleHeight);
    CHECK(InkBetween(title, 0, tlc::TitleWidth / 2) == 0 && InkBetween(title, tlc::TitleWidth / 2, tlc::TitleWidth) > 0);
    island.name = "Nom";
    title = art->IslandTitle(island, words);
    CHECK(InkBetween(title, 0, tlc::TitleWidth / 2) > 0);
    island.money_raw.reset(); // money unknown: the name alone
    title = art->IslandTitle(island, words);
    CHECK(InkBetween(title, 0, tlc::TitleWidth / 2) > 0 && InkBetween(title, tlc::TitleWidth * 3 / 4, tlc::TitleWidth) == 0);
    const auto frame = art->MapFrame();
    CHECK(frame.width == tlc::MapFrameWidth && frame.height == tlc::MapFrameHeight);
    tlc::Resident r{};
    r.name = "Habitant";
    r.satisfaction_level = 3;
    const auto row = art->Row(r, nullptr, false, words);
    CHECK(row.width == tlc::ListRowWidth && row.height == tlc::ListRowHeight);
    // How high the ink of the name is, and where it ends.
    const auto name = [&](const char* text) {
        r.name = text;
        const auto p = art->Row(r, nullptr, false, words);
        int top = 99, bottom = 0, end = 0;
        for (int y = 8; y < 42; ++y)
            for (int x = 60; x < tlc::ListRowWidth - 6; ++x)
                if (p.rgba[(std::size_t(y) * p.width + std::size_t(x)) * 4] < 60)
                    top = std::min(top, y), bottom = std::max(bottom, y), end = std::max(end, x);
        return std::pair{bottom - top + 1, end};
    };
    r.trouble = 1; // room for the bubble
    const auto [whole, whole_end] = name("Habitant");
    const auto [cut, cut_end] = name("Habitant-Habitante Habitantissime");
    CHECK(cut > whole / 2 && cut < whole && cut_end <= 226 && cut_end > 190);

    // The tabs: at rest, only the word, through which the pattern of the bar is seen; all of them at one size.
    const std::array<std::string, 4> labels{"Insel", "Bewohner", "Beziehungen", "Objekte"};
    const auto clear = [](const tlc::Picture& p) { return std::size_t(std::count_if(p.rgba.begin(), p.rgba.end(), [n = 0](std::uint8_t v) mutable { return n++ % 4 == 3 && v == 0; })); };
    for (std::size_t i = 0; i < labels.size(); ++i) {
        const auto off = art->Tab(labels, i, false), on = art->Tab(labels, i, true);
        const std::size_t all = std::size_t(off.width) * off.height, middle = (std::size_t(off.height / 5) * off.width + off.width / 2) * 4 + 3; // above the word
        CHECK(clear(off) > all / 2 && clear(on) < all / 3 && off.rgba[middle] == 0 && on.rgba[middle] == 255);
    }
    const std::array<std::string, 4> brief{"Insel", "B", "B", "O"};
    CHECK(clear(art->Tab(labels, 0, false)) > clear(art->Tab(brief, 0, false))); // the longest word decides for them

    // The character's two words stay on the card, whatever the language.
    for (const auto lang : {tlc::Lang::EUfr, tlc::Lang::EUde, tlc::Lang::EUnl}) {
        const auto there = tlc::GameArt::Load(read, nullptr, lang);
        const auto said = tlc::GameArt::LoadWords(read, tlc::CodeOf(lang));
        CHECK(there != nullptr);
        for (std::uint8_t kind = 0; there && kind < 16; ++kind) {
            tlc::Resident one{};
            one.name = "Nom";
            one.personality = kind;
            const auto sheet = there->Sheet(one, nullptr, false, said, {}, {});
            int beyond = 0;
            for (int y = 2; y < 48; ++y)
                for (int x = 584; x < 600; ++x)
                    beyond += sheet.rgba[(std::size_t(y) * sheet.width + std::size_t(x)) * 4 + 3] > 0;
            CHECK(beyond == 0);
        }
    }
}
