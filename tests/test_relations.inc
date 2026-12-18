// SPDX-License-Identifier: GPL-3.0-or-later
// The page of relations: its layout for every size of island, its ties, and its pictures drawn with
// the game's files for a made-up island of 5 and of 30 residents (no name of the real save here).

// What GameArt writes under a face, as relations.cpp reserves it: the box of a face and its name.
struct RelationBox {
    float x0, y0, x1, y1;
};
RelationBox BoxOfNode(const tlc::RelationNode& n, float label) {
    const float half = tlc::RelationNameWidth(n.diameter) / 2;
    return {n.x - half, n.y - n.diameter / 2, n.x + half, n.y + n.diameter / 2 + label};
}
bool Meet(const RelationBox& a, const RelationBox& b) {
    return a.x0 < b.x1 && b.x0 < a.x1 && a.y0 < b.y1 && b.y0 < a.y1;
}

// A made-up island: everyone has a tie with everyone else, of every kind in turn.
tlc::Island MadeUpIsland(std::size_t count) {
    using tlc::Relation;
    tlc::Island island;
    island.language = "EUfr";
    auto& residents = island.residents.emplace();
    const Relation social[]{Relation::Friend, Relation::Know,   Relation::Lover,    Relation::Couple,
                            Relation::ExFriend, Relation::ExLover, Relation::Divorce, Relation::Friend};
    const Relation kin[]{Relation::Parent, Relation::Child, Relation::OlderSibling, Relation::YoungerSibling,
                         Relation::GrandParent, Relation::GrandChild, Relation::Relative};
    for (std::size_t i = 0; i < count; ++i) {
        tlc::Resident r{};
        r.slot = std::uint32_t(i * 3 + 1); // slots are not indices
        r.name = "Habitant " + std::to_string(i + 1);
        r.feminine = i % 2;
        auto& bonds = r.bonds.emplace();
        for (std::size_t j = 0; j < count; ++j) {
            if (j == i)
                continue;
            const auto k = (i + j) % 11;
            tlc::Bond b{std::uint32_t(j * 3 + 1), k < 8 ? Relation::Other : kin[(i * j) % 7],
                        k < 8 ? social[k] : Relation::Other, k == 2, std::int32_t((i * 37 + j * 53) % 200)};
            bonds.push_back(b);
        }
        // A tie with someone who is not on the island any more: never shown.
        bonds.push_back({9999, Relation::Other, Relation::Friend, false, 100});
        residents.push_back(std::move(r));
    }
    return island;
}

// Up to 17 ties, over the card of a pair: the orange rings and the badges too, large faces, and no link
// through the name of someone around.
void CheckDocked(const tlc::RelationLayout& layout) {
    constexpr float Bottom = tlc::FieldY + tlc::DockedHeight;
    const auto inside = [&](float x0, float y0, float x1, float y1) {
        return x0 >= tlc::FieldX && x1 <= tlc::FieldX + tlc::FieldWidth && y0 >= tlc::FieldY && y1 <= Bottom;
    };
    CHECK(layout.docked && layout.rings == (layout.around.size() > 17 ? layout.rings : 1) && Bottom < tlc::PairY + tlc::PairCloud);
    int outside = 0, crossed = 0;
    for (std::size_t i = 0; i < layout.around.size(); ++i) {
        const auto& n = layout.around[i];
        const auto box = BoxOfNode(n, layout.label);
        const float ring = n.diameter / 2 + tlc::SelectedRing;
        const auto badge = tlc::RelationBadgeOf(n);
        outside += !inside(box.x0, box.y0, box.x1, box.y1) || !inside(n.x - ring, n.y - ring, n.x + ring, n.y + ring) ||
                   !inside(badge.x, badge.y, badge.x + badge.width, badge.y + badge.height);
        CHECK(n.diameter >= 66 && n.x == std::round(n.x) && n.y == std::round(n.y));
        const auto [x, y] = tlc::RelationLinkEnd(layout, i, tlc::RelationNameWidth(n.diameter) / 2, tlc::RelationNameWidth(n.diameter) / 2);
        for (const auto& other : layout.around) {
            const auto name = BoxOfNode(other, layout.label);
            for (int k = 0; k < 400; ++k) {
                const float px = layout.middle.x + (x - layout.middle.x) * float(k) / 400,
                            py = layout.middle.y + (y - layout.middle.y) * float(k) / 400;
                crossed += px > name.x0 + 1 && px < name.x1 - 1 && py > other.y + other.diameter / 2 && py < name.y1 - 1;
            }
        }
    }
    if (outside || crossed)
        std::printf("docked layout of %zu: %d outside, %d points of links on names\n", layout.around.size(), outside, crossed);
    CHECK(!outside && (!crossed || layout.rings > 1)); // a link to the second ring may pass under a name of the first
}

// A tap near a face means it, the nearest one, and never takes what was under the finger.
void CheckSlop(const tlc::RelationLayout& layout) {
    int stolen = 0, wrong = 0, near = 0;
    for (int y = 4; y < tlc::RelationsHeight; y += 12) {
        for (int x = 4; x < tlc::RelationsWidth; x += 12) {
            const auto exact = tlc::RelationAt(layout, float(x), float(y)),
                       at = tlc::RelationAt(layout, float(x), float(y), tlc::RelationSlop);
            if (exact != SIZE_MAX) {
                stolen += at != exact;
                continue;
            }
            const auto edge = [&](const tlc::RelationNode& n) {
                return std::hypot(float(x) - n.x, float(y) - n.y) - n.diameter / 2;
            };
            float nearest = edge(layout.middle);
            for (const auto& n : layout.around)
                nearest = std::min(nearest, edge(n));
            if (at == SIZE_MAX)
                wrong += nearest <= tlc::RelationSlop && nearest != edge(layout.middle);
            else
                wrong += at >= layout.around.size() || edge(layout.around[at]) != nearest || nearest > tlc::RelationSlop, ++near;
        }
    }
    CHECK(!stolen && !wrong && (near > 0 || layout.around.empty()));
}

void TestRelations(const char* romfs, const char* out) {
    using tlc::Relation;
    // Every size of island: faces and names inside the field, never on each other, found by a tap.
    double worst_ms = 0;
    for (std::size_t count = 0; count < 70; ++count) {
        const auto t = std::chrono::steady_clock::now();
        const auto layout = tlc::LayOutRelations(count);
        worst_ms = std::max(worst_ms, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count());
        CHECK(layout.around.size() == count && layout.rings >= 1 && layout.label > 0);
        CHECK(layout.words_below == (count > 0 && count <= 8));
        const auto again = tlc::LayOutRelations(count);
        bool same = again.around.size() == count;
        for (std::size_t i = 0; same && i < count; ++i)
            same = again.around[i].x == layout.around[i].x && again.around[i].y == layout.around[i].y;
        CHECK(same);
        const auto& mid = layout.middle;
        const auto mid_box = BoxOfNode(mid, tlc::RelationLabelRoom(mid.diameter));
        CHECK(mid_box.x0 >= tlc::FieldX && mid_box.x1 <= tlc::FieldX + tlc::FieldWidth && mid_box.y0 >= tlc::FieldY &&
              mid_box.y1 <= tlc::FieldY + tlc::FieldHeight);
        CHECK(tlc::RelationAt(layout, mid.x, mid.y) == count);
        CHECK(tlc::RelationAt(layout, 1, 1) == SIZE_MAX);
        CHECK(layout.docked == (count <= tlc::DockedTies));
        if (layout.docked)
            CheckDocked(layout);
        if (count <= 20 || count == 69)
            CheckSlop(layout);
        int outside = 0, overlaps = 0, missed = 0, small = 0;
        for (std::size_t i = 0; i < count; ++i) {
            const auto& n = layout.around[i];
            const auto box = BoxOfNode(n, layout.label);
            outside += box.x0 < tlc::FieldX || box.x1 > tlc::FieldX + tlc::FieldWidth || box.y0 < tlc::FieldY ||
                       box.y1 > tlc::FieldY + tlc::FieldHeight;
            overlaps += Meet(box, mid_box);
            for (std::size_t j = 0; j < i; ++j)
                overlaps += Meet(box, BoxOfNode(layout.around[j], layout.label));
            missed += tlc::RelationAt(layout, n.x, n.y) != i;
            small += n.diameter < 24 || n.diameter != layout.around[0].diameter;
        }
        if (outside || overlaps || missed || small)
            std::printf("relations layout of %zu: %d outside, %d overlaps, %d missed, %d sizes\n", count, outside,
                        overlaps, missed, small);
        CHECK(!outside && !overlaps && !missed && !small);
    }
    CHECK(worst_ms < 50); // in a tap, on the tick thread (here with AddressSanitizer)
    // One tie: on the right, level with the middle. In the middle of the field once the web is down.
    const auto one = tlc::LayOutRelations(1);
    CHECK(one.around[0].y == one.middle.y && one.around[0].x > one.middle.x + 200);
    CHECK(std::fabs(one.middle.y + tlc::DockedRise - (tlc::FieldY + (tlc::FieldHeight - one.label) / 2)) <= 1);
    CHECK(tlc::DockedRise == 88 && tlc::PairY + tlc::PairHeight <= int(tlc::FieldY + tlc::FieldHeight));
    const auto same = [](tlc::motion::Curve table, std::initializer_list<int> values) { return std::ranges::equal(table, values); };
    CHECK(same(tlc::RelationPop, {1000, 987, 963, 950, 984, 1046, 1080, 1074, 1059, 1040, 1021, 1006, 1000}));
    CHECK(same(tlc::RelationRise, {0, 43, 156, 316, 500, 684, 844, 957, 1000}));
    // Fewer people, larger faces.
    CHECK(tlc::LayOutRelations(5).around[0].diameter > tlc::LayOutRelations(30).around[0].diameter);
    CHECK(tlc::LayOutRelations(5).rings == 1);

    // The tie shown: the social one once they have met, else the family one.
    CHECK(tlc::ShownTie({1, Relation::Parent, Relation::Other, false, 0}) == Relation::Parent);
    CHECK(tlc::ShownTie({1, Relation::Parent, Relation::Friend, false, 0}) == Relation::Friend);
    const auto island = MadeUpIsland(5);
    const auto& first = (*island.residents)[0];
    CHECK(tlc::ShownBonds(island, first).size() == 4); // not the one who left
    CHECK(tlc::TieTo(first, 4) && tlc::TieTo(first, 4)->slot == 4 && !tlc::TieTo(first, 1) && !tlc::TieTo(first, 5));
    tlc::Resident alone{};
    CHECK(tlc::ShownBonds(island, alone).empty() && !tlc::TieTo(alone, 4)); // no list: unavailable, not empty
    tlc::Island nobody;
    CHECK(tlc::ShownBonds(nobody, first).empty());

    if (!romfs)
        return;
    // Drawn with the game's files: sizes, and a look at 5 and 30 people when an output folder is given.
    const auto read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        auto data = Slurp(std::filesystem::path{romfs} / path);
        return data.empty() ? std::nullopt : std::optional{tlc::ByteVector(data.begin(), data.end())};
    };
    std::string missing;
    const auto art = tlc::GameArt::Load(read, &missing);
    CHECK(art != nullptr);
    if (!art)
        return;
    const auto words = tlc::GameArt::LoadWords(read, "EUfr");
    const auto clear = [](const tlc::Picture& p, int x, int y) { return p.rgba[(std::size_t(y) * p.width + std::size_t(x)) * 4 + 3] == 0; };
    const auto field = art->RelationsField();
    CHECK(field.width == tlc::RelationsWidth && field.height == tlc::RelationsHeight && !clear(field, 462, 440));
    for (const std::size_t ring : {tlc::GameArt::RingWhite, tlc::GameArt::RingSelected, std::size_t(Relation::Friend)}) {
        const auto face = art->FacePicture(nullptr, ring, 184, ring == std::size_t(Relation::Friend) ? std::optional{-112.f} : std::nullopt);
        CHECK(face.width == tlc::RelationFaceSide && face.height == tlc::RelationFaceSide);
        CHECK(!clear(face, 112, 112) && clear(face, 2, 2) && clear(face, 112, 223) && clear(face, 1, 112)); // whole, its shadow too
    }
    for (const std::size_t count : {0, 1, 5, 9, 30, 70}) {
        const auto made_up = MadeUpIsland(count);
        const std::vector<const tlc::Picture*> faces(count, nullptr);
        for (std::size_t centre = 0; centre < std::min<std::size_t>(count, 2); ++centre) {
            const auto t = std::chrono::steady_clock::now();
            const auto pic = art->Relations(made_up, centre, faces, words);
            const std::chrono::duration<double, std::milli> ms = std::chrono::steady_clock::now() - t;
            CHECK(pic.width == tlc::RelationsWidth && pic.height == tlc::RelationsHeight &&
                  pic.rgba.size() == std::size_t(pic.width) * pic.height * 4);
            if (centre == 0)
                std::printf("relations of %zu drawn in %.0f ms\n", count, ms.count());
            CHECK(clear(pic, 30, 30)); // the field is another picture
            const auto key = art->RelationKey(made_up, centre, words);
            CHECK(key.width == tlc::RelationKeyWidth && key.height == tlc::RelationKeyHeight);
            const auto& r = (*made_up.residents)[centre];
            const auto& other = (*made_up.residents)[(centre + 1) % count];
            const auto pair = art->RelationPair(r, other, nullptr, nullptr, words);
            CHECK(pair.width == tlc::PairWidth && pair.height == tlc::PairHeight);
            if (out && centre == 0) {
                const auto write = [&](const tlc::Picture& p, const std::string& name) {
                    std::ofstream f{std::filesystem::path{out} / (name + ".rgba"), std::ios::binary};
                    f.write(reinterpret_cast<const char*>(&p.width), 4).write(reinterpret_cast<const char*>(&p.height), 4);
                    f.write(reinterpret_cast<const char*>(p.rgba.data()), std::streamsize(p.rgba.size()));
                };
                write(pic, "relations_synthetic_" + std::to_string(count));
                write(pair, "relations_pair_synthetic_" + std::to_string(count));
            }
        }
    }
    // No list of ties, and no resident: the field says so, nothing is invented.
    auto unknown = MadeUpIsland(3);
    (*unknown.residents)[0].bonds.reset();
    const auto none = art->Relations(unknown, 0, {}, words);
    CHECK(none.width == tlc::RelationsWidth);
    CHECK(art->Relations(unknown, 7, {}, words).width == tlc::RelationsWidth);
}
