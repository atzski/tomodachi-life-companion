// SPDX-License-Identifier: GPL-3.0-or-later
// [LOVE] A love kept secret (D44): read from a made-up save, both ways, and drawn in the game's words and colours.

namespace love_test {

constexpr std::uint32_t Heart = 2; // DirectionalInfo.BitFlag, the only bit read

// Four residents: 0 loves 1; 3 loves 0; 1 and 2 love each other, and fight; 0 and 2 are a couple, with the bit still
// there; 1 and 3 have every other bit; 2 and 3 are family and have not met, with the bit.
tlc::Island Saved(std::optional<std::size_t> words) {
    const auto h = [](const char* s) { return tlc::Murmur3(s); };
    const auto none = h("Other"), know = h("Know"), pal = h("Friend"), lover = h("Lover");
    Writer m;
    m.Strings(FieldType::WString32Array, "Mii.Name.Name", {u"Un", u"Deux", u"Trois", u"Quatre"}, 32, true);
    m.Words(FieldType::IntArray, "Relation.Info.RelationId.Id_a", {0, 0, 1, 0, 1, 2});
    m.Words(FieldType::IntArray, "Relation.Info.RelationId.Id_b", {1, 3, 2, 2, 3, 3});
    m.Words(FieldType::EnumArray, "Relation.Info.DirectionalInfo.BaseRelationType",
            {pal, pal, know, know, pal, pal, lover, lover, pal, pal, none, none});
    m.Words(FieldType::EnumArray, "Relation.Info.DirectionalInfo.BloodType",
            {none, none, none, none, none, none, none, none, none, none, h("Parent"), h("Child")});
    m.Words(FieldType::IntArray, "Relation.Info.DirectionalInfo.Meter", {60, 100, 100, 190, 100, 100, 100, 100, 100, 100, 100, 100});
    m.Flags("Relation.Info.IsFight", {false, false, true, false, false, false});
    std::vector<std::uint32_t> bits{Heart, 0, 0, Heart | 8, Heart, Heart, Heart, 0, ~Heart, ~Heart, Heart, 0};
    if (words) {
        bits.resize(*words);
        m.Words(FieldType::UIntArray, "Relation.Info.DirectionalInfo.BitFlag", bits);
    }
    const auto s = tlc::SaveContainer::Parse(m.Build());
    CHECK(s.has_value());
    return tlc::DecodeIsland(nullptr, s ? &*s : nullptr, nullptr);
}

tlc::Love Between(const tlc::Island& island, std::size_t from, std::uint32_t to) {
    const auto* b = tlc::TieTo(island.residents->at(from), to);
    CHECK(b != nullptr);
    return b ? tlc::LoveOf(*b) : tlc::Love::None;
}

void Read() {
    using tlc::Love;
    const auto island = Saved(12);
    CHECK(island.residents && island.residents->size() == 4);
    if (!island.residents || island.residents->size() != 4)
        return;
    CHECK(Between(island, 0, 1) == Love::Loves && Between(island, 1, 0) == Love::Loved);
    CHECK(Between(island, 3, 0) == Love::Loves && Between(island, 0, 3) == Love::Loved);
    CHECK(Between(island, 1, 2) == Love::Mutual && Between(island, 2, 1) == Love::Mutual);
    CHECK(tlc::TieTo(island.residents->at(1), 2)->fighting == true);
    CHECK(Between(island, 0, 2) == Love::None && tlc::TieTo(island.residents->at(0), 2)->loves == true); // a couple: no secret
    CHECK(Between(island, 1, 3) == Love::None && tlc::TieTo(island.residents->at(1), 3)->loves == false);
    CHECK(Between(island, 2, 3) == Love::None && Between(island, 3, 2) == Love::None); // they have not met
    // Missing, or of another size: unknown, never "no", and nothing is shown.
    for (const auto words : {std::optional<std::size_t>{}, std::optional<std::size_t>{11}, std::optional<std::size_t>{0}}) {
        const auto old = Saved(words);
        CHECK(old.residents && old.residents->size() == 4);
        for (const auto& r : *old.residents)
            for (const auto& b : *r.bonds)
                CHECK(!b.loves && !b.loved && tlc::LoveOf(b) == Love::None);
    }
}

void Draw(const char* romfs) {
    const auto read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        auto data = Slurp(std::filesystem::path{romfs} / path);
        return data.empty() ? std::nullopt : std::optional{tlc::ByteVector(data.begin(), data.end())};
    };
    for (const char* lang : {"USen", "EUen", "EUfr", "USfr", "EUde", "EUes", "USes", "EUit", "EUnl", "JPja", "KRko", "CNzh", "TWzh"}) {
        const auto words = tlc::GameArt::LoadWords(read, lang);
        int missing = 0;
        const auto look = [&](const std::string& label) {
            const auto it = words.find(label);
            missing += it == words.end() || it->second.empty() || it->second.find('\x01') != std::string::npos;
        };
        for (const char* label : {"OneSideLove", "BeOneSideLoved", "BeOneSideLoved_00", "BothOneSideLoved"})
            look(std::string("RelationState/") + label);
        for (int rank = 0; rank < 7; ++rank)
            look("RelationMeterRank/OnesideLove_" + std::to_string(rank)), look("RelationMeterRank/OnesideLove_Fight_" + std::to_string(rank));
        if (missing)
            std::printf("secret love, %s: %d words missing\n", lang, missing);
        CHECK(!missing);
    }
    const auto art = tlc::GameArt::Load(read, nullptr, tlc::Lang::EUfr);
    CHECK(art != nullptr);
    if (!art)
        return;
    const auto words = tlc::GameArt::LoadWords(read, "EUfr");
    const auto known = Saved(12), old = Saved(std::nullopt);
    // Pixels of the game's pink, near enough for what is mixed with its edges.
    const auto pink = [](const tlc::Picture& p) {
        int n = 0;
        for (std::size_t i = 0; i < p.rgba.size(); i += 4)
            n += p.rgba[i + 3] == 255 && std::abs(p.rgba[i] - 255) < 3 && std::abs(p.rgba[i + 1] - 165) < 6 && std::abs(p.rgba[i + 2] - 197) < 6;
        return n;
    };
    const auto card = [&](const tlc::Island& island, std::size_t from, std::uint32_t to) {
        return art->BondCard(*tlc::TieTo(island.residents->at(from), to), &island.residents->at(to), nullptr, words);
    };
    const auto pair = [&](const tlc::Island& island, std::size_t a, std::size_t b) {
        return art->RelationPair(island.residents->at(a), island.residents->at(b), nullptr, nullptr, words);
    };
    for (const auto& [a, b] : {std::pair{0u, 1u}, {1u, 0u}, {0u, 3u}, {1u, 2u}}) {
        CHECK(card(known, a, b).rgba != card(old, a, b).rgba);
        CHECK(pink(pair(known, a, b)) > 4000 && pink(pair(old, a, b)) == 0);
    }
    CHECK(pink(card(known, 0, 1)) > 2000 && pink(card(known, 1, 0)) > 2000 && pink(card(old, 0, 1)) == 0); // the badge
    for (const auto& [a, b] : {std::pair{0u, 2u}, {1u, 3u}, {2u, 3u}}) {
        CHECK(card(known, a, b).rgba == card(old, a, b).rgba && pair(known, a, b).rgba == pair(old, a, b).rgba);
    }
    auto woman = known.residents->at(0); // the word of the one who loves agrees with them; "Amour secret" does not
    woman.feminine = true;
    const auto& me = known.residents->at(1);
    CHECK(art->BondCard(*tlc::TieTo(me, 0), &woman, nullptr, words).rgba != card(known, 1, 0).rgba);
    // The arrow of the one in love only: the one above goes from the left to the right, the one below comes back.
    const auto row = [](const tlc::Picture& p, int y) {
        int n = 0;
        for (int x = 200; x < 500; ++x) {
            const auto* v = &p.rgba[(std::size_t(y) * p.width + std::size_t(x)) * 4];
            n += std::abs(v[1] - 165) < 6 && std::abs(v[2] - 197) < 6;
        }
        return n;
    };
    constexpr int Above = tlc::PairCloud + 64 - 16, Below = tlc::PairCloud + 116 - 14;
    CHECK(row(pair(known, 0, 1), Above) > 200 && row(pair(known, 0, 1), Below) == 0);
    CHECK(row(pair(known, 1, 0), Above) == 0 && row(pair(known, 1, 0), Below) > 200);
    CHECK(row(pair(known, 1, 2), Above) > 200 && row(pair(known, 1, 2), Below) > 200);
    for (std::size_t centre = 0; centre < 4; ++centre) {
        const auto web = art->Relations(known, centre, {}, words), plain = art->Relations(old, centre, {}, words);
        CHECK(web.rgba != plain.rgba && pink(plain) == 0);
        CHECK(art->RelationKey(known, centre, words).rgba != art->RelationKey(old, centre, words).rgba);
    }
}

} // namespace love_test
