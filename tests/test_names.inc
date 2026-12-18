// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. Package E: the game's names as shown.
// Our own words, then the player's RomFS when given: counts only, no word of the game is printed.

namespace names_test {

// A control tag of a .msbt text: group, type, then `params` bytes the reader must jump over.
std::u16string Tag(char16_t group, char16_t type, char16_t params = 0) {
    return std::u16string{u'\x0E', group, type, params} + std::u16string(params / 2, u'\x0E');
}

void TestWords() {
    using tlc::ShownName;
    CHECK(ShownName("œuf") == "Œuf" && ShownName("éclair") == "Éclair" && ShownName("ñandu") == "Ñandu");
    CHECK(ShownName(" deux mots ") == "Deux mots" && ShownName("Déjà") == "Déjà" && ShownName("Œil") == "Œil");
    CHECK(ShownName("3D") == "3D" && ShownName("\"Mot\"") == "\"Mot\"" && ShownName("'mot'") == "'mot'");
    CHECK(ShownName("にほん") == "にほん" && ShownName("\xC5") == "\xC5" && ShownName("\xC5\x94") == "\xC5\x94");
    CHECK(!ShownName("") && !ShownName("  ") && !ShownName("\x01") && !ShownName("Magasin de \x01"));
}

void TestTags() {
    // Silent: ruby (0, 0), pronunciation (group 6), grammar (group 201). Anything else is a hole.
    const std::u16string closing{u'\x0F', u'\x06', u'\x05'};
    const auto texts = tlc::MsbtTexts(catalog_test::Msbt({
        {"plain", u"mot"},
        {"ruby", Tag(0, 0, 6) + u"mot"},
        {"colour", Tag(0, 3, 2) + u"mot"},
        {"grammar", Tag(201, 0, 4) + u"mot"},
        {"article", Tag(201, 11) + u"mo" + Tag(201, 1, 2) + u"t"},
        {"spoken", u"mo" + Tag(6, 10, 4) + u"t"},
        {"closed", Tag(6, 5) + u"mo" + closing + u"t"},
        {"player", Tag(201, 0, 4) + Tag(5, 1) + u" mot"},
        {"island", u"mot " + Tag(2, 27)},
        {"number", u"mot " + Tag(100, 4, 8)},
        {"other", u"mot " + Tag(200, 0, 2)},
        {"cut", u"mot\x0E"},
    }));
    const auto is = [&](const char* label, const char* text) {
        const auto found = texts.find(label);
        return found != texts.end() && found->second == text;
    };
    CHECK(is("plain", "mot") && is("ruby", "mot") && is("grammar", "mot") && is("article", "mot"));
    CHECK(is("spoken", "mot") && is("closed", "mot"));
    CHECK(is("player", "\x01 mot") && is("island", "mot \x01") && is("number", "mot \x01") && is("other", "mot \x01"));
    CHECK(is("colour", "\x01mot") && texts.contains("cut"));
}

// The first letter of a UTF-8 text is a small Latin one (Latin-1, and any of Latin Extended-A but Œ).
bool StartsSmall(const std::string& s) {
    if (s.empty())
        return false;
    const auto a = std::uint8_t(s[0]), b = s.size() > 1 ? std::uint8_t(s[1]) : std::uint8_t{0};
    return (a >= 'a' && a <= 'z') || (a == 0xC3 && b >= 0x9F && b != 0xB7) ||
           ((a == 0xC4 || a == 0xC5) && !(a == 0xC5 && b == 0x92));
}

void TestReal(const std::filesystem::path& romfs) {
    const auto read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        auto file = Slurp(romfs / path);
        return file.empty() ? std::nullopt : std::optional{std::move(file)};
    };
    for (const char* language : {"EUfr", "EUen"}) {
        const auto catalog = tlc::Catalog::Load(read, language);
        CHECK(catalog.has_value());
        if (!catalog)
            continue;
        std::size_t raw_small = 0, small = 0, shown = 0, holes = 0, captions = 0, hidden = 0, wrong = 0;
        for (const auto& item : catalog->Items()) {
            if (item.name) {
                const bool hole = item.name->find('\x01') != std::string::npos;
                const auto name = tlc::ShownName(*item.name);
                raw_small += StartsSmall(tlc::PlainWord(*item.name));
                small += name && StartsSmall(*name);
                shown += name.has_value(), holes += hole;
                wrong += hole && name; // never a name with a hole
            }
            if (item.caption && !item.caption->empty()) {
                const bool seen = tlc::ShownCaption(*item.caption).has_value();
                ++captions, hidden += !seen;
                wrong += !seen && item.caption->find('\x01') == std::string::npos;
            }
        }
        std::printf("names %s: %zu shown, %zu small in the files, %zu still small, %zu with a hole; %zu of %zu "
                    "descriptions hidden\n",
                    language, shown, raw_small, small, holes, hidden, captions);
        CHECK(shown > 0 && small == 0 && wrong == 0);
    }
    // The two texts the module fills in itself keep their one tag, in every language of the game.
    int languages = 0;
    for (const auto& entry : std::filesystem::directory_iterator{romfs / "Mals"}) {
        const auto words = tlc::GameArt::LoadWords(read, entry.path().filename().string().substr(0, 4));
        for (const char* label : {"MiiTouch_MiiProfile_00/SatisfyLevel", "Menu_IslandInfo_00/IslandName"}) {
            const auto found = words.find(label);
            CHECK(found != words.end() && std::ranges::count(found->second, '\x01') == 1);
        }
        ++languages;
    }
    CHECK(languages > 0);

    // A word joiner leaves no trace; a non-breaking hyphen is in the game's font, not a '?'.
    const auto art = tlc::GameArt::Load(read);
    CHECK(art != nullptr);
    if (!art)
        return;
    const auto drawn = [&](const char* text) { return art->PieceBubble(std::string{text}).rgba; };
    CHECK(drawn("Ab\xE2\x81\xA0" "cd") == drawn("Abcd") && drawn("Abcd") != drawn("Ab cd"));
    CHECK(drawn("Ab\xE2\x80\x91" "cd") != drawn("Ab?cd") && drawn("Ab\xE2\x80\x91" "cd") != drawn("Abcd"));
}

} // namespace names_test

void TestNames(const char*, const char* romfs, const char*) {
    names_test::TestWords();
    names_test::TestTags();
    if (romfs)
        names_test::TestReal(romfs);
}
