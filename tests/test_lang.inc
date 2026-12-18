// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. [LANG] The language of the save and the
// companion's own words. That no other file holds a word of ours is checked by tools/build.py (check_words).

// A made-up save that tells this language.
std::map<std::string, Bytes> SaveIn(const char* code, std::uint32_t money) {
    auto save = SyntheticSave(money);
    const auto from = tlc::Murmur3("EUfr"), to = tlc::Murmur3(code);
    auto& player = save.at("Player.sav");
    int found = 0;
    for (std::size_t i = 0; i + 4 <= player.size(); ++i)
        if (std::memcmp(&player[i], &from, 4) == 0)
            std::memcpy(&player[i], &to, 4), ++found;
    CHECK(found == 1);
    return save;
}

// The save changes its language: what is on the page, and the pictures with words, follow it.
void TestLangModule(const char* romfs) {
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    const auto* save = eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH);
    FakeHost host;
    if (romfs)
        host.UseRomfs(romfs);
    host.no_models = true; // only words here
    void* inst = api->create(&host.api, "{}");
    save->configure(inst, &host.save);
    EdenDsmodHostExtensions base{};
    base.struct_size = sizeof base;
    base.decode_astc = &EdenAstc;
    ext->configure(inst, &base);
    api->sample(inst, &host.api);
    CHECK(host.ints["ui.lang"] == std::int64_t(tlc::DefaultLang)); // told from the first tick, before any save
    std::map<std::string, Received> sorts;
    std::set<std::string> rows;
    std::filesystem::path hidden = "nowhere";
    std::uint32_t money = 100;
    // Never half of it in the new language: on each tick, what names its language names the one of the page.
    const auto whole = [&] {
        const auto end = ":" + std::to_string(host.ints["ui.lang"]);
        for (const char* point : {"tab0.src", "tab1.src", "tab2.src", "tab3.src", "ui.button"})
            CHECK(!host.texts.contains(point) || host.texts[point].ends_with(end));
        return true;
    };
    std::string old_tab;
    for (const char* code : {"EUfr", "EUde", "JPja"}) {
        const auto lang = std::int64_t(*tlc::LangOf(code));
        const auto end = ":" + std::to_string(lang);
        host.Put(SaveIn(code, money += 100));
        CHECK(TickUntil(*api, inst, host, 10, [&] { return whole() && host.ints["tlc.ready"] == 1 && host.ints["ui.lang"] == lang; }));
        if (!romfs)
            continue;
        host.page = "habitants";
        CHECK(TickUntil(*api, inst, host, 20, [&] {
            whole();
            for (const auto& name : ShownPictures(host)) {
                Received pic;
                if (!name.empty())
                    ext->load_image(inst, &host.api, name.c_str(), &pic, &Sink);
            }
            return host.texts["tab1.src"].ends_with(":on" + end) && host.texts["ui.button"].ends_with(end) &&
                   host.texts.contains("r0.row");
        }));
        rows.insert(host.texts["r0.row"]);
        Received late; // a picture of the language before, asked for too late: none, not one in this language
        CHECK(old_tab.empty() || !ext->load_image(inst, &host.api, old_tab.c_str(), &late, &Sink));
        old_tab = host.texts["tab1.src"];
        for (int k = 0; k < int(tlc::ItemsSortCount); ++k) {
            const auto key = "module:tlc:sort:" + std::to_string(k) + end;
            CHECK(ext->load_image(inst, &host.api, key.c_str(), &sorts[key], &Sink));
        }
    }
    if (romfs) {
        CHECK(rows.size() == 3); // the same resident, another key
        CHECK(sorts["module:tlc:sort:0:6"].px != sorts["module:tlc:sort:0:7"].px); // the game's own word for the order
    }
    if (romfs) { // not a letter of the next language can be read: the one before stays, whole, on the new save
        host.only_base = true;
        std::swap(host.romfs, hidden);
        host.Put(SaveIn("KRko", money += 100));
        const auto heading = host.texts["tlc.heading"];
        CHECK(TickUntil(*api, inst, host, 10, [&] { return whole() && host.texts["tlc.heading"] != heading; }));
        CHECK(host.ints["ui.lang"] == std::int64_t(tlc::Lang::JPja));
        std::swap(host.romfs, hidden); // and follows as soon as they can
        host.Put(SaveIn("KRko", money += 100));
        CHECK(TickUntil(*api, inst, host, 10, [&] { return whole() && host.ints["ui.lang"] == std::int64_t(tlc::Lang::KRko); }));
    }
    api->destroy(inst);
}

// A made-up name drawn as the game draws it in its list is found among close ones; one that is not there is not.
bool NamesWork(const tlc::GameArt& art) {
    const auto label = [&](const std::string& name) {
        tlc::GameArt::Canvas c{art, 300, 64};
        c.Text(150.4f, 32.3f, name, {0.6f * 0.95f, tlc::draw::White}, 1, 260 * 0.95f);
        tlc::Mask out{c.w, c.h, {}, {}};
        for (const auto& p : c.px)
            out.r.push_back(std::uint8_t(std::lround(std::min(p.a, 1.f) * 255)));
        return out;
    };
    std::vector<std::string> names{"Zarbol", "Zarbo", "Zarb\xC3\xB4l"};
    switch (tlc::ScriptOf(art.Language())) {
    case tlc::Script::Latin: break;
    case tlc::Script::Korean: names.insert(names.end(), {"\xEB\x9E\x84\xEB\xB3\xB4", "\xEB\x9E\x80\xEB\xB3\xB4", "\xEB\x9E\x84\xEB\xB4\xB0"}); break;
    case tlc::Script::Japanese: names.insert(names.end(), {"\xE3\x81\xBD\xE3\x82\x8B", "\xE3\x81\xBC\xE3\x82\x8B", "\xE3\x83\x9D\xE3\x83\xAB"}); break;
    default: names.insert(names.end(), {"\xE7\x94\xB0\xE6\x9C\xA8", "\xE7\x94\xB1\xE6\x9C\xA8", "\xE7\x94\xB0\xE6\x9C\xAA"}); break;
    }
    for (std::size_t i = 0; i < names.size(); ++i) {
        if (tlc::WhichName(art, label(names[i]), names) != i)
            return false;
        auto others = names;
        others.erase(others.begin() + std::ptrdiff_t(i));
        if (tlc::WhichName(art, label(names[i]), others))
            return false;
    }
    return true;
}

// Our words beside the ones of the player's game, and the letters of each language in its fonts.
void TestLangGame(const char* romfs) {
    using tlc::Lang, tlc::Word;
    const auto read = catalog_test::FolderReader(romfs);
    const auto latin = tlc::GameArt::Load(read);
    CHECK(latin && latin->Language() == tlc::DefaultLang);
    if (!latin)
        return;
    struct Same {
        Word word;
        const char* label;
        bool french = true; // false: the French word is ours, kept from the first versions
    };
    constexpr Same Game[]{
        {Word::TieKnow, "Relation/Know"}, {Word::TieFriend, "Relation/Friend"}, {Word::TieExFriend, "Relation/ExFriend"},
        {Word::TieLover, "Relation/Lover", false}, {Word::TieExLover, "Relation/ExLover", false},
        {Word::TieCouple, "Relation/Couple", false}, {Word::TieDivorce, "Relation/Divorce", false},
        {Word::TieParent, "Relation/Parent", false}, {Word::TieChild, "Relation/Child", false},
        {Word::TieOlder, "Relation/BrotherSisterOlder", false}, {Word::TieYounger, "Relation/BrotherSisterYounger", false},
        {Word::TieGrandParent, "Relation/GrandParent", false}, {Word::TieGrandChild, "Relation/GrandChild", false},
        {Word::TieRelative, "Relation/Relative", false},
        {Word::Level, "MiiTouch_MiiProfile_00/SatisfyLevel"}, {Word::Happiness, "MiiTouch_MiiProfile_00/SatisfactionGauge"},
        {Word::MostLiked, "MiiTouch_MiiProfile_00/T_LikeFood_00"}, {Word::Liked, "MiiTouch_MiiProfile_00/T_Like_00"},
        {Word::Disliked, "MiiTouch_MiiProfile_00/T_Dislike_00"}, {Word::OtherRankings, "MiiTouch_MiiProfile_00/T_ListChange_00"},
    };
    constexpr std::pair<Word, const char*> Shelves[]{ // Menu_ItemBook_00; the French ones are ours
        {Word::ShelfTreasures, "ButtonTitle_03"}, {Word::ShelfClothes, "ButtonTitle_04"}, {Word::ShelfStyles, "ButtonTitle_05"},
        {Word::ShelfOutdoor, "ButtonTitle_06"}, {Word::ShelfFloors, "ButtonTitle_07"}};
    const auto plain = [](std::string_view text) { // the game's cuts of lines and its spaces that take no room are not the word
        std::string out;
        for (std::size_t i = 0; i < text.size(); ++i) {
            if (text.substr(i, 3) == "\xE2\x80\x8B")
                i += 2;
            else if (text[i] != ' ' && text[i] != '\n')
                out += char(std::tolower((unsigned char)text[i])); // our words start with a capital
        }
        return out;
    };
    for (std::size_t l = 0; l < tlc::LangCount; ++l) {
        const auto lang = Lang(l);
        const bool french = lang == Lang::EUfr || lang == Lang::USfr;
        const auto art = latin->In(read, lang);
        CHECK(art && art->Language() == lang);
        const auto words = tlc::GameArt::LoadWords(read, tlc::CodeOf(lang));
        if (!art)
            continue;
        int wrong = 0;
        const auto same = [&](Word word, const std::string& game) {
            if (plain(game) != plain(tlc::Say(lang, word)))
                std::printf("%s: word %d is not the game's\n", tlc::CodeOf(lang), int(word)), ++wrong;
        };
        for (const auto& [word, label, in_french] : Game)
            if (const auto at = words.find(label); at == words.end())
                std::printf("%s: no %s\n", tlc::CodeOf(lang), label), ++wrong;
            else if (in_french || !french)
                same(word, at->second);
        const auto packed = read("Mals/" + std::string{tlc::CodeOf(lang)} + ".Product.100.sarc.zs");
        const auto archive = packed ? tlc::ZstdDecode(*packed, 256u << 20) : std::nullopt;
        CHECK(archive.has_value());
        if (archive && !french) {
            const auto book = tlc::MsbtTexts(tlc::SarcFile(*archive, "LayoutMsg/Menu_ItemBook_00.msbt"));
            for (const auto& [word, label] : Shelves)
                same(word, book.at(label));
        }
        // Every letter of ours and of the game's words has its glyph. In the languages without our alphabet, no word of
        // ours is in it.
        std::size_t missing = 0;
        const bool wide = tlc::ScriptOf(lang) != tlc::Script::Latin;
        for (std::size_t w = 0; w < tlc::WordCount; ++w) {
            const std::string text = tlc::Say(lang, Word(w));
            missing += art->Missing(text);
            if (wide && Word(w) != Word::Level && Word(w) != Word::TieOther)
                CHECK(std::ranges::any_of(text, [](char c) { return (unsigned char)c >= 0x80; }));
        }
        for (int m = 1; m <= 12; ++m)
            missing += art->Missing(tlc::BirthDate(lang, 28, m) + tlc::Age(lang, m) + tlc::DayRange(lang, 1, m, 28, m));
        for (const auto& [label, text] : words) {
            if (label.starts_with("Common_Footer_00/Sort_Style") || label.ends_with("/T_L_00") || label.ends_with("/T_R_00") ||
                label.ends_with("/T_Key_00"))
                continue; // drawings of the game's font of signs, that no picture of ours shows
            std::string said; // without its places for values, which are never drawn
            std::ranges::copy_if(text, std::back_inserter(said), [](char c) { return c == '\n' || (unsigned char)c >= ' '; });
            if (const auto n = art->Missing(said); n)
                std::printf("%s: %zu letters of %s\n", tlc::CodeOf(lang), n, label.c_str()), missing += n;
        }
        std::size_t names = 0;
        if (const auto catalog = tlc::Catalog::Load(read, tlc::CodeOf(lang)); catalog)
            for (const auto& item : catalog->Items())
                for (const auto& text : {item.name ? tlc::ShownName(*item.name) : std::nullopt,
                                         item.caption ? tlc::ShownCaption(*item.caption) : std::nullopt})
                    if (text)
                        missing += art->Missing(*text), ++names;
        std::printf("language %s: %zu letters without a glyph (%zu names and descriptions), %d words not the game's\n",
                    tlc::CodeOf(lang), missing, names, wrong);
        CHECK(missing == 0 && wrong == 0 && names > 0);

        // A name read in the game's list, drawn with the fonts of this language: found, and never taken for another.
        if (!NamesWork(*art))
            std::printf("language %s: names\n", tlc::CodeOf(lang)), CHECK(false);
    }
}

void TestLang(const char*, const char* romfs) {
    using tlc::Lang, tlc::Word;
    for (std::size_t i = 0; i < tlc::LangCount; ++i) // each code gives its language back
        CHECK(tlc::LangOf(tlc::CodeOf(Lang(i))) == Lang(i));
    CHECK(!tlc::LangOf("") && !tlc::LangOf("EUfr ") && !tlc::LangOf("EUru") && !tlc::LangOf("fr"));
    CHECK(tlc::LanguageOf("") == tlc::DefaultLang);                                           // not told
    CHECK(tlc::DefaultLang == Lang::EUen);
    CHECK(tlc::LanguageOf("JPja", false) == Lang::EUen && tlc::LanguageOf("EUde", false) == Lang::EUde); // a save not begun
    CHECK(tlc::LanguageOf("JPja") == Lang::JPja && tlc::LanguageOf("EUfr") == Lang::EUfr);
    CHECK(tlc::LanguageOf("EUru") == Lang::EUen);                                             // told, and not in the game
    // Every word in every language, with the same places for values as the French.
    const auto places = [](std::string_view text) {
        return std::pair{text.find('\x01') != text.npos, text.find('\x02') != text.npos};
    };
    for (std::size_t l = 0; l < tlc::LangCount; ++l)
        for (std::size_t w = 0; w < tlc::WordCount; ++w) {
            const std::string_view text = tlc::Say(Lang(l), Word(w));
            CHECK(!text.empty() && places(text) == places(tlc::Say(Lang::EUfr, Word(w))));
        }
    CHECK(std::string_view{tlc::Say(Lang::EUfr, Word::Count)}.empty());
    // The runs the module counts along (After).
    CHECK(tlc::After(Word::TabIsland, tlc::nav::TabCount - 1) == Word::TabItems);
    CHECK(tlc::After(Word::ShelfFood, std::size_t(tlc::ItemsShelf::Creations)) == Word::ShelfCreations);
    CHECK(tlc::After(Word::MoodNone, 8) == Word::MoodWorry);
    CHECK(tlc::After(Word::TieOther, 14) == Word::TieRelative);
    CHECK(tlc::Fill("\x01 / \x02", "a", "b") == "a / b" && tlc::Fill("x", "a") == "x" && tlc::Fill("\x01\x01", "\x02", "b") == "\x02\x02");
    // Dates as the game orders them; French keeps its month in letters. Ages.
    CHECK(tlc::BirthDate(Lang::EUfr, 19, 3) == "19 mars" && tlc::BirthDate(Lang::USen, 19, 3) == "3/19");
    CHECK(tlc::BirthDate(Lang::EUen, 9, 3) == "09/03" && tlc::BirthDate(Lang::EUde, 9, 3) == "09.03.");
    CHECK(tlc::BirthDate(Lang::EUes, 9, 3) == "9-3" && tlc::BirthDate(Lang::EUnl, 9, 3) == "09-03");
    CHECK(tlc::BirthDate(Lang::JPja, 9, 3) == "3\xE6\x9C\x88" "9\xE6\x97\xA5" && tlc::BirthDate(Lang::EUfr, 1, 13).empty());
    // [JOURNAL]
    CHECK(tlc::DayRange(Lang::EUfr, 16, 12, 19, 12) == "16 – 19 décembre" && tlc::DayRange(Lang::EUfr, 30, 12, 2, 1) == "30 décembre – 2 janvier");
    CHECK(tlc::DayRange(Lang::EUfr, 19, 12, 19, 12) == "19 décembre" && tlc::DayRange(Lang::USen, 16, 12, 19, 12) == "12/16 – 12/19");
    CHECK(tlc::Age(Lang::EUfr, 1) == "1 an" && tlc::Age(Lang::EUfr, 20) == "20 ans" && tlc::Age(Lang::EUen, 20) == "20");
    CHECK(tlc::Age(Lang::KRko, 20) == "20\xEC\x82\xB4");
    // By name: the reading in Japanese; not offered in Chinese, whose order the game has and we do not.
    CHECK(tlc::SortOffered(tlc::ItemsSort::Dictionary, Lang::JPja) && !tlc::SortOffered(tlc::ItemsSort::Dictionary, Lang::CNzh) &&
          !tlc::SortOffered(tlc::ItemsSort::Dictionary, Lang::TWzh) && tlc::SortOffered(tlc::ItemsSort::Save, Lang::CNzh));
    // The words of the host, as build.py writes them, read by our own reader of the format.
    for (const char* lang : {"en", "fr", "es", "de", "it", "nl"}) {
        const auto texts = tlc::MsbtTexts(Slurp(TestFolder / ("labels_" + std::string{lang} + ".msbt")));
        CHECK(texts.size() == 10 && !texts.at("tab.island").empty() && !texts.at("module.bad").empty());
        CHECK(lang != std::string_view{"en"} || texts.at("save.bad") == "SAVE DATA UNREADABLE");
    }
    if (romfs)
        TestLangGame(romfs);
    TestLangModule(romfs);
}
