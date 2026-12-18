// SPDX-License-Identifier: GPL-3.0-or-later
// Included by test_main.cpp inside its anonymous namespace. save_dir and romfs may be null.
// BYML and catalogue. Synthetic tables are made up here; the real ones are only read from the
// player's RomFS given on the command line, and only counts are printed.
} // namespace

#include <bit>

#include "byml.h"
#include "catalog.h"

namespace {
namespace catalog_test {

// ---- Writers for made-up game files ---------------------------------------------------------------

struct Value {
    std::uint8_t type = 0xFF;
    std::uint64_t bits = 0;
    std::string text;
    std::vector<Value> items;
    std::vector<std::pair<std::string, Value>> fields;
};
Value Str(std::string s) {
    Value v;
    v.type = 0xA0;
    v.text = std::move(s);
    return v;
}
Value Num(std::uint8_t type, std::uint64_t bits) {
    Value v;
    v.type = type;
    v.bits = bits;
    return v;
}
Value I32(std::int32_t x) { return Num(0xD1, std::uint32_t(x)); }
Value U32(std::uint32_t x) { return Num(0xD3, x); }
Value Flag(bool x) { return Num(0xD0, x); }
Value F32(float x) { return Num(0xD2, std::bit_cast<std::uint32_t>(x)); }
Value Null() { return Num(0xFF, 0); }
Value List(std::vector<Value> items) {
    Value v;
    v.type = 0xC0;
    v.items = std::move(items);
    return v;
}
Value Dict(std::vector<std::pair<std::string, Value>> fields) {
    Value v;
    v.type = 0xC1;
    v.fields = std::move(fields);
    return v;
}

class BymlWriter {
public:
    explicit BymlWriter(bool big) : big_(big) {}

    Bytes Write(const Value& root) {
        Collect(root);
        out_ = {std::uint8_t(big_ ? 'B' : 'Y'), std::uint8_t(big_ ? 'Y' : 'B')};
        Put(7, 2);
        const auto header = out_.size();
        out_.resize(16);
        const auto keys = Table(keys_);
        const auto strings = strings_.empty() ? 0 : Table(strings_);
        const auto at = Node(root);
        Patch(header, keys, 4);
        Patch(header + 4, strings, 4);
        Patch(header + 8, at, 4);
        return out_;
    }

private:
    void Collect(const Value& v) {
        if (v.type == 0xA0 && std::find(strings_.begin(), strings_.end(), v.text) == strings_.end())
            strings_.insert(std::lower_bound(strings_.begin(), strings_.end(), v.text), v.text);
        for (const auto& i : v.items)
            Collect(i);
        for (const auto& [k, f] : v.fields) {
            if (std::find(keys_.begin(), keys_.end(), k) == keys_.end())
                keys_.insert(std::lower_bound(keys_.begin(), keys_.end(), k), k);
            Collect(f);
        }
    }
    void Put(std::uint64_t v, int n) {
        for (int i = 0; i < n; ++i)
            out_.push_back(std::uint8_t(v >> (8 * (big_ ? n - 1 - i : i))));
    }
    void Patch(std::size_t at, std::uint64_t v, int n) {
        for (int i = 0; i < n; ++i)
            out_[at + i] = std::uint8_t(v >> (8 * (big_ ? n - 1 - i : i)));
    }
    void Align() {
        while (out_.size() % 4)
            out_.push_back(0);
    }
    std::uint32_t Table(const std::vector<std::string>& list) {
        Align();
        const auto at = out_.size();
        out_.push_back(0xC2);
        Put(list.size(), 3);
        std::size_t offset = 4 + 4 * (list.size() + 1);
        for (const auto& s : list) {
            Put(offset, 4);
            offset += s.size() + 1;
        }
        Put(offset, 4);
        for (const auto& s : list) {
            out_.insert(out_.end(), s.begin(), s.end());
            out_.push_back(0);
        }
        return std::uint32_t(at);
    }
    std::uint32_t Scalar(const Value& v) {
        switch (v.type) {
        case 0xA0:
            return std::uint32_t(std::find(strings_.begin(), strings_.end(), v.text) - strings_.begin());
        case 0xC0:
        case 0xC1:
            return Node(v);
        case 0xD4:
        case 0xD5:
        case 0xD6: {
            Align();
            const auto at = out_.size();
            Put(v.bits, 8);
            return std::uint32_t(at);
        }
        default:
            return std::uint32_t(v.bits);
        }
    }
    std::uint32_t Node(const Value& v) {
        Align();
        const auto at = out_.size();
        out_.push_back(v.type);
        if (v.type == 0xC0) {
            Put(v.items.size(), 3);
            for (const auto& i : v.items)
                out_.push_back(i.type);
            Align();
            const auto slots = out_.size();
            out_.resize(slots + 4 * v.items.size());
            for (std::size_t i = 0; i < v.items.size(); ++i)
                Patch(slots + 4 * i, Scalar(v.items[i]), 4);
        } else {
            auto fields = v.fields;
            std::sort(fields.begin(), fields.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            Put(fields.size(), 3);
            const auto slots = out_.size();
            out_.resize(slots + 8 * fields.size());
            for (std::size_t i = 0; i < fields.size(); ++i) {
                const auto key = std::find(keys_.begin(), keys_.end(), fields[i].first) - keys_.begin();
                Patch(slots + 8 * i, std::uint64_t(key), 3);
                out_[slots + 8 * i + 3] = fields[i].second.type;
                Patch(slots + 8 * i + 4, Scalar(fields[i].second), 4);
            }
        }
        return std::uint32_t(at);
    }

    bool big_;
    Bytes out_;
    std::vector<std::string> keys_, strings_;
};

void PutLe(Bytes& b, std::uint64_t v, int n) {
    for (int i = 0; i < n; ++i)
        b.push_back(std::uint8_t(v >> (8 * i)));
}
void PatchLe(Bytes& b, std::size_t at, std::uint64_t v, int n) {
    for (int i = 0; i < n; ++i)
        b[at + i] = std::uint8_t(v >> (8 * i));
}

// A zstd frame of raw blocks: what the game's ".zs" files are, minus the compression.
Bytes Zstd(const Bytes& plain) {
    Bytes out;
    PutLe(out, 0xFD2FB528u, 4);
    out.push_back(0xA0); // single segment, 4-byte content size
    PutLe(out, plain.size(), 4);
    std::size_t at = 0;
    do {
        const std::size_t n = std::min<std::size_t>(plain.size() - at, 65536);
        const bool last = at + n == plain.size();
        PutLe(out, std::uint32_t(n << 3 | (last ? 1 : 0)), 3);
        out.insert(out.end(), plain.begin() + std::ptrdiff_t(at), plain.begin() + std::ptrdiff_t(at + n));
        at += n;
    } while (at < plain.size());
    return out;
}

Bytes Msbt(const std::vector<std::pair<std::string, std::u16string>>& texts) {
    const auto section = [](Bytes& out, const char* magic, const Bytes& body) {
        out.insert(out.end(), magic, magic + 4);
        PutLe(out, body.size(), 4);
        out.resize(out.size() + 8);
        out.insert(out.end(), body.begin(), body.end());
        while (out.size() % 16)
            out.push_back(0xAB);
    };
    Bytes labels, strings;
    PutLe(labels, 1, 4);
    PutLe(labels, texts.size(), 4);
    PutLe(labels, 12, 4);
    for (std::size_t i = 0; i < texts.size(); ++i) {
        labels.push_back(std::uint8_t(texts[i].first.size()));
        labels.insert(labels.end(), texts[i].first.begin(), texts[i].first.end());
        PutLe(labels, i, 4);
    }
    PutLe(strings, texts.size(), 4);
    std::size_t offset = 4 + 4 * texts.size();
    for (const auto& t : texts) {
        PutLe(strings, offset, 4);
        offset += 2 * (t.second.size() + 1);
    }
    for (const auto& t : texts) {
        for (const char16_t c : t.second)
            PutLe(strings, c, 2);
        PutLe(strings, 0, 2);
    }
    Bytes out{'M', 's', 'g', 'S', 't', 'd', 'B', 'n', 0xFF, 0xFE, 0, 0, 1, 3, 2, 0};
    out.resize(32);
    section(out, "LBL1", labels);
    section(out, "TXT2", strings);
    return out;
}

Bytes Sarc(const std::vector<std::pair<std::string, Bytes>>& files) {
    Bytes out{'S', 'A', 'R', 'C', 0x14, 0, 0xFF, 0xFE};
    out.resize(0x14);
    out.insert(out.end(), {'S', 'F', 'A', 'T', 12, 0});
    PutLe(out, files.size(), 2);
    PutLe(out, 0x65, 4);
    const std::size_t nodes = out.size();
    out.resize(nodes + 16 * files.size());
    out.insert(out.end(), {'S', 'F', 'N', 'T', 8, 0, 0, 0});
    const std::size_t names = out.size();
    for (std::size_t i = 0; i < files.size(); ++i) {
        PatchLe(out, nodes + 16 * i + 4, 0x01000000u | std::uint32_t((out.size() - names) / 4), 4);
        out.insert(out.end(), files[i].first.begin(), files[i].first.end());
        do
            out.push_back(0);
        while (out.size() % 4);
    }
    while (out.size() % 16)
        out.push_back(0);
    const std::size_t data = out.size();
    PatchLe(out, 12, data, 4);
    for (std::size_t i = 0; i < files.size(); ++i) {
        PatchLe(out, nodes + 16 * i + 8, out.size() - data, 4);
        out.insert(out.end(), files[i].second.begin(), files[i].second.end());
        PatchLe(out, nodes + 16 * i + 12, out.size() - data, 4);
        while (out.size() % 16)
            out.push_back(0);
    }
    PatchLe(out, 8, out.size(), 4);
    return out;
}

// ---- BYML ----------------------------------------------------------------------------------------

// Touches every accessor of every node it can reach, within a budget: a damaged file may share
// one container between many parents.
int Walk(const tlc::Byml::Node& n, int& budget) {
    if (--budget < 0)
        return 0;
    (void)n.kind(), (void)n.String(), (void)n.Bool(), (void)n.Float(), (void)n.Double(), (void)n.Integer();
    (void)n.Get("name"), (void)n.Get("zzz");
    int deepest = 0;
    for (std::size_t i = 0; i < n.Size() && budget > 0; ++i) {
        (void)n.KeyAt(i);
        const auto child = n.At(i);
        if (child.Valid())
            deepest = std::max(deepest, 1 + Walk(child, budget));
    }
    return deepest;
}

Value Sample() {
    return Dict({{"name", Str("hello")},
                 {"neg", I32(-5)},
                 {"big", U32(4000000000u)},
                 {"on", Flag(true)},
                 {"half", F32(0.5f)},
                 {"wide", Num(0xD4, std::uint64_t(-(std::int64_t(1) << 40)))},
                 {"uwide", Num(0xD5, (std::uint64_t(1) << 63) + 5)},
                 {"dbl", Num(0xD6, std::bit_cast<std::uint64_t>(2.25))},
                 {"none", Null()},
                 {"list", List({Str("a"), I32(7), Dict({{"x", U32(1)}}), List({})})}});
}

void TestByml() {
    for (const bool big : {false, true}) {
        const Bytes file = BymlWriter(big).Write(Sample());
        const auto doc = tlc::Byml::Parse(file);
        CHECK(doc && doc->BigEndian() == big && doc->Version() == 7);
        if (!doc)
            continue;
        const auto root = doc->Root();
        CHECK(root.kind() == tlc::Byml::Kind::Dictionary && root.Size() == 10);
        CHECK(root.KeyAt(0) == "big" && root.KeyAt(9) == "wide" && !root.KeyAt(10));
        CHECK(root.Get("name").String() == "hello" && !root.Get("name").Int());
        CHECK(root.Get("neg").Int() == -5 && root.Get("neg").Integer() == -5 && !root.Get("neg").UInt());
        CHECK(root.Get("big").UInt() == 4000000000u && root.Get("big").Integer() == 4000000000ll);
        CHECK(root.Get("on").Bool() == true && root.Get("half").Float() == 0.5f);
        CHECK(root.Get("wide").Int64() == -(std::int64_t(1) << 40));
        CHECK(root.Get("uwide").UInt64() == (std::uint64_t(1) << 63) + 5 && !root.Get("uwide").Integer());
        CHECK(root.Get("dbl").Double() == 2.25);
        CHECK(root.Get("none").kind() == tlc::Byml::Kind::Null && !root.Get("none").Integer());
        CHECK(!root.Get("missing").Valid() && !root.Get("missing").String());
        const auto list = root.Get("list");
        CHECK(list.kind() == tlc::Byml::Kind::Array && list.Size() == 4);
        CHECK(list.At(0).String() == "a" && list.At(1).Int() == 7 && list.At(2).Get("x").UInt() == 1u);
        CHECK(list.At(3).kind() == tlc::Byml::Kind::Array && list.At(3).Size() == 0);
        CHECK(!list.At(4).Valid() && !list.KeyAt(0) && !list.Get("x").Valid());
        int budget = 1000;
        CHECK(Walk(root, budget) == 3);

        // Every truncation, then random damage: no read out of bounds (AddressSanitizer), and
        // what cannot be read is Invalid or nullopt.
        for (std::size_t n = 0; n < file.size(); ++n) {
            const Bytes cut(file.begin(), file.begin() + std::ptrdiff_t(n));
            const auto part = tlc::Byml::Parse(cut);
            CHECK(n >= 16 || !part);
            if (part) {
                int b = 1000;
                Walk(part->Root(), b);
            }
        }
        std::uint32_t rng = big ? 7 : 3;
        for (int i = 0; i < 20000; ++i) {
            auto bad = file;
            for (int k = 0; k <= i % 4; ++k) {
                rng = rng * 1664525 + 1013904223;
                bad[(rng >> 8) % bad.size()] = std::uint8_t(rng >> 24);
            }
            if (const auto damaged = tlc::Byml::Parse(bad)) {
                int b = 2000;
                Walk(damaged->Root(), b);
            }
        }
    }

    // Headers that are not BYML 2-7.
    Bytes file = BymlWriter(false).Write(Sample());
    file[2] = 8;
    CHECK(!tlc::Byml::Parse(file));
    file[2] = 1;
    CHECK(!tlc::Byml::Parse(file));
    file[2] = 7;
    file[0] = 'X';
    CHECK(!tlc::Byml::Parse(file));
    CHECK(!tlc::Byml::Parse(Bytes(16, 0)));

    // An array that holds itself: reading stops at MaxDepth instead of running forever.
    Bytes loop{'Y', 'B', 7, 0};
    PutLe(loop, 0, 4);
    PutLe(loop, 0, 4);
    PutLe(loop, 16, 4);
    loop.insert(loop.end(), {0xC0, 1, 0, 0, 0xC0, 0, 0, 0});
    PutLe(loop, 16, 4);
    if (const auto doc = tlc::Byml::Parse(loop)) {
        int budget = 1000;
        CHECK(Walk(doc->Root(), budget) == tlc::Byml::MaxDepth);
    } else {
        CHECK(false);
    }

    // A string index past its table, and a string without its final zero.
    Bytes strings = BymlWriter(false).Write(Dict({{"s", Str("abc")}}));
    if (auto doc = tlc::Byml::Parse(strings)) {
        CHECK(doc->Root().Get("s").String() == "abc");
    }
    const std::size_t last = strings.size();
    // The root node is written last; its one entry ends with the string index.
    PatchLe(strings, last - 4, 5, 4);
    if (auto doc = tlc::Byml::Parse(strings))
        CHECK(doc->Root().Get("s").kind() == tlc::Byml::Kind::String && !doc->Root().Get("s").String());
    Bytes unterminated{'Y', 'B', 7, 0};
    PutLe(unterminated, 0, 4);
    PutLe(unterminated, 16, 4);
    PutLe(unterminated, 28, 4);
    unterminated.insert(unterminated.end(), {0xC2, 1, 0, 0, 8, 0, 0, 0});
    PutLe(unterminated, 12, 4); // the string starts at the end of the file
    unterminated.insert(unterminated.end(), {0xC0, 1, 0, 0, 0xA0, 0, 0, 0});
    PutLe(unterminated, 0, 4);
    unterminated.insert(unterminated.end(), {'x', 'y'});
    PatchLe(unterminated, 20, 40 - 16, 4); // offset of "xy" from the table
    if (auto doc = tlc::Byml::Parse(unterminated)) {
        CHECK(doc->Root().At(0).kind() == tlc::Byml::Kind::String && !doc->Root().At(0).String());
    } else {
        CHECK(false);
    }
}

// ---- Catalogue on made-up tables -----------------------------------------------------------------

std::string Row(const char* folder, const std::string& name) {
    return std::string("Work/") + folder + "/" + name + ".test__Row.gyml";
}

std::map<std::string, Bytes> FakeGame() {
    std::map<std::string, Bytes> files;
    const auto table = [&](const char* name, std::vector<Value> rows) {
        files[std::string("RSDB/") + name + ".Product.100.rstbl.byml.zs"] =
            Zstd(BymlWriter(false).Write(List(std::move(rows))));
    };
    using tlc::Murmur3;
    files["System/RegionLangMask.txt"] = {'E', 'U', 'e', 'n', '\n', 'N', '\n', '1', '0', '0', '\n'};
    table("FoodParam", {Dict({{"Name", Str("TestBread")}, {"TemporaryId", I32(3)}, {"TextureId", I32(12)},
                              {"Type", U32(Murmur3("Food"))}, {"Price", I32(250)},
                              {"__RowId", Str(Row("Data/FoodParam", "TestBread"))}}),
                        Dict({{"Name", Str("TestSoup")}, {"TemporaryId", I32(-1)}})});
    table("Price", {Dict({{"Price", I32(900)}, {"__RowId", Str(Row("Component/Price", "ClothTopsTest"))}}),
                    Dict({{"Price", I32(1200)}, {"__RowId", Str(Row("Component/Price", "ObjTest"))}}),
                    Dict({{"Price", I32(5000)}, {"__RowId", Str(Row("Component/Price", "Testroom00"))}})});
    table("Cloth", {Dict({{"__RowId", Str("ClothTopsTest")}, {"ClothIndex", I32(5)}, {"Type", Str("Tops")},
                          {"PriceKey", Str("ClothTopsTest")}, {"KeyHash", U32(Murmur3("ClothTopsTest"))}})});
    table("Coordinate", {Dict({{"__RowId", Str(Row("Data/Coordinate", "Coordinate0007"))}, {"SaveIndex", U32(9)},
                               {"ComponentsHash", Dict({{"CoordinateClothInfoRef", U32(1234)}})}})});
    table("CoordinateClothInfo",
          {Dict({{"__RowId", U32(1234)}, {"TopsHash", U32(Murmur3("ClothTopsTest"))}, {"ShoesHash", U32(0)},
                 {"Color", List({Dict({{"Tops", U32(2)}, {"Shoes", U32(0)}}), Dict({{"Tops", U32(3)}})})}})});
    table("GoodsParam", {Dict({{"Name", Str("TestRock")}, {"Attribute", U32(Murmur3("Other"))},
                               {"BuyingPrice", U32(0)}, {"SellingPrice", U32(340)},
                               {"IconName", Str("Treasure_TestRock")}})});
    table("Actor", {Dict({{"Key", Str("ObjTest")}, {"Category", Str("MapObject_Obje_Island")},
                          {"ParentActorHash", U32(0)}}),
                    Dict({{"Key", Str("ObjTest_01")}, {"Category", Str("MapObject_Obje_Island")},
                          {"ParentActorHash", U32(Murmur3("ObjTest"))}}),
                    Dict({{"Key", Str("ObjHouse")}, {"Category", Str("MapObject_House_Outer")},
                          {"ParentActorHash", U32(0)},
                          {"ComponentsKey",
                           Dict({{"MapObjectSubActorRef", Str("Work/Component/Sub/ObjHouse.x.gyml")},
                                 {"OuterHouseChangeColorSettingRef", Str("Work/Component/Colors/ObjHouse.x.gyml")}})}}),
                    Dict({{"Key", Str("NotOutdoors")}, {"Category", Str("Item")}})});
    table("Name", {Dict({{"__RowId", Str(Row("Component/Name", "ObjTest"))}, {"MstxtLabel", Str("ObjTestLabel")},
                         {"ActotNameMstxtType", U32(Murmur3("MapObjectObj_Name"))}}),
                   Dict({{"__RowId", Str(Row("Component/Name", "Grassy"))}, {"MstxtLabel", Str("GroundGrassy")},
                         {"ActotNameMstxtType", U32(Murmur3("Ground_Name"))}}),
                   Dict({{"__RowId", Str(Row("Component/Name", "Testroom00"))}, {"MstxtLabel", Str("Testroom00")},
                         {"ActotNameMstxtType", U32(Murmur3("RoomStyleVariation_Name"))}})});
    table("MapEditSetting", {Dict({{"__RowId", Str(Row("MapEditSetting", "ObjTest"))},
                                   {"ActorOnGridRegionHash", U32(Murmur3("OnlySouth"))}})});
    std::vector<std::pair<std::string, Value>> south;
    for (const char* cell : {"NorthWest_XM1ZM1", "North_X0ZM1", "NorthEast_XP1ZM1", "West_XM1Z0", "Center_X0Z0",
                             "East_XP1Z0", "SouthWest_XM1ZP1", "South_X0ZP1", "SouthEast_XP1ZP1"})
        south.emplace_back(cell, Flag(std::string_view(cell) == "South_X0ZP1"));
    south.emplace_back("__RowId", Str(Row("ActorOnGridRegionSetting", "OnlySouth")));
    table("ActorOnGridRegionSetting", {Dict(south)});
    table("FloorModel", {Dict({{"__RowId", Str(Row("Data/FloorModelParam", "Grassy"))}, {"IsRoad", Flag(false)},
                               {"IsLowland", Flag(false)}, {"Priority", I32(10000)},
                               {"AlbedoTextureName", Str("GroundTexture_Grassy_Alb")},
                               {"EdgeLineMaskTextureName", Str("Edge00_Line_Msk")},
                               {"EdgeCornerMaskTextureName", Str("Edge00_Corner_Msk")},
                               {"EdgeLShapeMaskTextureName", Str("Edge00_LShape_Msk")}}),
                         Dict({{"__RowId", Str(Row("Data/FloorModelParam", "Water"))}, {"IsRoad", Flag(false)},
                               {"IsLowland", Flag(true)}, {"Priority", I32(0)}, {"AlbedoTextureName", Str("")},
                               {"EdgeLineMaskTextureName", Str("Edge00_Line_Msk")},
                               {"EdgeCornerMaskTextureName", Str("Edge09_Corner_Msk")}})});
    // The second object takes the model of the first; its own row is empty, as many of the game's.
    table("ModelInfo", {Dict({{"__RowId", Str(Row("Component/ModelInfo", "ObjTest"))},
                              {"Fmdb", Str("Work/Model/MapObject/TestFile/output/TestModel.fmdb")}}),
                        Dict({{"__RowId", Str(Row("Component/ModelInfo", "ObjHouse"))}, {"Fmdb", Str("")}})});
    const auto part = [](const char* name, const char* actor, const char* type, float x, bool hidden) {
        return Dict({{"__RowId", Str(Row("Component/MapObjectSubActorSet", name))}, {"ActorHash", U32(Murmur3(actor))},
                     {"Type", U32(Murmur3(type))}, {"FreeDirection", F32(90)}, {"InitInvisible", Flag(hidden)},
                     {"NoCreateActor", Flag(false)},
                     {"FreePosition", Dict({{"X", F32(x)}, {"Y", F32(0.5f)}, {"Z", F32(-5)}})}});
    };
    table("SubActorSet", {part("ObjHouse_Door", "ObjTest", "Free", 1.5f, false),
                          part("ObjHouse_Lamp", "ObjTest", "Elsewhere", 1.5f, true)});
    files["Pack/Actor/ObjHouse.pack.zs"] = Zstd(Sarc({
        {"Component/Sub/ObjHouse.x.bgyml",
         BymlWriter(false).Write(Dict({{"SubActorInfoHash", List({U32(Murmur3("ObjHouse_Lamp")), U32(7),
                                                                  U32(Murmur3("ObjHouse_Door"))})}}))},
        {"Component/Colors/ObjHouse.x.bgyml",
         BymlWriter(false).Write(Dict({{"Hilight_00_GanGan", F32(1.5f)}, {"Hilight_13_Bassari", F32(1)},
                                       {"Hilight_16_Sin", F32(1)}, {"Hilight_0x_Waiwai", F32(1)},
                                       {"Hilight_02_Nobody", F32(1)}, {"Hilight_", F32(1)}}))},
    }));
    files["Parameter/GfxCliffSystem/System.gfx__CliffSystemParam.bgyml"] = BymlWriter(false).Write(Dict(
        {{"CliffModel", List({Dict({{"ModelName", Str("TestCliff")}}),
                              Dict({{"ModelName", Str("TestCliff")}, {"Ratio", F32(30)},
                                    {"VariationAnimFrame", I32(1)}}),
                              Dict({{"Ratio", F32(30)}})})}}));
    files["Parameter/GfxGroundSystem/System.gfx__GroundSystemParam.bgyml"] = BymlWriter(false).Write(
        Dict({{"CurbModelResName", Str("TestCurb")}, {"GridUVScale", F32(4)}}));
    table("RoomStyleParam", {Dict({{"__RowId", Str(Row("Data/RoomStyleParam", "Testroom01"))},
                                   {"Category", Str("RoomStyleSimple")}})});
    table("RoomStyleVariationGroup",
          {Dict({{"__RowId", Str(Row("Data/RoomStyleVariationGroup", "Testroom00"))},
                 {"ComponentsKey", Dict({{"NameRef", Str(Row("Component/Name", "Testroom00"))},
                                         {"PriceRef", Str(Row("Component/Price", "Testroom00"))},
                                         {"RoomStyleVariationGroupDataRef",
                                          Str(Row("Data/RoomStyleVariationGroupData", "Testroom00"))}})}})});
    table("RoomStyleVariationGroupData",
          {Dict({{"__RowId", Str(Row("Data/RoomStyleVariationGroupData", "Testroom00"))},
                 {"Variation", List({Dict({{"Color", U32(1)}, {"RoomStyleHash", U32(Murmur3("Testroom01"))}})})}})});
    table("MiiHistoryParam", {Dict({{"__RowId", Str(Row("MiiHistory", "TestTalk"))},
                                    {"MsgLabelPrefix", Str("TestPrefix")}, {"MiiNum", I32(2)}})});
    files["Mals/EUen.Product.100.sarc.zs"] = Zstd(Sarc({
        {"ReplaceMsg/Food_Name.msbt", Msbt({{"TestBread", u"Pain grillé"}})},
        {"ReplaceMsg/Food_Caption.msbt", Msbt({{"Caption_TestBread", u"Croustillant"}})},
        {"ReplaceMsg/ClothTops_Name.msbt", Msbt({{"ClothTopsTest", u"Haut"}})},
        {"ReplaceMsg/Coordinate_Name.msbt", Msbt({{"Coordinate0007", u"Tenue"}})},
        {"ReplaceMsg/Goods_Name.msbt", Msbt({{"TestRock", u"Caillou"}})},
        {"ReplaceMsg/MapObjectObj_Name.msbt", Msbt({{"ObjTestLabel", u"Banc"}})},
        {"ReplaceMsg/MapObjectObj_Caption.msbt", Msbt({{"Caption_ObjTestLabel", u"Pour s'asseoir"}})},
        {"ReplaceMsg/Ground_Name.msbt", Msbt({{"GroundGrassy", u"Herbe"}})},
        {"ReplaceMsg/RoomStyleVariation_Name.msbt", Msbt({{"Testroom00", u"Chambre"}})},
    }));
    return files;
}

tlc::CatalogReader ReaderOf(const std::map<std::string, Bytes>& files) {
    return [&files](const std::string& path) -> std::optional<tlc::ByteVector> {
        const auto found = files.find(path);
        return found == files.end() ? std::nullopt : std::optional{found->second};
    };
}

void TestSyntheticCatalog() {
    using tlc::Murmur3;
    using tlc::Shelf;
    auto files = FakeGame();
    const auto catalog = tlc::Catalog::Load(ReaderOf(files), "EUru"); // no archive: the region's English
    CHECK(catalog.has_value());
    if (!catalog)
        return;
    CHECK(catalog->Language() == "EUen" && catalog->HasHistory());
    for (std::size_t s = 0; s < tlc::ShelfCount; ++s)
        CHECK(catalog->Has(Shelf(s)));

    const auto* bread = catalog->Find(Shelf::Food, "TestBread");
    CHECK(bread && bread == catalog->AtSaveIndex(Shelf::Food, 3) && bread->kind == Murmur3("Food"));
    CHECK(bread && bread->name == "Pain grillé" && bread->caption == "Croustillant" && !bread->plural);
    CHECK(bread && bread->price == 250 && tlc::IconPath(*bread) == "Icon/Food012.bntx.zs");
    const auto* soup = catalog->Find(Shelf::Food, "TestSoup");
    CHECK(soup && !soup->save_index && !soup->name && !soup->price && !tlc::IconPath(*soup));
    CHECK(!catalog->Find(Shelf::Cloth, "TestBread") && !catalog->Find(Shelf::Food, Murmur3("Nothing")));

    const auto* top = catalog->AtSaveIndex(Shelf::Cloth, 5);
    CHECK(top && top->key == "ClothTopsTest" && top->name == "Haut" && top->price == 900 && !top->caption);
    CHECK(top && top->kind == Murmur3("Tops") && !tlc::IconPath(*top) &&
          tlc::IconPath(*top, 3) == "Icon/ClothTopsTest_03.bntx.zs" && !tlc::IconPath(*top, 100));

    // An outfit is found by SaveIndex, never by the number in its name.
    const auto* outfit = catalog->AtSaveIndex(Shelf::Coordinate, 9);
    CHECK(outfit && outfit == catalog->Find(Shelf::Coordinate, "Coordinate0007") && outfit->name == "Tenue");
    CHECK(!catalog->AtSaveIndex(Shelf::Coordinate, 7) && outfit && !outfit->price);
    CHECK(outfit && outfit->variants == 2u && outfit->pieces.size() == 1 &&
          outfit->pieces[0].cloth == Murmur3("ClothTopsTest") && outfit->pieces[0].type == Murmur3("Tops") &&
          (outfit->pieces[0].colors == std::vector<std::uint8_t>{2, 3}));
    CHECK(outfit && tlc::IconPath(*outfit, 1) == "Icon/Coordinate0007_01.bntx.zs");

    const auto* rock = catalog->Find(Shelf::Goods, "TestRock");
    CHECK(rock && rock->price == 0 && rock->resale == 340 && rock->name == "Caillou" && !rock->caption);
    CHECK(rock && tlc::IconPath(*rock) == "Icon/Treasure_TestRock.bntx.zs" && rock->kind == Murmur3("Other"));

    // A colour variant takes name, price and footprint from the actor it varies.
    const auto* bench = catalog->Find(Shelf::MapObject, "ObjTest");
    const auto* variant = catalog->Find(Shelf::MapObject, "ObjTest_01");
    CHECK(bench && bench->name == "Banc" && bench->caption == "Pour s'asseoir" && bench->price == 1200);
    CHECK(bench && bench->footprint == std::uint16_t(1u << 7) && !bench->parent);
    CHECK(variant && variant->parent == Murmur3("ObjTest") && variant->name == "Banc" && variant->price == 1200 &&
          variant->footprint == bench->footprint && tlc::IconPath(*variant) == "Icon/ObjTest_01.bntx.zs");
    CHECK(!catalog->Find(Shelf::MapObject, "NotOutdoors"));

    // Models, and what an actor brings with it.
    CHECK(bench && bench->model && bench->model->Path() == "Model/TestFile.bfres.zs" &&
          bench->model->fmdl == "TestModel" && variant && variant->model && variant->model->file == "TestFile");
    const auto* house = catalog->Find(Shelf::MapObject, "ObjHouse");
    CHECK(house && !house->model && !tlc::PartsOf(ReaderOf(files), *catalog, *bench));
    const auto parts = house ? tlc::PartsOf(ReaderOf(files), *catalog, *house) : std::nullopt;
    CHECK(parts && parts->parts.size() == 2); // the unknown one is left out
    if (parts && parts->parts.size() == 2) {
        const auto &lamp = parts->parts[0], &door = parts->parts[1];
        CHECK(!lamp.fixed && lamp.hidden && lamp.x == 0); // follows something not read here: no place
        CHECK(door.fixed && !door.hidden && door.actor == Murmur3("ObjTest") && door.x == 1.5f && door.y == 0.5f &&
              door.z == -5 && door.turn == 90);
        std::size_t known = 0;
        for (const auto& row : parts->color_row)
            known += row.has_value();
        CHECK(known == 2 && parts->color_row[5] == std::uint8_t(0) && parts->color_row[15] == std::uint8_t(13));
    }
    const auto style = tlc::LoadMapStyle(ReaderOf(files));
    CHECK(style.cliffs.size() == 2 && style.cliffs[0].variation == 0 && !style.cliffs[0].ratio &&
          style.cliffs[1].variation == 1 && style.cliffs[1].ratio == 30.f);
    CHECK(style.curb_file == "TestCurb" && style.ground_repeat == 4.f && !style.ground_turn);
    CHECK(tlc::LoadMapStyle([](const std::string&) { return std::optional<tlc::ByteVector>{}; }).cliffs.empty());

    const auto* grass = catalog->Find(Shelf::MapFloor, "Grassy");
    CHECK(grass && grass->name == "Herbe" && !grass->caption && grass->road == false && grass->lowland == false);
    CHECK(grass && tlc::IconPath(*grass) == "Icon/Floor_Grassy.bntx.zs" && !grass->footprint);
    CHECK(grass && grass->priority == 10000 && grass->albedo == "GroundTexture_Grassy_Alb" && grass->edge == "Edge00");
    // No texture, and masks that do not share a prefix: none taken.
    const auto* water = catalog->Find(Shelf::MapFloor, "Water");
    CHECK(water && water->lowland == true && water->priority == 0 && water->albedo.empty() && water->edge.empty());

    const auto* room = catalog->Find(Shelf::RoomStyle, "Testroom01");
    CHECK(room && room->name == "Chambre" && room->price == 5000 && room->kind == Murmur3("RoomStyleSimple"));
    CHECK(room && tlc::IconPath(*room) == "Icon/Room_Style_Testroom01.bntx.zs");

    const auto* talk = catalog->FindHistory(Murmur3("TestTalk"));
    CHECK(talk && talk->message_prefix == "TestPrefix" && talk->residents == 2 && !catalog->FindHistory(1));

    // No texts at all: items stay, names are unknown, not empty.
    const auto mute = tlc::Catalog::Load(ReaderOf(files), "JPja");
    CHECK(mute && mute->Language().empty() && mute->Find(Shelf::Food, "TestBread") &&
          !mute->Find(Shelf::Food, "TestBread")->name);

    // A missing table is not an empty shelf.
    files.erase("RSDB/Cloth.Product.100.rstbl.byml.zs");
    const auto partial = tlc::Catalog::Load(ReaderOf(files), "EUen");
    CHECK(partial && !partial->Has(Shelf::Cloth) && partial->Has(Shelf::Food) && partial->Language() == "EUen");
    CHECK(!tlc::Catalog::Load([](const std::string&) { return std::optional<tlc::ByteVector>{}; }, "EUen"));

    // Damaged tables: whatever is read, nothing is read out of bounds.
    std::uint32_t rng = 11;
    const auto good = FakeGame();
    for (int i = 0; i < 300; ++i) {
        auto bad = good;
        for (auto& [path, bytes] : bad) {
            if (path.rfind("Parameter/", 0) == 0) {
                rng = rng * 1664525 + 1013904223;
                bytes[(rng >> 8) % bytes.size()] = std::uint8_t(rng >> 24);
            }
            if (path.rfind("RSDB/", 0) != 0 && path.rfind("Pack/", 0) != 0)
                continue;
            auto plain = *tlc::ZstdDecode(bytes, 1 << 20);
            for (int k = 0; k < 3; ++k) {
                rng = rng * 1664525 + 1013904223;
                plain[(rng >> 8) % plain.size()] = std::uint8_t(rng >> 24);
            }
            bytes = Zstd(plain);
        }
        if (const auto loaded = tlc::Catalog::Load(ReaderOf(bad), "EUen"))
            for (const auto& item : loaded->Items())
                (void)tlc::PartsOf(ReaderOf(bad), *loaded, item);
        (void)tlc::LoadMapStyle(ReaderOf(bad));
    }
}

// ---- Catalogue on the player's own game ----------------------------------------------------------

tlc::CatalogReader FolderReader(const std::filesystem::path& romfs) {
    return [romfs](const std::string& path) -> std::optional<tlc::ByteVector> {
        const auto name = path.rfind("base:", 0) == 0 ? path.substr(5) : path;
        std::error_code error;
        if (!std::filesystem::is_regular_file(romfs / name, error))
            return std::nullopt;
        return Slurp(romfs / name);
    };
}

void TestRealCatalog(const char* save_dir, const char* romfs_dir) {
    using tlc::Murmur3;
    using tlc::Shelf;
    const std::filesystem::path romfs{romfs_dir};
    const auto read = FolderReader(romfs);
    std::optional<tlc::SaveContainer> player, map;
    if (save_dir) {
        player = tlc::SaveContainer::Parse(Slurp(std::filesystem::path(save_dir) / "Player.sav"));
        map = tlc::SaveContainer::Parse(Slurp(std::filesystem::path(save_dir) / "Map.sav"));
        CHECK(player && map);
    }
    const std::string language =
        player ? tlc::DecodeIsland(&*player, nullptr, nullptr).language : std::string("EUfr");
    const auto start = std::chrono::steady_clock::now();
    const auto catalog = tlc::Catalog::Load(read, language);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start);
    CHECK(catalog && catalog->Language() == language);
    if (!catalog)
        return;
    const auto icon_exists = [&](const tlc::CatalogItem& item, std::optional<std::uint8_t> color) {
        const auto path = tlc::IconPath(item, color);
        std::error_code error;
        return path && std::filesystem::is_regular_file(romfs / *path, error);
    };
    struct Count {
        int items = 0, indexed = 0, named = 0, captioned = 0, priced = 0, icons = 0, footprints = 0, models = 0;
    };
    std::array<Count, tlc::ShelfCount> counts{};
    int outfit_pieces = 0, pieces_found = 0, renumbered = 0;
    for (const auto& item : catalog->Items()) {
        auto& c = counts[std::size_t(item.shelf)];
        ++c.items;
        c.indexed += item.save_index.has_value();
        c.named += item.name.has_value();
        c.captioned += item.caption.has_value();
        c.priced += item.price.has_value();
        c.footprints += item.footprint.has_value();
        c.models += item.model.has_value();
        c.icons += icon_exists(item, item.by_color ? std::optional<std::uint8_t>(0) : std::nullopt);
        for (const auto& piece : item.pieces) {
            ++outfit_pieces;
            pieces_found += catalog->Find(Shelf::Cloth, piece.cloth) != nullptr;
        }
        if (item.shelf == Shelf::Coordinate && item.save_index) {
            char name[32];
            std::snprintf(name, sizeof name, "Coordinate%04u", unsigned(*item.save_index));
            renumbered += item.key != name;
        }
    }
    const auto& food = counts[std::size_t(Shelf::Food)];
    const auto& cloth = counts[std::size_t(Shelf::Cloth)];
    const auto& outfit = counts[std::size_t(Shelf::Coordinate)];
    const auto& goods = counts[std::size_t(Shelf::Goods)];
    const auto& objects = counts[std::size_t(Shelf::MapObject)];
    const auto& floors = counts[std::size_t(Shelf::MapFloor)];
    const auto& rooms = counts[std::size_t(Shelf::RoomStyle)];
    std::printf("catalogue (%s, %lld ms): food %d/%d named, cloth %d/%d, outfits %d/%d, treasures %d/%d, "
                "objects %d/%d, floors %d/%d, room styles %d/%d, history %zu\n",
                catalog->Language().c_str(), static_cast<long long>(ms.count()), food.named, food.items,
                cloth.named, cloth.items, outfit.named, outfit.items, goods.named, goods.items, objects.named,
                objects.items, floors.named, floors.items, rooms.named, rooms.items, catalog->History().size());
    // Counts measured on the base RomFS (1.0.0); a later version of the game may change them.
    CHECK(food.items == 465 && food.indexed == 465 && food.icons == 465 && food.priced == 465);
    CHECK(cloth.items == 1087 && cloth.indexed == 1069 && cloth.priced == 1087 && cloth.icons == 1087);
    CHECK(outfit.items == 347 && outfit.indexed == 347 && outfit.icons == 347 && outfit.priced == 0);
    CHECK(renumbered == 24 && outfit_pieces == 1338 && pieces_found == 1338);
    CHECK(goods.items == 263 && goods.icons == 263);
    CHECK(objects.items == 508 && objects.icons == 391 && objects.footprints == 370 && objects.priced == 383);
    CHECK(objects.models == 420 + 26 + 26); // and the blocks and fronts of the player's own (MapObject_Ugc_*)
    CHECK(floors.items == 39 && floors.icons == 36);
    CHECK(rooms.items == 273 && rooms.icons == 273 && rooms.priced == 272);
    CHECK(catalog->History().size() == 78);
    if (language == "EUfr") { // texts counted in this language only
        CHECK(food.named == 465 && food.captioned == 465 && cloth.named == 1069 && outfit.named == 347);
        CHECK(goods.named == 263 && goods.captioned == 263 && objects.named == 384 && objects.captioned == 382);
        CHECK(floors.named == 36 && rooms.named == 272 && rooms.captioned == 272);
    }
    if (!player || !map)
        return;

    // What the real save names, found in the catalogue.
    const auto lock = Murmur3("Lock");
    const auto resolve_slots = [&](const char* field, Shelf shelf, std::uint32_t per_item, int& n_used, int& n_found) {
        n_used = n_found = 0;
        if (const auto states = player->Words(field)) {
            for (std::size_t i = 0; i < states->size(); ++i) {
                if ((*states)[i] == lock)
                    continue;
                ++n_used;
                n_found += catalog->AtSaveIndex(shelf, std::uint32_t(i / per_item)) != nullptr;
            }
        }
    };
    int used = 0, found = 0;
    resolve_slots("Player.FoodInfo.State", Shelf::Food, 1, used, found);
    CHECK(used == 8 && found == 8);
    resolve_slots("Player.ClothInfo.OwnInfoArray.State", Shelf::Cloth, 16, used, found);
    CHECK(used == 627 && found == 627);
    resolve_slots("Player.CoordinateInfo.OwnInfoArray.State", Shelf::Coordinate, 16, used, found);
    CHECK(used == 165 && found == 165);
    const auto resolve_keys = [&](const std::optional<std::vector<std::uint32_t>>& keys, Shelf shelf, int& n_used,
                                  int& n_found, int* n_icons = nullptr, int* n_footprints = nullptr) {
        n_used = n_found = 0;
        for (const auto key : keys.value_or(std::vector<std::uint32_t>{})) {
            if (key == 0)
                continue;
            ++n_used;
            const auto* item = catalog->Find(shelf, key);
            n_found += item != nullptr;
            if (item && n_icons)
                *n_icons += icon_exists(*item, std::nullopt);
            if (item && n_footprints)
                *n_footprints += item->footprint.has_value();
        }
    };
    int icons = 0, footprints = 0;
    resolve_keys(player->Words("Player.BuildingInfo2.KeyHash"), Shelf::MapObject, used, found, &icons);
    CHECK(used == 385 && found == 385 && icons == 377);
    resolve_keys(player->Words("Player.FloorInfo.KeyHash"), Shelf::MapFloor, used, found);
    CHECK(used == 39 && found == 39);
    resolve_keys(map->Words("MapObject.ActorKey"), Shelf::MapObject, used, found, nullptr, &footprints);
    CHECK(used == 173 && found == 173 && footprints == 171);
    resolve_keys(map->Words("MapGrid.GridX.GridZ.FloorKeyHash"), Shelf::MapFloor, used, found);
    CHECK(used == 9600 && found == 9600);
    int goods_fields = 0, room_fields = 0, history = 0;
    for (const auto& item : catalog->Items()) {
        if (item.shelf == Shelf::Goods)
            goods_fields += player->Int("Player.GoodsInfo2." + item.key + ".OwnNum").has_value();
        if (item.shelf == Shelf::RoomStyle)
            room_fields += player->Int("Player.InteriorRoomStyleInfo." + item.key + ".OwnNum").has_value();
    }
    CHECK(goods_fields == 263 && room_fields == 273);
    for (const auto id : player->Words("MiiHistory.Info.DataStringId").value_or(std::vector<std::uint32_t>{}))
        history += catalog->FindHistory(id) != nullptr;
    CHECK(history == 13); // the other 14 entries are TroubleParam / InvitingDemo numbers
    std::printf("catalogue and save: %d map cells, %d history lines resolved\n", found, history);
}

} // namespace catalog_test

void TestCatalog(const char* save_dir, const char* romfs) {
    catalog_test::TestByml();
    catalog_test::TestSyntheticCatalog();
    if (romfs)
        catalog_test::TestRealCatalog(save_dir, romfs);
}
