// SPDX-License-Identifier: GPL-3.0-or-later
// The page "atelier" (src/studio_page.*) and what it shows (src/creations.*). [STUDIO] owns this file.
// No creation of a player exists in our saves: everything here is drawn by the test, written the way the
// game writes its surfaces, and put in a copy of the save held in memory.

namespace studio_test {

namespace mo = tlc::motion;
using tlc::CreationKind;
using tlc::SurfaceUse;

// ---- Surfaces as the game writes them ------------------------------------------------------------

using Rgb = std::array<int, 3>; // sRGB; {-1, ...}: transparent
using Drawing = std::function<Rgb(float u, float v)>;

// A byte of a block-linear surface: GOBs of 64 x 8, `high` of them one over the other in a block.
std::size_t Address(std::size_t x, std::size_t y, std::size_t row_bytes, std::size_t high) {
    const std::size_t gobs = (row_bytes + 63) / 64, block = y / (8 * high) * gobs + x / 64;
    const std::size_t gob = block * high + y / 8 % high;
    return gob * 512 + ((x >> 5 & 1) << 8 | (y >> 1 & 3) << 6 | (x >> 4 & 1) << 5 | (y & 1) << 4 | (x & 15));
}
int Linear8(int srgb) {
    return int(std::lround(tlc::draw::LinearTable()[std::size_t(srgb)] * 255));
}
int Back(int srgb) { // what is read of it: linear on 8 bits, then sRGB again
    return tlc::draw::SrgbTable()[std::size_t(Linear8(srgb) * 4096 + 127) / 255];
}
Bytes Canvas(const Drawing& d, int side = 256) {
    Bytes out(std::size_t(side) * std::size_t(side) * 4);
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x) {
            const auto c = d((float(x) + 0.5f) / float(side), (float(y) + 0.5f) / float(side));
            for (int k = 0; k < 4; ++k)
                out[Address(std::size_t(x * 4 + k), std::size_t(y), std::size_t(side) * 4, 16)] =
                    std::uint8_t(c[0] < 0 ? 0 : k == 3 ? 255 : Linear8(c[std::size_t(k)]));
        }
    return out;
}
// BC1 or BC3: each cell of the two colours of its first texel and of the first one that differs.
Bytes Blocks(const Drawing& d, int side, bool alpha, std::size_t high, std::size_t size) {
    Bytes out(size);
    const std::size_t cells = std::size_t(side) / 4, each = alpha ? 16 : 8;
    for (std::size_t cy = 0; cy < cells; ++cy)
        for (std::size_t cx = 0; cx < cells; ++cx) {
            std::uint32_t code[2]{}, index = 0;
            std::uint64_t clear = 0;
            int found = 0;
            for (std::uint32_t k = 0; k < 16; ++k) {
                const auto c = d((float(cx * 4 + k % 4) + 0.5f) / float(side), (float(cy * 4 + k / 4) + 0.5f) / float(side));
                if (c[0] < 0) {
                    clear |= std::uint64_t(1) << (3 * k); // the second of the two opacities
                    continue;
                }
                const auto v = std::uint32_t(Linear8(c[0]) >> 3 << 11 | Linear8(c[1]) >> 2 << 5 | Linear8(c[2]) >> 3);
                if (found == 0 || (found == 1 && v != code[0]))
                    code[found++] = v;
                index |= std::uint32_t(v == code[0] ? 0 : 1) << (2 * k);
            }
            if (found < 2)
                code[1] = code[0];
            if (code[0] < code[1]) // four colours, not three and a hole
                std::swap(code[0], code[1]), index ^= 0x55555555;
            std::uint8_t cell[16]{255, 0}; // BC3: opacities 255 and 0, by 3 bits each
            for (std::size_t k = 0; k < 6; ++k)
                cell[2 + k] = std::uint8_t(clear >> (8 * k));
            std::uint8_t* c = cell + (alpha ? 8 : 0);
            c[0] = std::uint8_t(code[0]), c[1] = std::uint8_t(code[0] >> 8);
            c[2] = std::uint8_t(code[1]), c[3] = std::uint8_t(code[1] >> 8);
            std::memcpy(c + 4, &index, 4);
            for (std::size_t k = 0; k < each; ++k)
                out[Address(cx * each + k, cy, cells * each, high)] = cell[k];
        }
    return out;
}
// A zstd frame of stored blocks.
Bytes Pack(const Bytes& plain) {
    Bytes out{0x28, 0xB5, 0x2F, 0xFD, 0xA0};
    Put32(out, std::uint32_t(plain.size()));
    for (std::size_t at = 0; at < plain.size();) {
        const std::size_t n = std::min<std::size_t>(plain.size() - at, 1 << 17);
        const std::uint32_t head = std::uint32_t(n << 3) | (at + n == plain.size());
        out.insert(out.end(), {std::uint8_t(head), std::uint8_t(head >> 8), std::uint8_t(head >> 16)});
        out.insert(out.end(), plain.begin() + std::ptrdiff_t(at), plain.begin() + std::ptrdiff_t(at + n));
        at += n;
    }
    return out;
}

// ---- Drawings of our own -------------------------------------------------------------------------

constexpr Rgb Clear{-1, 0, 0}, Blue{58, 140, 230}, Yellow{255, 205, 40}, Orange{240, 120, 30}, Ink{30, 34, 60}, Red{222, 52, 60},
    Green{64, 160, 80}, White{255, 255, 255}, Cream{250, 234, 200}, Brown{120, 72, 40}, Pink{246, 150, 180}, Teal{40, 160, 160};

bool Disc(float u, float v, float x, float y, float r) {
    return std::hypot(u - x, v - y) < r;
}
Rgb Sun(float u, float v) {
    const float a = std::atan2(v - .5f, u - .5f), r = std::hypot(u - .5f, v - .5f);
    if (Disc(u, v, .43f, .46f, .022f) || Disc(u, v, .57f, .46f, .022f))
        return Ink;
    if (v > .53f && Disc(u, v, .5f, .52f, .075f) && !Disc(u, v, .5f, .50f, .065f))
        return Ink;
    return r < .17f ? Yellow : r < .25f + .06f * std::cos(a * 10) ? Orange : Blue;
}
Rgb Stripes(float u, float v) {
    return v < .12f ? Ink : int((u + v) * 8) % 2 ? Red : Cream;
}
Rgb Apple(float u, float v) {
    if (u > .49f && u < .53f && v > .16f && v < .34f)
        return Brown;
    if (Disc(u, v, .62f, .12f, .13f) && Disc(u, v, .58f, .29f, .13f))
        return Green;
    if (Disc(u, v, .34f, .48f, .05f))
        return Pink;
    return Disc(u, v, .39f, .54f, .23f) || Disc(u, v, .61f, .54f, .23f) || Disc(u, v, .5f, .62f, .24f) ? Red : Clear;
}
Rgb Book(float u, float v) {
    return u < .1f ? Brown : u > .25f && u < .8f && v > .2f && v < .34f ? Cream : Disc(u, v, .52f, .64f, .16f) ? Yellow : Teal;
}
Rgb Crate(float u, float v) {
    const float x = u * 3 - std::floor(u * 3), y = v * 4 - std::floor(v * 4);
    return x < .1f || y < .1f || x > .9f || y > .9f || std::abs(x - y) < .09f ? Brown : Rgb{214, 160, 92};
}
Rgb Checks(float u, float v) {
    return (u < .5f) == (v < .5f) ? Red : Cream;
}
Rgb Flower(float u, float v) {
    if (Disc(u, v, .5f, .5f, .13f))
        return Yellow;
    for (int i = 0; i < 6; ++i)
        if (Disc(u, v, .5f + .24f * std::cos(float(i) * 1.0472f), .5f + .24f * std::sin(float(i) * 1.0472f), .15f))
            return White;
    return Green;
}
Rgb Dots(float u, float v) {
    const float x = u * 5 - std::floor(u * 5), y = v * 5 - std::floor(v * 5);
    return Disc(x, y, .5f, .5f, .28f) ? White : Pink;
}
Rgb Cheeks(float u, float v) {
    return Disc(u, v, .25f, .6f, .1f) || Disc(u, v, .75f, .6f, .1f) ? Pink : Clear;
}

struct Made {
    const char* kind;      // UGC.<kind>
    std::uint32_t slot;
    const char* type;      // of the kind's type field, null: none
    const char16_t* name;
    Drawing drawing;
};
// Newest last, as a player makes them.
const std::vector<Made>& Makings() {
    static const std::vector<Made> all{{"FacePaint", 0, nullptr, u"", Cheeks},
                                       {"MapFloor", 0, nullptr, u"damier", Checks},
                                       {"MapFloor", 1, nullptr, u"pâquerettes", Flower},
                                       {"MapObject", 0, "Cube", u"caisse", Crate},
                                       {"Interior", 0, nullptr, u"papier à pois", Dots},
                                       {"Goods", 0, "Book", u"carnet", Book},
                                       {"Cloth", 1, "Cap", u"casquette rayée", Stripes},
                                       {"Food", 0, nullptr, u"pomme", Apple},
                                       {"Cloth", 0, "TShirtH", u"soleil", Sun}};
    return all;
}
std::uint32_t HashOf(const Made& m) { // any number that is not 0: the game's own is kind << 16 | slot
    return 0x10000u * (1 + std::uint32_t(&m - Makings().data())) | m.slot;
}
void AddFiles(std::map<std::string, Bytes>& files) {
    for (const auto& m : Makings()) {
        char head[32];
        std::snprintf(head, sizeof head, "Ugc/Ugc%s%03u", m.kind, m.slot);
        const std::string stem = head;
        files[stem + ".canvas.zs"] = Pack(Canvas(m.drawing));
        const bool face = stem.find("FacePaint") != stem.npos, flat = m.slot == 0;
        files[stem + ".ugctex.zs"] = Pack(face ? Blocks(m.drawing, 256, false, 8, 32768)
                                          : flat ? Blocks(m.drawing, 512, false, 16, 131072)
                                                 : Blocks(m.drawing, 384, false, 16, 98304));
        if (!face)
            files[stem + "_Thumb.ugctex.zs"] = Pack(flat ? Blocks(m.drawing, 256, true, 8, 65536) : Blocks(m.drawing, 128, true, 4, 16384));
    }
}

// ---- The decoding --------------------------------------------------------------------------------

bool Near(const tlc::Picture& p, const Drawing& d, int tolerance) {
    int bad = 0;
    for (std::uint32_t y = 0; y < p.height; ++y)
        for (std::uint32_t x = 0; x < p.width; ++x) {
            const auto c = d((float(x) + .5f) / float(p.width), (float(y) + .5f) / float(p.height));
            const auto* q = p.rgba.data() + (std::size_t(y) * p.width + x) * 4;
            if (c[0] < 0)
                bad += q[3] != 0;
            else
                bad += q[3] != 255 || std::abs(q[0] - Back(c[0])) > tolerance || std::abs(q[1] - Back(c[1])) > tolerance ||
                       std::abs(q[2] - Back(c[2])) > tolerance;
        }
    return bad * 200 < int(p.width * p.height); // a cell of three colours may miss one
}

void TestSurfaces() {
    // Each size the game writes, read back where it was drawn.
    const auto canvas = tlc::DecodeSurface(Canvas(Sun), SurfaceUse::Canvas);
    CHECK(canvas && canvas->width == 256 && Near(*canvas, Sun, 0));
    const auto holes = tlc::DecodeSurface(Canvas(Apple), SurfaceUse::Canvas);
    CHECK(holes && Near(*holes, Apple, 0));
    for (const auto& [side, alpha, high, size, use] :
         {std::tuple{512, false, 16, 131072, SurfaceUse::Texture}, {384, false, 16, 98304, SurfaceUse::Texture},
          {256, true, 8, 65536, SurfaceUse::Texture}, {256, false, 8, 32768, SurfaceUse::Texture},
          {256, true, 8, 65536, SurfaceUse::Thumb}, {128, true, 4, 16384, SurfaceUse::Thumb}}) {
        const auto p = tlc::DecodeSurface(Blocks(Sun, side, alpha, std::size_t(high), std::size_t(size)), use);
        CHECK(p && int(p->width) == side && int(p->height) == side && Near(*p, Sun, 45)); // 5 bits a channel of linear light: rough in the dark
    }
    const auto seen_through = tlc::DecodeSurface(Blocks(Apple, 256, true, 8, 65536), SurfaceUse::Thumb);
    CHECK(seen_through && seen_through->rgba[3] == 0 && Near(*seen_through, Apple, 45));
    // Any other size is refused, and a size only for its own use.
    for (const std::size_t n : {0, 1, 16383, 16385, 32767, 49152, 65535, 131073, 262143, 262148, 524288})
        for (const auto use : {SurfaceUse::Canvas, SurfaceUse::Texture, SurfaceUse::Thumb})
            CHECK(!tlc::DecodeSurface(Bytes(n), use));
    CHECK(!tlc::DecodeSurface(Bytes(262144), SurfaceUse::Thumb) && !tlc::DecodeSurface(Bytes(131072), SurfaceUse::Canvas));
    const Bytes broken{1, 2, 3}, empty = Pack({});
    CHECK(!tlc::ReadSurface(nullptr, SurfaceUse::Canvas) && !tlc::ReadSurface(&broken, SurfaceUse::Canvas) &&
          !tlc::ReadSurface(&empty, SurfaceUse::Canvas));
    auto cut = Pack(Canvas(Sun));
    cut.resize(cut.size() / 2);
    CHECK(!tlc::ReadSurface(&cut, SurfaceUse::Canvas));
}

void TestColours() {
    const auto colours = [](const Drawing& d) { return tlc::ColoursOf(*tlc::DecodeSurface(Canvas(d), SurfaceUse::Canvas)); };
    const auto is = [](const tlc::DrawnColour& c, const Rgb& rgb) {
        return c.r == Back(rgb[0]) && c.g == Back(rgb[1]) && c.b == Back(rgb[2]);
    };
    const auto sun = colours(Sun);
    CHECK(sun.size() == 4 && is(sun[0], Blue) && is(sun[3], Ink)); // the sky first, the eyes last
    CHECK(colours(Apple).size() == 4 && is(colours(Apple)[0], Red)); // nothing of what is transparent
    CHECK(colours([](float, float) { return Clear; }).empty());
    const auto rainbow = colours([](float u, float v) { return Rgb{int(u * 255), int(v * 255), int((1 - u) * 255)}; });
    CHECK(rainbow.size() == 9); // never more than the page has room for
    for (std::size_t i = 0; i < rainbow.size(); ++i)
        for (std::size_t j = 0; j < i; ++j)
            CHECK(std::max({std::abs(rainbow[i].r - rainbow[j].r), std::abs(rainbow[i].g - rainbow[j].g),
                            std::abs(rainbow[i].b - rainbow[j].b)}) >= 24);
    // The picker: each colour is found again where the cursors say it is.
    for (const auto& rgb : {Blue, Yellow, Orange, Ink, Red, Green, White, Cream, Brown, Pink, Teal, Rgb{0, 0, 0}, Rgb{128, 128, 128}}) {
        const tlc::DrawnColour c{std::uint8_t(rgb[0]), std::uint8_t(rgb[1]), std::uint8_t(rgb[2])};
        const auto at = tlc::PlaceInPicker(c);
        CHECK(at.x >= 0 && at.x <= 1 && at.y >= 0 && at.y <= 1 && at.hue >= 0 && at.hue <= 1);
        const auto back = tlc::PickerAt(at.hue, at.x, at.y);
        CHECK(std::abs(back.r - c.r) <= 2 && std::abs(back.g - c.g) <= 2 && std::abs(back.b - c.b) <= 2);
    }
    // The bar of the game: red, magenta, blue, cyan, green, yellow, red.
    using D = tlc::DrawnColour;
    CHECK((tlc::PickerHue(0) == D{255, 0, 0}) && (tlc::PickerHue(1 / 6.f) == D{255, 0, 255}) && (tlc::PickerHue(2 / 6.f) == D{0, 0, 255}));
    CHECK((tlc::PickerHue(4 / 6.f) == D{0, 255, 0}) && (tlc::PickerAt(0, 0, 0) == D{255, 255, 255}) && (tlc::PickerAt(.3f, .5f, 1) == D{0, 0, 0}));
}

// ---- The list and its uses -----------------------------------------------------------------------

std::optional<tlc::SaveContainer> Parsed(const Writer& w) {
    return tlc::SaveContainer::Parse(w.Build());
}

// A small save: three residents, and the makings of the test.
struct Small {
    std::optional<tlc::SaveContainer> player, mii, map;
    std::map<std::string, Bytes> files;
    tlc::SaveReader file = [this](const std::string& path) -> std::optional<tlc::ByteVector> {
        const auto it = files.find(path);
        return it == files.end() ? std::nullopt : std::optional<tlc::ByteVector>{it->second};
    };
    tlc::Island island;

    explicit Small(bool some, bool entered = false, const char16_t* floor_name = u"damier") {
        const auto lock = tlc::Murmur3("Lock"), none = std::uint32_t(-1);
        Writer p, m, a;
        p.Scalar(FieldType::UInt, "Unlock.EnterAtelierCount", entered);
        for (const char* kind : {"Food", "Cloth", "Goods", "Interior", "Exterior", "MapObject", "MapFloor", "FacePaint"}) {
            std::vector<std::uint32_t> state(4, lock), hash(4), type(4, tlc::Murmur3("Invalid"));
            std::vector<std::u16string> name(4);
            Bytes time;
            Put32(time, 4);
            time.resize(4 + 4 * 8);
            for (const auto& made : Makings())
                if (some && made.kind == std::string_view{kind}) {
                    state[made.slot] = tlc::Murmur3("Obtained");
                    hash[made.slot] = HashOf(made);
                    name[made.slot] = made.name == std::u16string_view{u"damier"} ? floor_name : made.name;
                    if (made.type)
                        type[made.slot] = tlc::Murmur3(made.type);
                    time[4 + made.slot * 8] = std::uint8_t(1 + (&made - Makings().data()));
                }
            const std::string head = std::string("UGC.") + kind + ".";
            p.Words(FieldType::EnumArray, (head + "State").c_str(), state);
            p.Words(FieldType::UIntArray, (head + "Hash").c_str(), hash);
            p.Strings(FieldType::WString32Array, (head + "Name").c_str(), name, 32, true);
            p.entries.push_back({std::uint32_t(FieldType::UInt64Array), tlc::Murmur3((head + "EntryTime").c_str()), 0, time});
            for (const auto& [k, field] : {std::pair{"Cloth", "UGC.Cloth.UgcClothType"}, {"Goods", "UGC.Goods.UgcGoodsType"},
                                           {"MapObject", "UGC.MapObject.UgcMapObjectType"}, {"Exterior", "UGC.Exterior.UgcMapObjectType"}})
                if (k == std::string_view{kind})
                    p.Words(FieldType::EnumArray, field, type);
        }
        m.Strings(FieldType::WString32Array, "Mii.Name.Name", {u"Alpha", u"", u"Beta"}, 32, true);
        m.Words(FieldType::IntArray, "Mii.Location.HouseMapId", {5, none, 7});
        m.Words(FieldType::IntArray, "Mii.MiiMisc.ClothInfo.TopsUGCIndex", {0, 0, 0}); // nobody lives in slot 1
        m.Words(FieldType::IntArray, "Mii.MiiMisc.ClothInfo.HeadwearUGCIndex", {none, none, 1});
        m.Words(FieldType::IntArray, "Mii.MiiMisc.FaceInfo.FacePaintIndex", {none, none, 0});
        std::vector<std::uint32_t> goods(36, none);
        goods[2 * 12 + 3] = goods[2 * 12 + 4] = 0; // twice by the same
        goods[4] = 3;                              // a slot that holds nothing
        m.Words(FieldType::IntArray, "Mii.Belongings.GoodsOwnInfoSlot.UgcGoodsIndex", goods);
        std::vector<std::uint32_t> floor(tlc::MapWidth * tlc::MapHeight, tlc::Murmur3("Grass")), which(floor.size(), none);
        for (const auto& [x, y, slot] : {std::tuple{30, 20, 0u}, {30, 21, 1u}, {12, 9, 0u}, {50, 50, 2u}, {51, 50, none}}) {
            floor[std::size_t(x * int(tlc::MapHeight) + y)] = tlc::Murmur3("UGC");
            which[std::size_t(x * int(tlc::MapHeight) + y)] = slot;
        }
        which[0] = 1; // under a floor of the game: it says nothing
        a.Words(FieldType::UIntArray, "MapGrid.GridX.GridZ.FloorKeyHash", floor);
        a.Words(FieldType::IntArray, "MapGrid.GridX.GridZ.UgcIndex", which);
        a.Words(FieldType::UIntArray, "MapObject.ActorKey", {tlc::Murmur3("HouseOneRoom"), tlc::Murmur3("ObjUgc01_00"), 42});
        a.Words(FieldType::IntArray, "MapObject.Location.GridPosX", {10, 40, 60});
        a.Words(FieldType::IntArray, "MapObject.Location.GridPosY", {11, 41, 61});
        a.Words(FieldType::IntArray, "MapObject.MapLink.LinkedMapId", {7, none, none});
        a.Words(FieldType::UIntArray, "MapObject.UgcObje.UgcId", {0, HashOf(Makings()[3]), 0x999});
        a.Words(FieldType::IntArray, "House.MapId", {none, 7});
        a.Words(FieldType::UIntArray, "House.RoomSettings.OverrideFloorUgcHash", std::vector<std::uint32_t>(18));
        std::vector<std::uint32_t> walls(18);
        walls[9 + 2] = HashOf(Makings()[4]);
        a.Words(FieldType::UIntArray, "House.RoomSettings.OverrideWallUgcHash", walls);
        player = Parsed(p), mii = Parsed(m), map = Parsed(a);
        if (some)
            AddFiles(files);
    }
    bool Read() {
        island = tlc::DecodeIsland(&*player, &*mii, &*map);
        auto made = tlc::ReadCreations(*player, file);
        if (made)
            tlc::PlaceCreations(island, std::move(*made), *mii, *map);
        return made.has_value();
    }
    const tlc::Creation& Get(CreationKind kind, std::uint32_t slot) const {
        static const tlc::Creation none;
        for (const auto& c : island.creations->all)
            if (c.kind == kind && c.slot == slot)
                return c;
        CHECK(!"creation not listed");
        return none;
    }
};

void TestList() {
    Small none{false};
    CHECK(none.Read() && none.island.creations->all.empty()); // read, and empty
    CHECK((*none.island.floor)[30 * tlc::MapHeight + 20] == tlc::Murmur3("UGC")); // still unknown
    const auto save = SyntheticSave(1);
    CHECK(!tlc::ReadCreations(*tlc::SaveContainer::Parse(save.at("Player.sav")), {})); // no table: not the same thing

    Small s{true};
    CHECK(s.Read());
    const auto& all = s.island.creations->all;
    CHECK(all.size() == Makings().size()); // a Lock slot is never a creation
    CHECK(all.front().name == "soleil" && all.back().kind == CreationKind::FacePaint); // newest first
    std::set<std::uint32_t> looks, grounds;
    for (const auto& c : all) {
        CHECK(c.look != 0 && c.ground != 0 && looks.insert(c.look).second && grounds.insert(c.ground).second);
        CHECK(c.canvas && c.texture && (c.thumb != nullptr) == (c.kind != CreationKind::FacePaint));
        CHECK(s.island.creations->Find(c.ground) == &c);
    }
    CHECK(!s.island.creations->Find(0) && !s.island.creations->Find(tlc::Murmur3("Grass")));
    using V = std::vector<std::uint32_t>;
    CHECK((s.Get(CreationKind::Cloth, 0).residents == V{0, 2}));
    CHECK((s.Get(CreationKind::Cloth, 1).residents == V{2}) && s.Get(CreationKind::Cloth, 1).type == tlc::Murmur3("Cap"));
    CHECK((s.Get(CreationKind::Goods, 0).residents == V{2}) && (s.Get(CreationKind::FacePaint, 0).residents == V{2}));
    const auto& wall = s.Get(CreationKind::Interior, 0);
    CHECK((wall.residents == V{2}) && wall.cells.size() == 1 && wall.cells[0].x == 10 && wall.cells[0].y == 11);
    CHECK(s.Get(CreationKind::Food, 0).residents.empty() && s.Get(CreationKind::Food, 0).cells.empty());
    const auto& checks = s.Get(CreationKind::MapFloor, 0);
    CHECK(checks.cells.size() == 2 && checks.cells[0].x == 12 && checks.cells[1].y == 20); // west to east
    const auto cell = [&](int x, int y) { return (*s.island.floor)[std::size_t(x * int(tlc::MapHeight) + y)]; };
    CHECK(cell(30, 20) == checks.ground && cell(12, 9) == checks.ground && cell(30, 21) == s.Get(CreationKind::MapFloor, 1).ground);
    CHECK(cell(50, 50) == tlc::Murmur3("UGC") && cell(51, 50) == tlc::Murmur3("UGC") && cell(0, 0) == tlc::Murmur3("Grass"));
    CHECK((*s.island.placed)[1].creation == s.Get(CreationKind::MapObject, 0).ground && (*s.island.placed)[2].creation == 0);

    // Renamed in the game: its pages are drawn again, the maps are not.
    {
        Small renamed{true, false, u"damier rouge"};
        CHECK(renamed.Read());
        const auto& c = renamed.Get(CreationKind::MapFloor, 0);
        CHECK(c.name == "damier rouge" && c.look != checks.look && c.ground == checks.ground);
    }

    // Drawn again in the game: another look, so other keys; without its files it stays, without a picture.
    const auto before = checks.look;
    s.files["Ugc/UgcMapFloor000.canvas.zs"] = Pack(Canvas(Dots));
    s.files["Ugc/UgcMapFloor000.ugctex.zs"] = {1, 2, 3};
    CHECK(s.Read() && s.Get(CreationKind::MapFloor, 0).look != before);
    const auto cover = tlc::CreationCover(s.Get(CreationKind::MapFloor, 0), 8); // its texture is damaged: the canvas
    CHECK(cover && cover->width == 8 && cover->pixels[3] == 255);
    // Every file of a drawing cut anywhere, or with bytes changed: a picture or none, never anything else.
    {
        const auto good = s.files;
        std::uint32_t seed = 5;
        const auto r = [&] { return seed = seed * 1664525u + 1013904223u, seed >> 8; };
        for (int i = 0; i < 400; ++i) {
            s.files = good;
            for (auto& [name, bytes] : s.files) {
                if (r() % 3 == 0)
                    bytes.resize(r() % (bytes.size() + 1));
                for (auto n = r() % 3; n > 0 && !bytes.empty(); --n) // the heads more often than the pixels
                    bytes[r() % (r() % 2 ? bytes.size() : std::min<std::size_t>(bytes.size(), 24))] = std::uint8_t(r());
            }
            CHECK(s.Read());
            const auto& c = s.island.creations->all[r() % s.island.creations->all.size()];
            for (const auto& p : {tlc::CreationThumb(c), tlc::CreationDrawing(c), tlc::CreationTexture(c)})
                CHECK(!p || (p->width && p->rgba.size() == std::size_t(p->width) * p->height * 4));
            const auto small = tlc::CreationCover(c, 8);
            CHECK(!small || small->pixels.size() == 8 * 8 * 4);
        }
        s.files = good;
    }
    s.files.clear();
    CHECK(s.Read() && s.island.creations->all.size() == Makings().size());
    CHECK(!tlc::CreationThumb(s.island.creations->all[0]) && !tlc::CreationCover(s.island.creations->all[0], 8));
}

// ---- The page, without the game ------------------------------------------------------------------

struct Page {
    Small save;
    tlc::StudioPage page;
    page_test::Tick tick;
    explicit Page(bool some, bool entered = false) : save{some, entered} {
        CHECK(save.Read());
        Save();
        Step();
    }
    void Save() {
        const std::function<std::optional<tlc::ByteVector>(const std::string&)> file = save.file;
        page.Save({1, save.island, *save.player, *save.mii, *save.map, file});
    }
    void Step(int n = 1) {
        for (int i = 0; i < n; ++i)
            tick.Next(), page.Publish(tick);
    }
    std::int64_t I(const char* name) { return tick.ints[name]; }
};

void TestPage() {
    {
        tlc::StudioPage page;
        page_test::Tick tick;
        page.Publish(tick);
        CHECK(tick.ints["studio.ready"] == 0); // no save yet: nothing is said of it
        CHECK(!page.Act(tick, "studio_open", 0));
    }
    {
        Page p{false};
        CHECK(p.I("studio.ready") == 1 && p.I("studio.empty") == 1 && p.I("studio.count") == 0 && p.I("studio.tabs") == 0);
        CHECK(p.tick.texts["studio.empty_src"] == "module:tlc:studio:empty:0" + DefaultTag); // never in the workshop: nothing of it
        CHECK(!p.page.Act(p.tick, "studio_open", 0) && !p.page.Act(p.tick, "studio_tab", 0));
        Page q{false, true};
        CHECK(q.tick.texts["studio.empty_src"] == "module:tlc:studio:empty:1" + DefaultTag);
    }
    Page p{true};
    const auto n = std::int64_t(Makings().size());
    CHECK(p.I("studio.empty") == 0 && p.I("studio.count") == n && p.I("studio.tabs") == 8); // no front of a house
    CHECK(!p.tick.moving && p.I("studio.list_fx") == 255);
    // A tab: the list goes in 4 frames, comes in 6, and changes only while it is not seen.
    CHECK(p.page.Act(p.tick, "studio_tab", 1) && !p.page.Act(p.tick, "studio_tab", 2));
    int frames = 0;
    for (auto count = p.I("studio.count"); frames == 0 || p.tick.moving; ++frames) {
        p.Step();
        CHECK(p.I("studio.count") == count || p.I("studio.list_fx") == 0);
        count = p.I("studio.count");
    }
    CHECK(frames >= 10 && frames <= 13 && p.I("studio.count") == 2 && p.I("studio.tab") == 1);
    CHECK(p.page.Act(p.tick, "studio_tab", 0));
    p.Step(14);
    CHECK(p.I("studio.count") == n);

    // A card waits for its picture.
    p.tick.here = false;
    CHECK(p.page.Act(p.tick, "studio_open", 0) && !p.page.Act(p.tick, "studio_open", 99));
    p.Step(5);
    CHECK(p.I("studio.has_card") == 0 && !p.tick.texts["studio.card_want"].empty());
    p.tick.here = true;
    p.Step(12);
    CHECK(p.I("studio.has_card") == 1 && p.I("studio.card_fx") == 255 && p.I("studio.veil") == 200 && p.I("studio.gallery_live") == 0);
    CHECK(p.I("studio.left_fx") == 0 && p.I("studio.right_fx") == 255 && p.I("studio.can_locate") == 0);
    CHECK(!p.page.Act(p.tick, "studio_prev", 0) && !p.page.Act(p.tick, "studio_locate", 0));
    CHECK(p.page.Act(p.tick, "studio_next", 0) && !p.page.Act(p.tick, "studio_next", 0)); // one at a time
    auto card = p.tick.texts["studio.card"];
    for (int i = 0; i < 12; ++i) {
        p.Step();
        CHECK(p.tick.texts["studio.card"] == card || p.I("studio.body_fx") == 0);
        card = p.tick.texts["studio.card"];
    }
    CHECK(p.I("studio.body_fx") == 255 && p.I("studio.card_dx") == 0 && p.I("studio.left_fx") == 255);
    // A face seen meanwhile: another picture of the card. (Here the host has none: the same key.)
    CHECK(card == p.tick.texts["studio.card"]);

    // The model: the card goes, the gallery goes, the drawing comes; and back.
    CHECK(p.page.Act(p.tick, "studio_model", 0));
    for (int i = 0; i < 40; ++i) {
        p.Step();
        CHECK(p.I("studio.gallery") == 0 || p.I("studio.model") == 0); // never both
    }
    CHECK(p.I("studio.model_on") == 1 && p.I("studio.model_fx") == 255 && p.I("studio.has_card") == 0 && !p.tick.moving);
    CHECK(!p.tick.texts["studio.canvas"].empty() && p.I("studio.has_colours") == 0); // nothing drawn here: no colour known
    CHECK(p.page.Act(p.tick, "studio_grid", 2) && !p.page.Act(p.tick, "studio_grid", 4) && !p.page.Act(p.tick, "studio_colour", 0));
    p.Step(10);
    CHECK(p.I("studio.grid0_fx") == 255 && p.I("studio.grid1_fx") == 255 && p.I("studio.grid2_fx") == 0);
    // Away and back: the model is still there, as it was left beside the game's workshop.
    p.tick.shown = false;
    p.Step(3);
    p.tick.shown = true;
    p.Step();
    CHECK(p.I("studio.model_on") == 1);
    CHECK(p.page.Act(p.tick, "studio_gallery", 0));
    p.Step(30);
    CHECK(p.I("studio.model") == 0 && p.I("studio.gallery_fx") == 255 && p.I("studio.count") == n);

    // Locate: the first place, then the next, then the first again. Its kind is the sixth.
    for (int i = 0; i < int(n); ++i)
        if (p.tick.texts["studio.t" + std::to_string(i)].ends_with([&] {
                char look[16];
                std::snprintf(look, sizeof look, "%08x%s", p.save.Get(CreationKind::MapFloor, 0).look, DefaultTag.c_str());
                return std::string(look);
            }()))
            CHECK(p.page.Act(p.tick, "studio_open", i));
    p.Step(14);
    CHECK(p.I("studio.can_locate") == 1);
    for (const int x : {12, 30, 12})
        CHECK(p.page.Act(p.tick, "studio_locate", 0) && p.tick.located && p.tick.located->x == x);

    // Thrown away in the game while its card is open, and its tab chosen: nothing is left hanging.
    p.save.files.clear();
    CHECK(p.save.Read());
    p.Save();
    p.Step();
    CHECK(p.I("studio.has_card") == 0 && p.I("studio.count") == n);
}

// ---- On the real save and the player's game ------------------------------------------------------

// The place of a field's value, or of its heap, in the bytes of a save.
std::size_t Field(const Bytes& b, const std::string& name) {
    const auto word = [&](std::size_t at) {
        std::uint32_t v;
        std::memcpy(&v, b.data() + at, 4);
        return v;
    };
    for (std::size_t at = 0x20; at < word(8); at += 8)
        if (word(at) == tlc::Murmur3(name.c_str()))
            return at + 4;
    CHECK(!"field");
    return 0;
}
std::size_t Heap(const Bytes& b, const std::string& name) {
    std::uint32_t at;
    std::memcpy(&at, b.data() + Field(b, name), 4);
    return at;
}
void Set(Bytes& b, const std::string& name, std::size_t i, std::uint32_t v) {
    std::memcpy(b.data() + Heap(b, name) + 4 + i * 4, &v, 4);
}

// Puts the makings of the test in the real save, in memory: worn, owned and laid on the island.
void Fill(std::map<std::string, Bytes>& files) {
    auto &player = files["Player.sav"], &mii = files["Mii.sav"], &map = files["Map.sav"];
    const auto save = tlc::SaveContainer::Parse(player), homes = tlc::SaveContainer::Parse(mii), old = tlc::SaveContainer::Parse(map);
    const auto island = tlc::DecodeIsland(&*save, &*homes, &*old);
    for (const auto& m : Makings()) {
        const std::string head = std::string("UGC.") + m.kind + ".";
        Set(player, head + "State", m.slot, tlc::Murmur3("Obtained"));
        Set(player, head + "Hash", m.slot, HashOf(m));
        const std::uint64_t time = 1'700'000'000 + std::uint64_t(&m - Makings().data());
        std::memcpy(player.data() + Heap(player, head + "EntryTime") + 4 + m.slot * 8, &time, 8);
        if (m.type)
            Set(player, m.kind == std::string_view{"Cloth"} ? "UGC.Cloth.UgcClothType"
                        : m.kind == std::string_view{"Goods"} ? "UGC.Goods.UgcGoodsType" : "UGC.MapObject.UgcMapObjectType",
                m.slot, tlc::Murmur3(m.type));
        // The width of a name is not told by the array: from one name to the next, as the game's types say.
        const auto texts = Heap(player, head + "Name");
        std::uint32_t type = 0;
        for (std::size_t at = 0x20; at < Field(player, head + "Name") - 4; at += 8) {
            std::uint32_t v[2];
            std::memcpy(v, player.data() + at, 8);
            type = v[0] == 0 ? v[1] : type;
        }
        const std::size_t units = type == std::uint32_t(FieldType::WString16Array) ? 16 : type == std::uint32_t(FieldType::WString32Array) ? 32 : 64;
        const std::u16string name = m.name;
        std::memcpy(player.data() + texts + 4 + m.slot * units * 2, name.c_str(), (name.size() + 1) * 2);
    }
    std::vector<std::uint32_t> slots;
    for (const auto& r : *island.residents)
        slots.push_back(r.slot);
    for (std::size_t i = 0; i < std::min<std::size_t>(slots.size(), 4); ++i)
        Set(mii, "Mii.MiiMisc.ClothInfo.TopsUGCIndex", slots[i], 0);
    Set(mii, "Mii.MiiMisc.ClothInfo.HeadwearUGCIndex", slots.back(), 1);
    Set(mii, "Mii.Belongings.GoodsOwnInfoSlot.UgcGoodsIndex", slots[0] * 12, 0);
    // A square of land with nothing on it, for a floor of each and the crate in the middle.
    const auto floor = *island.floor;
    const auto free = [&](int x, int y) {
        const auto f = floor[std::size_t(x * int(tlc::MapHeight) + y)];
        return f != tlc::Murmur3("Water") && f != tlc::Murmur3("Beach") &&
               std::ranges::none_of(*island.placed, [&](const tlc::PlacedObject& o) {
                   return std::abs(o.cell.x - x) <= 1 && std::abs(o.cell.y - y) <= 1;
               });
    };
    const auto grass = tlc::Murmur3("Grass");
    int done = 0;
    for (int x = 2; x < int(tlc::MapWidth) - 6 && !done; ++x)
        for (int y = 2; y < int(tlc::MapHeight) - 5 && !done; ++y) {
            bool ok = true;
            for (int i = 0; i < 4; ++i)
                for (int j = 0; j < 3; ++j)
                    ok = ok && free(x + i, y + j) && floor[std::size_t((x + i) * int(tlc::MapHeight) + y + j)] == grass;
            if (!ok)
                continue;
            for (int i = 0; i < 4; ++i)
                for (int j = 0; j < 3; ++j) {
                    const auto at = std::size_t((x + i) * int(tlc::MapHeight) + y + j);
                    Set(map, "MapGrid.GridX.GridZ.FloorKeyHash", at, tlc::Murmur3("UGC"));
                    Set(map, "MapGrid.GridX.GridZ.UgcIndex", at, i < 2 ? 0 : 1);
                }
            const auto keys = *old->Words("MapObject.ActorKey");
            const auto slot = std::size_t(std::ranges::find(keys, 0u) - keys.begin());
            CHECK(slot < keys.size());
            Set(map, "MapObject.ActorKey", slot, tlc::Murmur3("ObjUgc01_00"));
            Set(map, "MapObject.Location.GridPosX", slot, std::uint32_t(x + 2));
            Set(map, "MapObject.Location.GridPosY", slot, std::uint32_t(y + 1));
            Set(map, "MapObject.UgcObje.UgcId", slot, HashOf(Makings()[3]));
            done = x * 1000 + y;
        }
    CHECK(done != 0);
    std::printf("studio: creations laid on the island at %d, %d\n", done / 1000, done % 1000);
    const auto houses = *old->Words("House.MapId");
    const auto home = std::size_t(std::ranges::find_if(houses, [](std::uint32_t v) { return std::int32_t(v) >= 0; }) - houses.begin());
    if (home < houses.size())
        Set(map, "House.RoomSettings.OverrideWallUgcHash", home * 9, HashOf(Makings()[4]));
    AddFiles(files);
}

void Film(const char* save_dir, const char* romfs, const char* out_dir) {
    namespace fs = std::filesystem;
    fs::path out;
    if (out_dir)
        out = fs::path{out_dir} / "studio", fs::create_directories(out);
    const std::string at = out.string();
    cards_test::Stage s{save_dir, romfs, out_dir ? at.c_str() : nullptr};
    const auto still = [&](const char* name) { CHECK(s.Until(20, [&] {
        std::scoped_lock lock{s.mutex};
        return s.I("studio.ready") == 1 && std::ranges::all_of(ShownPictures(s.host), [&](const std::string& k) { return k.empty() || s.pictures.contains(k); });
    })); s.Rest(); CHECK(s.Watch(name, [] {}, [] { return true; })); };
    const auto quiet = [&](int ticks) { return [n = ticks]() mutable { return --n <= 0; }; };
    s.host.page = "atelier";
    // The real save as it is: one resident wears a paint whose file is not in our copy of the save.
    CHECK(s.Until(60, [&] { return s.I("studio.ready") == 1; }));
    still("real");
    CHECK(s.I("studio.empty") == 0 && s.I("studio.count") == 1 && s.I("studio.tabs") == 2);
    // Without it: nothing made yet.
    auto kept = s.files;
    Set(s.files["Player.sav"], "UGC.FacePaint.State", 0, tlc::Murmur3("Lock"));
    s.host.Put(s.files);
    CHECK(s.Until(20, [&] { return s.I("studio.empty") == 1; }));
    still("empty");
    const std::uint32_t once = 1;
    std::memcpy(s.files["Player.sav"].data() + Field(s.files["Player.sav"], "Unlock.EnterAtelierCount"), &once, 4);
    s.host.Put(s.files);
    CHECK(s.Until(20, [&] { return s.T("studio.empty_src").ends_with("empty:1" + FrenchTag); }));
    still("empty_entered");

    s.files = std::move(kept);
    Fill(s.files);
    s.host.Put(s.files);
    const auto all = std::int64_t(Makings().size());
    CHECK(s.Until(20, [&] { return s.I("studio.count") == all; }));
    still("gallery");
    CHECK(s.Act("studio_tab", 1));
    CHECK(s.Watch("tab", [] {}, quiet(16)));
    still("tab_rest");
    CHECK(s.I("studio.count") == 2 && s.Act("studio_tab", 0));
    s.Rest();

    CHECK(s.Act("studio_open", 0));
    CHECK(s.Until(10, [&] { return s.I("studio.has_card") == 1; })); // its first frame is this one: filmed again below
    s.Rest();
    CHECK(s.Act("studio_close"));
    CHECK(s.Watch("card_close", [] {}, [&] { return s.I("studio.has_card") == 0; }));
    s.Rest(5);
    CHECK(s.Act("studio_open", 0));
    CHECK(s.Watch("card_open", [] {}, [&] { return s.I("studio.card_fx") == 255; }));
    still("card");
    CHECK(s.Act("studio_next"));
    CHECK(s.Watch("card_next", [] {}, quiet(14)));
    CHECK(s.Act("studio_prev"));
    s.Rest();

    CHECK(s.Act("studio_model"));
    CHECK(s.Watch("model_open", [] {}, [&] { return s.I("studio.model_fx") == 255; }));
    CHECK(s.Act("studio_grid", 2));
    CHECK(s.Watch("grid", [] {}, quiet(10)));
    still("model");
    CHECK(s.I("studio.colours") >= 4 && s.I("studio.has_folds") == 1);
    CHECK(s.Act("studio_colour", 1));
    CHECK(s.Watch("colour", [] {}, quiet(24)));
    CHECK(s.Act("studio_folds"));
    CHECK(s.Watch("folds", [] {}, quiet(8)));
    still("model_plain");
    CHECK(s.Act("studio_gallery"));
    CHECK(s.Watch("model_close", [] {}, quiet(24)));

    // The crate: the block's folds, and its place on the island.
    for (std::int64_t i = 0; i < all; ++i)
        if (Makings()[std::size_t(all - 1 - i)].kind == std::string_view{"MapObject"})
            CHECK(s.Act("studio_open", i));
    CHECK(s.Until(10, [&] { return s.I("studio.card_fx") == 255; }));
    still("card_crate");
    CHECK(s.I("studio.can_locate") == 1 && s.Act("studio_model"));
    CHECK(s.Until(10, [&] { return s.I("studio.model_fx") == 255; }));
    CHECK(s.Act("studio_folds") && s.Act("studio_grid", 3));
    still("model_crate");
    CHECK(s.Act("studio_gallery"));
    s.Rest(40);
    for (std::int64_t i = 0; i < all; ++i)
        if (Makings()[std::size_t(all - 1 - i)].kind == std::string_view{"MapObject"})
            CHECK(s.Act("studio_open", i));
    CHECK(s.Until(10, [&] { return s.I("studio.card_fx") == 255; }) && s.Act("studio_locate"));
    CHECK(s.Until(5, [&] { return s.I("nav.tab") == 0; })); // the island's page
}

// The two maps, with the makings on them.
void Maps(const char* save_dir, const char* romfs, const char* out_dir) {
    std::map<std::string, Bytes> files;
    for (const char* name : {"Player.sav", "Mii.sav", "Map.sav"})
        files[name] = Slurp(std::filesystem::path{save_dir} / name);
    Fill(files);
    const auto player = tlc::SaveContainer::Parse(files["Player.sav"]), mii = tlc::SaveContainer::Parse(files["Mii.sav"]),
               map = tlc::SaveContainer::Parse(files["Map.sav"]);
    auto island = tlc::DecodeIsland(&*player, &*mii, &*map);
    const auto blank = island;
    auto made = tlc::ReadCreations(*player, [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        return files.contains(path) ? std::optional{files[path]} : std::nullopt;
    });
    CHECK(made.has_value());
    tlc::PlaceCreations(island, std::move(*made), *mii, *map);
    const tlc::CatalogReader read = [&](const std::string& path) -> std::optional<tlc::ByteVector> {
        const auto name = path.starts_with("base:") ? path.substr(5) : path;
        auto bytes = Slurp(std::filesystem::path{romfs} / name);
        return bytes.empty() ? std::nullopt : std::optional{std::move(bytes)};
    };
    const tlc::AstcDecoder astc{&EdenAstc, nullptr};
    const auto catalog = tlc::Catalog::Load(read, "EUfr");
    CHECK(catalog);
    if (!catalog)
        return;
    const std::atomic<bool> stop{false};
    const auto flat = tlc::MapArt::Load(read, *catalog, astc, island), old = tlc::MapArt::Load(read, *catalog, astc, blank);
    CHECK(flat && old && !flat->HasGaps(island) && old->HasGaps(blank)); // hatched before, drawn now
    const auto ground = tlc::RenderGround(island, *catalog, read, astc, stop);
    CHECK(ground.has_value());
    if (!flat || !ground)
        return;
    const auto cell = island.creations->all.front().cells; // none: a shirt
    CHECK(cell.empty());
    tlc::Position at{};
    for (const auto& c : island.creations->all)
        if (c.kind == CreationKind::MapObject && !c.cells.empty())
            at = c.cells[0];
    std::size_t index = 0;
    for (std::size_t i = 0; i < island.placed->size(); ++i)
        if ((*island.placed)[i].creation != 0)
            index = i;
    CHECK(ground->placed[index].drawn); // the block, with its drawing on it
    // Around (cx, cy), the red of the checks is there; the hatching is not.
    const auto red = [&](const tlc::Picture& p, float px, float x0, float y0) {
        int n = 0;
        for (float y = float(at.y) - 1; y < float(at.y) + 2; y += .1f)
            for (float x = float(at.x) - 2; x < float(at.x); x += .1f) {
                const auto ix = int((x - x0) * px), iy = int((y - y0) * px);
                const auto* c = p.rgba.data() + (std::size_t(iy) * p.width + std::size_t(ix)) * 4;
                n += c[0] > c[1] + 60 && c[0] > c[2] + 60;
            }
        return n;
    };
    const tlc::MapView view;
    const auto quick = flat->Draw(island, {}, view), scene = flat->Draw(island, {}, view, &*ground), hatched = old->Draw(blank, {}, view);
    const auto px = float(tlc::MapCellPx);
    CHECK(red(quick, px, 0, 0) > 150 && red(scene, px, 0, 0) > 100 && red(hatched, px, 0, 0) < 20);
    if (out_dir) {
        const auto out = std::filesystem::path{out_dir} / "studio";
        for (const auto& [name, p] : {std::pair{"map_quick", &quick}, {"map_scene", &scene}, {"map_before", &hatched}}) {
            std::ofstream f{out / (std::string(name) + ".rgba"), std::ios::binary};
            f.write(reinterpret_cast<const char*>(&p->width), 4).write(reinterpret_cast<const char*>(&p->height), 4);
            f.write(reinterpret_cast<const char*>(p->rgba.data()), std::streamsize(p->rgba.size()));
        }
    }
}

} // namespace studio_test

// save_dir: a real save, romfs: the game's files, out: where to write pictures; each may be null.
void TestStudioPage(const char* save_dir, const char* romfs, const char* out) {
    studio_test::TestSurfaces();
    studio_test::TestColours();
    studio_test::TestList();
    studio_test::TestPage();
    if (save_dir && romfs) {
        studio_test::Film(save_dir, romfs, out);
        studio_test::Maps(save_dir, romfs, out);
    }
}
