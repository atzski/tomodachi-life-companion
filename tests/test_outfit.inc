// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. The outfit drawn as icons alone on a
// resident's sheet (OutfitIconRect): every piece inside its card, none over another.

void TestOutfitIcons() {
    using tlc::OutfitIconRect;
    for (std::size_t n = 1; n <= 6; ++n) {
        for (std::size_t i = 0; i < n; ++i) {
            const auto a = OutfitIconRect(n, i);
            CHECK(a.side > 0);
            CHECK(a.x >= tlc::OutfitLeft && a.x + a.side <= tlc::OutfitLeft + tlc::OutfitWidth); // x 607-906
            CHECK(a.y >= tlc::OutfitTop && a.y + a.side <= tlc::OutfitTop + tlc::OutfitHeight); // y 446-570
            for (std::size_t j = 0; j < i; ++j) {
                const auto b = OutfitIconRect(n, j);
                const bool apart = a.x >= b.x + b.side || b.x >= a.x + a.side || a.y >= b.y + b.side ||
                                   b.y >= a.y + a.side;
                CHECK(apart);
            }
        }
        CHECK(OutfitIconRect(n, n).side == 0);
    }
    // One row up to 4 pieces (88, 88, 88, then 67 px), two rows of 52 px for 5 and 6.
    CHECK(OutfitIconRect(1, 0).side == 88 && OutfitIconRect(3, 2).side == 88 && OutfitIconRect(4, 3).side == 67);
    CHECK(OutfitIconRect(4, 0).y == OutfitIconRect(4, 3).y);
    CHECK(OutfitIconRect(5, 4).side == 52 && OutfitIconRect(6, 5).side == 52);
    CHECK(OutfitIconRect(6, 0).y < OutfitIconRect(6, 3).y && OutfitIconRect(6, 0).x == OutfitIconRect(6, 3).x);
    // Centred: one piece in the middle of the card.
    const auto one = OutfitIconRect(1, 0);
    CHECK(one.x - tlc::OutfitLeft == tlc::OutfitLeft + tlc::OutfitWidth - (one.x + one.side) ||
          one.x - tlc::OutfitLeft + 1 == tlc::OutfitLeft + tlc::OutfitWidth - (one.x + one.side));
    // Past 6 pieces, the first 6 keep the layout of 6; nothing is drawn for none.
    CHECK(OutfitIconRect(9, 5).x == OutfitIconRect(6, 5).x && OutfitIconRect(9, 6).side == 0);
    CHECK(OutfitIconRect(0, 0).side == 0);
    static_assert(tlc::OutfitIconRect(2, 1).side == 88); // usable at compile time
    // The clothes one arrives in are of the colour of one's type, whatever the save keeps; grey when it is unknown.
    tlc::CatalogItem first;
    first.icon = "Coordinate0000", first.by_color = true;
    tlc::Resident r{};
    r.outfit = std::vector<tlc::Garment>{{tlc::ClothPart::Coordinate, tlc::Murmur3("Coordinate0000"), 0}};
    const auto icon = [&] { return (*tlc::FactsOf(r, std::nullopt, [&](tlc::Shelf, std::uint32_t) { return &first; }).outfit)[0].icon; };
    CHECK(icon() == "Icon/Coordinate0000_00.bntx.zs");
    r.personality = std::uint8_t(9);
    CHECK(icon() == "Icon/Coordinate0000_06.bntx.zs");
    (*r.outfit)[0] = {tlc::ClothPart::Coordinate, tlc::Murmur3("Coordinate0007"), 1}; // any other keeps its own
    CHECK(icon() == "Icon/Coordinate0000_01.bntx.zs" && !tlc::TypeColorOf(tlc::Murmur3("Coordinate0007"), 9));
    std::array<std::set<int>, 2> seen;
    for (int p = 0; p < 16; ++p) {
        const auto of = *tlc::TypeColorOf(tlc::Murmur3("ClothSocksDefault"), std::uint8_t(p));
        seen[0].insert(of.icon), seen[1].insert(of.texture);
    }
    CHECK(seen[0].size() == 16 && seen[1].size() == 16 && *seen[0].begin() == 1 && *seen[1].rbegin() == 16);
}
