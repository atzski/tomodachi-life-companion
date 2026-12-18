// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests. The save used here is SYNTHETIC; a real one can be checked with:
//   tlc_tests <page list from build.py> <folder holding Player.sav, Mii.sav, Map.sav> [terrain.ppm [romfs outdir [frame...]]]
// A frame is a raw copy of the game's picture (1920 x 1080 RGBA) with its list of residents open.
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <thread>

#include "core/mods/modules/dsmod_module_sdk.h"
#include "build_page.h"  // [BUILD]
#include "canvas.h"
#include "context_nav.h"
#include "game_art.h"
#include "inventory.h"
#include "island.h"
#include "language.h" // [LANG]
#include "name_match.h" // [SEEN]
#include "daylight.h" // [LIGHT]
#include "figures.h"
#include "sound_files.h"
#include "walkers.h"
#include "live_data.h" // [LIVE]
#include "live_world.h" // [LIVE]
#include "living_map.h"
#include "signs.h"
#include "loading_icon.h"
#include "sound_player.h" // [SOUND]
#include "bfres.h"
#include "brush_gestures.h" // [BUILD]
#include "island_gestures.h" // [GO]
#include "island_map.h"
#include "ask_again.h"
#include "logo_page.h"   // [LOGO]
#include "map_scene.h"
#include "mii_list.h" // [GO]
#include "motion.h"
#include "places.h"
#include "doorway.h" // [DOOR]
#include "draw_page.h" // [DESSIN]
#include "mii_page.h"  // [MII]
#include "journal_page.h" // [JOURNAL]
#include "news_page.h" // [NEWS]
#include "page_kit.h"
#include "portraits.h"
#include "raster.h"
#include "resident_seen.h" // [SEEN]
#include "screen_context.h"
#include "shop_page.h"   // [SHOP]
#include "studio_page.h" // [STUDIO]
#include "thoughts.h" // [SEEN]
#include "page_wave.h"
#include "transitions.h"
#include "witness.h" // its choice only: no file here
#include "zstd_decode.h"

namespace {
int failures = 0;
// The limits in real time are those of a normal build. AddressSanitizer makes everything several times slower.
#ifdef __SANITIZE_ADDRESS__
constexpr int Slow = 3;
#else
constexpr int Slow = 1;
#endif
#define CHECK(x)                                                                                   \
    ((x) ? void() : (++failures, void(std::printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #x))))

using Bytes = std::vector<std::uint8_t>;
using tlc::FieldType;

void Put32(Bytes& b, std::uint32_t v) {
    for (int i = 0; i < 4; ++i)
        b.push_back(std::uint8_t(v >> (8 * i)));
}

// Minimal writer for the container, for tests only.
struct Writer {
    struct Entry {
        std::uint32_t type, hash, slot;
        Bytes heap;
    };
    std::vector<Entry> entries;

    void Scalar(FieldType t, const char* n, std::uint32_t v) {
        entries.push_back({std::uint32_t(t), tlc::Murmur3(n), v, {}});
    }
    void Words(FieldType t, const char* n, const std::vector<std::uint32_t>& v) {
        Bytes h;
        Put32(h, std::uint32_t(v.size()));
        for (auto x : v)
            Put32(h, x);
        entries.push_back({std::uint32_t(t), tlc::Murmur3(n), 0, h});
    }
    void Flags(const char* n, const std::vector<bool>& v) {
        Bytes h;
        Put32(h, std::uint32_t(v.size()));
        h.resize(4 + (v.size() + 7) / 8);
        for (std::size_t i = 0; i < v.size(); ++i)
            h[4 + i / 8] |= std::uint8_t(v[i] << (i % 8));
        entries.push_back({std::uint32_t(FieldType::BoolArray), tlc::Murmur3(n), 0, h});
    }
    void Strings(FieldType t, const char* n, const std::vector<std::u16string>& v,
                 std::size_t units, bool array) {
        Bytes h;
        if (array)
            Put32(h, std::uint32_t(v.size()));
        for (const auto& s : v) {
            for (std::size_t i = 0; i < units; ++i) {
                const char16_t c = i < s.size() ? s[i] : u'\0';
                h.push_back(std::uint8_t(c));
                h.push_back(std::uint8_t(c >> 8));
            }
        }
        entries.push_back({std::uint32_t(t), tlc::Murmur3(n), 0, h});
    }
    Bytes Build() const {
        Bytes b;
        const std::uint32_t heap = 0x20 + std::uint32_t(entries.size()) * 16;
        Put32(b, 0x01020304);
        Put32(b, 1);
        Put32(b, heap);
        b.resize(0x20);
        std::uint32_t at = heap;
        for (const auto& e : entries) {
            Put32(b, 0); // type sentinel
            Put32(b, e.type);
            Put32(b, e.hash);
            Put32(b, e.heap.empty() ? e.slot : at);
            at += std::uint32_t(e.heap.size());
        }
        for (const auto& e : entries)
            b.insert(b.end(), e.heap.begin(), e.heap.end());
        return b;
    }
};

std::map<std::string, Bytes> SyntheticSave(std::uint32_t money) {
    Writer p, m, a;
    p.Scalar(FieldType::Enum, "Player.LastRegionLanguageID", tlc::Murmur3("EUfr"));
    p.Scalar(FieldType::Enum, "Player.Currency", tlc::Murmur3("Euro"));
    p.Strings(FieldType::WString32, "Player.IslandName", {u"Île Test"}, 32, false);
    p.Scalar(FieldType::UInt, "Player.Money", money);
    m.Strings(FieldType::WString32Array, "Mii.Name.Name", {u"Alpha", u"", u"Bêta"}, 32, true);
    m.Words(FieldType::IntArray, "Mii.MiiMisc.SatisfyInfo.Level", {0, 0, 7});
    m.Words(FieldType::IntArray, "Mii.MiiMisc.SatisfyInfo.Meter", {50}); // too short on purpose
    m.Words(FieldType::IntArray, "Mii.MiiMisc.BirthdayInfo.Day", {19, 0, 31});
    m.Words(FieldType::IntArray, "Mii.MiiMisc.BirthdayInfo.Month", {3, 0, 13}); // 13: invalid
    m.Words(FieldType::EnumArray, "Mii.Feeling.Type", {tlc::Murmur3("Good"), 0, 12345});
    m.Words(FieldType::UIntArray, "Mii.Trouble.Info.Id", {0, 0, 99});
    m.Words(FieldType::IntArray, "Mii.Location.HouseMapId", {2, std::uint32_t(-1), 9});
    const auto none = std::uint32_t(-1);
    const auto other = tlc::Murmur3("Other");
    m.Words(FieldType::IntArray, "Mii.CharacterParam.Gaiety", {2, 1, 7});
    m.Words(FieldType::IntArray, "Mii.CharacterParam.Activeness", {2, 1, 6});
    m.Words(FieldType::IntArray, "Mii.CharacterParam.Audaciousness", {4, 1, 9}); // 9: invalid
    m.Words(FieldType::IntArray, "Mii.CharacterParam.Sociability", {2, 1, 6});
    m.Words(FieldType::EnumArray, "Mii.Name.PronounType", {tlc::Murmur3("She"), 0, tlc::Murmur3("He")});
    m.Words(FieldType::IntArray, "Relation.Info.DirectionalInfo.Meter", {100, 100, 60, 180, 100, 100});
    m.Words(FieldType::IntArray, "Relation.Info.RelationId.Id_a", {0, 0, none});
    m.Words(FieldType::IntArray, "Relation.Info.RelationId.Id_b", {1, 2, none});
    m.Words(FieldType::EnumArray, "Relation.Info.DirectionalInfo.BaseRelationType",
            {other, other, tlc::Murmur3("Friend"), tlc::Murmur3("Know"), other, other});
    m.Words(FieldType::EnumArray, "Relation.Info.DirectionalInfo.BloodType",
            {other, other, tlc::Murmur3("Parent"), tlc::Murmur3("Child"), other, other});
    m.Flags("Relation.Info.IsFight", {false, true, false});
    std::vector<std::uint32_t> floor(tlc::MapWidth * tlc::MapHeight, tlc::Murmur3("Water"));
    floor[3 * tlc::MapHeight + 5] = tlc::Murmur3("Grass");
    a.Words(FieldType::UIntArray, "MapGrid.GridX.GridZ.FloorKeyHash", floor);
    a.Words(FieldType::UIntArray, "MapObject.ActorKey", {0, 42, 43});
    a.Words(FieldType::IntArray, "MapObject.Location.GridPosX", {0, 10, std::uint32_t(-1)});
    a.Words(FieldType::IntArray, "MapObject.Location.GridPosY", {0, 20, 5});
    a.Words(FieldType::IntArray, "MapObject.MapLink.LinkedMapId", {2, 2, none});
    return {{"Player.sav", p.Build()}, {"Mii.sav", m.Build()}, {"Map.sav", a.Build()}};
}

std::uint8_t Red(const tlc::Picture& p, std::uint32_t x, std::uint32_t y) {
    return p.rgba[(std::size_t(y) * p.width + x) * 4];
}

void TestHash() {
    CHECK(tlc::Murmur3("") == 0);
    CHECK(tlc::Murmur3("Player.Money") == 0x365fab1f);
    CHECK(tlc::Murmur3("Player.Name") == 0xc7fb279b);
    CHECK(tlc::Murmur3("Water") == 0xd21b65b6);
    CHECK(tlc::Murmur3("Grass") == 0xff4ae68a);
}

void TestDecode() {
    auto files = SyntheticSave(0);
    const auto p = tlc::SaveContainer::Parse(files["Player.sav"]);
    const auto m = tlc::SaveContainer::Parse(files["Mii.sav"]);
    const auto a = tlc::SaveContainer::Parse(files["Map.sav"]);
    CHECK(p && m && a);
    if (!p || !m || !a)
        return;
    CHECK(!p->Int("Player.Money")); // a wrong type is refused, not converted
    CHECK(!p->UInt("Player.Nothing"));
    const auto island = tlc::DecodeIsland(&*p, &*m, &*a);
    CHECK(island.name == "\xc3\x8e" "le Test" && island.language == "EUfr" && island.in_euros);
    CHECK(island.money_raw == 0u); // a real zero stays a zero
    CHECK(island.residents && island.residents->size() == 2);
    if (island.residents && island.residents->size() == 2) {
        const auto& r = *island.residents;
        CHECK(r[0].slot == 0 && r[0].satisfaction_level == 0 && r[0].satisfaction_meter == 50);
        CHECK(r[1].slot == 2 && r[1].name == "B\xc3\xaa" "ta" && r[1].satisfaction_level == 7);
        CHECK(!r[1].satisfaction_meter); // missing, not 0
        CHECK(r[0].birthday && r[0].birthday->day == 19 && r[0].birthday->month == 3);
        CHECK(!r[1].birthday && !r[1].feeling && r[0].feeling == tlc::Feeling::Good);
        CHECK(r[0].trouble == 0u && r[1].trouble == 99u);
        CHECK(r[0].house && r[0].house->x == 10 && r[0].house->y == 20 && !r[1].house);
        // One pair seen from both sides; the pair with an empty slot is dropped.
        CHECK(r[0].bonds && r[0].bonds->size() == 1 && r[1].bonds && r[1].bonds->size() == 1);
        const auto &mine = r[0].bonds->at(0), &theirs = r[1].bonds->at(0);
        CHECK(mine.slot == 2 && mine.kin == tlc::Relation::Parent && mine.social == tlc::Relation::Friend);
        CHECK(theirs.slot == 0 && theirs.kin == tlc::Relation::Child && theirs.social == tlc::Relation::Know);
        CHECK(mine.fighting == true && theirs.fighting == true);
        CHECK(mine.meter == 60 && theirs.meter == 180);
        CHECK(r[0].personality == 8 && r[0].feminine && !r[1].personality && !r[1].feminine);
    }
    CHECK(island.objects.size() == 2);
    const auto pic = tlc::RenderTerrainDebug(island, 8);
    CHECK(pic && pic->width == 960 && pic->height == 640);
    if (pic) {
        CHECK(Red(*pic, 0, 0) == 0x4f);         // water
        CHECK(Red(*pic, 3 * 8, 5 * 8) == 0x7c); // grass at x=3, y=5: the grid is column-major
        CHECK(Red(*pic, 10 * 8 + 4, 20 * 8 + 4) == 0x2b);
    }
    const auto none = tlc::DecodeIsland(nullptr, nullptr, nullptr);
    CHECK(!none.name && !none.in_euros && !none.money_raw && !none.residents && !none.floor);
    CHECK(!tlc::RenderTerrainDebug(none, 8));
}

// Truncated and corrupted files must be survived (build.py runs this under AddressSanitizer).
void TestHostile() {
    for (const auto& [name, good] : SyntheticSave(1)) {
        for (std::size_t n = 0; n < good.size(); n += n < 600 ? 1 : 997) {
            const auto s = tlc::SaveContainer::Parse(Bytes(good.begin(), good.begin() + std::ptrdiff_t(n)));
            if (s)
                tlc::DecodeIsland(&*s, &*s, &*s);
        }
        std::uint32_t rng = 12345;
        for (int i = 0; i < 2000; ++i) {
            auto bad = good;
            for (int k = 0; k < 4; ++k) {
                rng = rng * 1664525 + 1013904223;
                bad[(rng >> 8) % std::min<std::size_t>(bad.size(), 400)] = std::uint8_t(rng >> 24);
            }
            const auto s = tlc::SaveContainer::Parse(std::move(bad));
            if (s)
                tlc::DecodeIsland(&*s, &*s, &*s);
        }
    }
}

// Text of ours, packed by Python's zstd (level 12): Huffman literals, FSE tables, repeats.
const Bytes Packed{
    0x28,0xb5,0x2f,0xfd,0x60,0xf7,0x11,0x6d,0x1e,0x00,0xc2,0x4a,0x19,0x15,0x90,0xa5,0x49,0x07,0x40,0x7e,
    0x5c,0xe3,0x56,0x6e,0x3a,0x38,0xdc,0x6f,0x8f,0xdd,0xdd,0x15,0xba,0x3b,0x86,0x93,0x6f,0x16,0x27,0xbe,
    0x49,0x4d,0x6a,0xfe,0x57,0xd9,0xce,0x89,0xfd,0xea,0x10,0x5b,0xbe,0x1c,0xf2,0x58,0x1d,0x62,0x89,0xbb,
    0xc5,0x16,0xa9,0x95,0xcb,0x5a,0x87,0x3e,0x68,0xc6,0x10,0x0e,0x63,0x8a,0x8b,0x19,0x5c,0xce,0x60,0x20,
    0x16,0xa0,0x89,0x63,0xd8,0x10,0x24,0x1d,0x5b,0x1b,0xe2,0x1e,0x71,0xa0,0x0b,0x01,0x85,0x0e,0xad,0xdc,
    0x71,0x88,0x63,0x6b,0xc4,0xaa,0x00,0x80,0x09,0x1e,0x23,0xb0,0x57,0x6e,0x81,0xb9,0xa8,0x31,0xd7,0x24,
    0x49,0x61,0xd9,0x33,0x21,0x08,0xc2,0x40,0x18,0x28,0x31,0xa6,0x07,0x11,0x20,0x0c,0x8c,0x28,0x4b,0x30,
    0x21,0x32,0x89,0x41,0x41,0xb2,0x8c,0x01,0xb4,0x65,0x84,0x69,0x7f,0x84,0x03,0xb4,0x84,0x05,0x24,0x6d,
    0xb0,0xc6,0x58,0x12,0x45,0x1d,0x24,0x30,0x3f,0x36,0xab,0x68,0x07,0x8f,0xf8,0xdd,0xa7,0x22,0x1a,0xb2,
    0x86,0xd3,0xb9,0x3c,0x1a,0x70,0x1d,0xe1,0x11,0xde,0xd4,0xa8,0x6b,0x3c,0x4e,0xa5,0x93,0x21,0x31,0xee,
    0x87,0x02,0x19,0x4b,0xdd,0x46,0x03,0x86,0x00,0x56,0x85,0xcd,0x3b,0xdf,0xfc,0x4f,0xd1,0xd1,0x42,0x74,
    0x7f,0x13,0x8b,0x82,0x5e,0x0c,0xea,0xe4,0xbc,0xc6,0x89,0x3e,0x4a,0xc4,0x18,0xa2,0x4d,0x82,0xfe,0x86,
    0x33,0x05,0x2b,0x51,0xbd,0x37,0xc3,0xf8,0x71,0x9b,0x79,0x5e,0x65,0x94,0xee,0x2d,0xce,0x91,0xd0,0x07,
    0xe6,0xc8,0xea,0xd1,0x0b,0xe1,0x61,0x00,0x4b,0xa5,0x1a,0x27,0xd2,0x87,0xa2,0x8a,0x66,0x03,0xab,0x4b,
    0xdd,0x3a,0x1d,0x2e,0x75,0x12,0xb1,0x06,0xcb,0x00,0x52,0x6a,0xcf,0x77,0x0f,0xd1,0xe5,0x0d,0x2d,0x02,
    0xc1,0x9b,0xbf,0x6c,0x31,0xa5,0xf1,0xfc,0xb9,0x56,0xf9,0x4a,0x39,0x15,0x42,0x41,0xda,0x68,0x19,0x85,
    0x33,0xe4,0x96,0x03,0x4c,0xdd,0x51,0x80,0xba,0xb5,0x87,0x55,0x5a,0x19,0xa4,0x5d,0x9a,0x75,0x8c,0x10,
    0x19,0xce,0xe7,0xdb,0xfe,0xa6,0x86,0x7c,0x1c,0x0a,0xa6,0x90,0x6c,0x4c,0x94,0xe2,0xe0,0x67,0x18,0xc8,
    0x21,0x51,0x54,0x34,0x33,0xcc,0x84,0xb3,0x9c,0x31,0x34,0x01,0xc6,0xc8,0x29,0xa3,0xbe,0x1c,0xc1,0x81,
    0x5f,0xb5,0x6c,0x14,0x0f,0x21,0x0c,0xf5,0x01,0xee,0x6c,0x68,0xa6,0x06,0xa5,0x53,0xe6,0x1d,0xe9,0x6f,
    0xf5,0xb8,0xd4,0x10,0xcc,0xe5,0xb6,0xcc,0xd6,0x8f,0xd1,0x4b,0xd1,0x8f,0x46,0x47,0x1d,0x9d,0xb5,0x29,
    0xfc,0x7e,0x59,0x87,0x96,0xbc,0x66,0x0d,0x22,0x87,0xdf,0xcc,0x67,0x15,0x1d,0x81,0x1f,0xd3,0x3a,0x42,
    0x3d,0xdd,0xc6,0xc7,0x3d,0x17,0x02,0x4a,0xbf,0x4a,0x5e,0x95,0x76,0xf4,0xee,0xd2,0x67,0x50,0x0f,0x18,
    0x4f,0xf2,0x3f,0x13,0x9b,0xad,0x6a,0x5b,0x54,0xe7,0x81,0x1c,0x28,0x3f,0x47,0x2d,0x62,0xad,0x5b,0xc6,
    0x64,0x57,0xa5,0x98,0xd5,0x24,0xa0,0x6c,0xb0,0xd5,0xd3,0xa1,0xf8,0xb6,0x55,0x83,0x59,0x50,0x20,0xc8,
    0x75,0x2f,0x66,0x83,0x90,0x00,0x05,0x11,0x4d,0x35,0xd3,0x32,0x76,0xbe,0x32,0xb2,0xa1,0xae,0xf3,0xd7,
    0x3e,0xcb,0xce,0x48,0x24,0xc1,0x9d,0x1f,0x9d,0xc7,0x52,0x9f,0x78,0x1a,0x51,0x54,0x12,0x9f,0x93,0x35,
    0x2a,0x07,0xba,0xda,0xbb,0x71,0xfc,0x16,0xb8,0x24,0x1a,0xda,0xfe,0xcf,0x7d,0x4e,0xa7,0x86,0x7b,0x62,
    0x56,0x95,0xe0,0x47,0x7e,0x53,0x96,0x47,0x72,0xad,0x76,0x43,0x7d,0xf5,0x3b,0x59,0x92,0xda,0xf8,0xec,
    0xb9,0x70,0xe0,0x40,0x66,0xd1,0xe1,0x51,0x41,0xf2,0x50,0xec,0x92,0xe2,0x18,0x08,0x15,0xef,0x05,0xfc,
    0x6c,0x45,0xe2,0xd3,0x27,0x18,0xa6,0x92,0xc3,0xf7,0xb4,0xc5,0x9f,0x34,0x95,0x02,0x8f,0x8c,0x66,0xf0,
    0xf2,0x22,0x0e,0xcb,0xca,0x5d,0x4b,0xa7,0x82,0x9c,0xec,0x0c,0xfb,0xcc,0xb0,0x90,0xd4,0x64,0xe0,0xe0,
    0x5e,0xb9,0xa6,0x55,0xd1,0xdb,0xdc,0x54,0x60,0x3b,0x84,0x1c,0x65,0x93,0x47,0x46,0xba,0x1a,0xfc,0xe9,
    0x82,0xe3,0x01,0xc4,0xea,0x60,0x7d,0x1b,0x6d,0xfa,0x09,0x17,0x45,0x85,0x5f,0x84,0xc2,0x16,0x9a,0x9e,
    0xab,0x45,0xaf,0xb6,0x18,0x03,0x90,0x5a,0xb9,0x0c,0xce,0xd9,0x28,0x63,0xd0,0x7a,0x79,0xfb,0x69,0x50,
    0xd5,0xdb,0xd9,0xa2,0x63,0xa1,0xaa,0x52,0x3d,0x43,0x16,0x4e,0xd5,0x9e,0xb3,0x5b,0xc4,0xde,0xe0,0x2a,
    0x77,0x62,0x19,0x6e,0xb9,0x03,0x41,0x89,0x9a,0xc2,0x30,0xdb,0x3d,0x2b,0x9c,0x14,0xba,0xdc,0x63,0xc1,
    0x8c,0x03,0x2b,0x22,0xbf,0x2e,0x04,0x8f,0xb0,0xb5,0x13,0x1f,0xd7,0xef,0xbe,0xad,0x1e,0xf7,0x27,0x5a,
    0x17,0x82,0x66,0x89,0xe8,0x8c,0x0e,0x09,0x98,0x88,0x15,0xa3,0x11,0x60,0x8f,0x29,0x47,0x81,0x1f,0x28,
    0x08,0xa8,0xb0,0x86,0x53,0x61,0x1c,0x38,0x8a,0x4f,0x07,0x09,0xe9,0x4c,0xe7,0x93,0xc1,0x53,0xd2,0xbd,
    0x36,0xed,0x91,0x31,0xc4,0x55,0xc3,0x11,0x1c,0x5a,0xc2,0x47,0x1d,0x30,0x8a,0xfc,0xca,0x3c,0xd8,0x02,
    0x98,0xac,0xde,0x47,0x01,0xbb,0xfe,0xc1,0xa1,0x0f,0xec,0xcc,0x04,0x91,0x9f,0xe9,0xd5,0x81,0x8c,0xf6,
    0x56,0x7a,0x4a,0x70,0x75,0xbc,0x09,0x31,0xd6,0x23,0x6b,0x52,0x62,0x95,0x2a,0x80,0x28,0x54,0x02,0x23,
    0x61,0x21,0xb5,0x1c,0x0f,0x43,0xa6,0x14,0xb8,0xca,0x1d,0x45,0xe6,0x1c,0x5d,0x3e,0xfd,0x9a,0x07,0x86,
    0x1d,0x0c,0xe5,0xa3,0xe0,0x22,0x2f,0x09,0x56,0x98,0xc0,0xc1,0x20,0xa4,0xf3,0x20,0x85,0x65,0x47,0x3d,
    0x85,0x37,0x9c,0xe9,0x82,0xb6,0xe8,0x96,0xdd,0x4d,0x68,0x2b,0x48,0xf8,0x19,0xc2,0x5d,0xe5,0xf6,0x65,
    0xe7,0x44,0x51,0xed,0x2c,0x04,0x88,0xe0,0xdd,0xe4,0xad,0xcc,0x82,0x75,0x00,0xf8,0x5c,0x77,0x28,0xe3,
    0x79,0x7e,0xd1,0x48,0x82,0x73,0x78,0x83,0x43,0xf1,0x06,0xfb,0xe4,0x31,0x0c,0xf7,0x8f,0x4f,0xe1,0x7b,
    0x32,0x91,0xea,0x48,0xf9,0xa2,0x9e,0xc3,0x60,0xd6,0xd7,0x60,0x6f,0x95,0x18,0x10,0xd3,0xa1,0xc4,0x5f,
    0x91,0xaf,0x2a};

std::uint64_t Fnv(const Bytes& b) {
    std::uint64_t h = 0xcbf29ce484222325ull;
    for (const auto v : b)
        h = (h ^ v) * 0x100000001b3ull;
    return h;
}

// A list like the game's, with drawings of ours: the light shape, a "face" and a "name".
struct FakeList {
    Bytes frame = Bytes(tlc::FrameBytes, 255);
    FakeList() { Rect(0, 0, tlc::FrameWidth, tlc::FrameHeight, 255, 193, 0); }
    void Rect(int x, int y, int w, int h, int r, int g, int b) {
        for (int j = std::max(y, 0); j < std::min(y + h, tlc::FrameHeight); ++j)
            for (int i = std::max(x, 0); i < std::min(x + w, tlc::FrameWidth); ++i) {
                auto* p = &frame[(std::size_t(j) * tlc::FrameWidth + std::size_t(i)) * 4];
                p[0] = std::uint8_t(r), p[1] = std::uint8_t(g), p[2] = std::uint8_t(b);
            }
    }
    void Resident(int column, int y, int look, bool selected = false) {
        const int cx = 230 + 292 * column;
        const double a = selected ? 119 : 114, b = selected ? 130 : 123;
        for (int j = -140; j <= 140; ++j)
            for (int i = -140; i <= 140; ++i)
                if (i * i / (a * a) + (j - 1) * (j - 1) / (b * b) <= 1)
                    Rect(cx + i, y + j, 1, 1, 255, 208, 90);
        Rect(cx - 50, y - 40, 100, 120, 40 * look, 90, 60);
        Rect(cx - 10 * look, y + 138, 20 * look, 20, 0, 34, 64);
    }
};

void TestPortraits() {
    Bytes other(tlc::FrameBytes, 90);
    CHECK(!tlc::MayBeResidentList(other.data()) && tlc::FindPortraits(other.data()).empty());
    FakeList empty;
    CHECK(tlc::MayBeResidentList(empty.frame.data()) && tlc::FindPortraits(empty.frame.data()).empty());

    FakeList list;
    for (int i = 0; i < 8; ++i)
        list.Resident(i % 6, i < 6 ? 301 : 661, i % 6 + 1, i == 2);
    const auto tiles = tlc::FindPortraits(list.frame.data());
    CHECK(tiles.size() == 7); // not the selected one
    std::size_t second_row = 0;
    for (const auto& t : tiles) {
        CHECK(t.x != 230 + 2 * 292 && (t.y == 301 || t.y == 661));
        second_row += t.y == 661;
        const auto& p = t.portrait.rgba;
        CHECK(t.portrait.width == 237 && p.size() == 237u * 237 * 4);
        CHECK(p[0] == 255 && p[1] == 208 && p[2] == 90); // one colour behind the face
        CHECK(p[(118 * 237 + 118) * 4] == 40 * ((t.x - 230) / 292 + 1));
        CHECK(std::ranges::count(t.name.r, 255) == 20 * ((t.x - 230) / 292 + 1) * 20);
    }
    CHECK(second_row == 2);
    if (!tiles.empty()) { // a new mouth: a few pixels
        auto mouth = tiles[0].portrait;
        for (std::size_t i = 0; i < 11; ++i)
            mouth.rgba[(150 * 237 + 100 + i) * 4] ^= 0x80;
        CHECK(!tlc::SamePortrait(tiles[0].portrait, mouth));
        mouth.rgba[(150 * 237 + 100) * 4] ^= 0x80;
        CHECK(tlc::SamePortrait(tiles[0].portrait, mouth));
    }
    if (tiles.size() == 7) { // column 0 twice, then column 1
        CHECK(tlc::SamePortrait(tiles[0].portrait, tiles[1].portrait));
        CHECK(!tlc::SamePortrait(tiles[0].portrait, tiles[2].portrait));
    }

    FakeList scrolled; // one row leaves by the top
    scrolled.Resident(0, 100, 1);
    scrolled.Resident(0, 460, 2);
    const auto seen = tlc::FindPortraits(scrolled.frame.data());
    CHECK(seen.size() == 1 && seen[0].y == 460);
    scrolled.Rect(100, 560, 400, 200, 255, 255, 255); // a box of the game over the list
    CHECK(tlc::FindPortraits(scrolled.frame.data()).empty());

    const auto folder = std::filesystem::temp_directory_path() / "tlc_test_portraits";
    std::filesystem::remove_all(folder);
    if (tiles.empty())
        return;
    const auto& face = tiles[0].portrait;
    CHECK(!tlc::LoadPortrait(folder, 7) && !tlc::SavePortrait({}, 7, face));
    CHECK(tlc::SavePortrait(folder, 7, face) && tlc::SavePortrait(folder, 7, face));
    const auto back = tlc::LoadPortrait(folder, 7);
    CHECK(back && back->rgba == face.rgba && !tlc::LoadPortrait(folder, 8));
    const auto file = std::filesystem::directory_iterator{folder}->path();
    CHECK(std::distance(std::filesystem::directory_iterator{folder}, {}) == 1);
    {
        std::fstream f{file, std::ios::binary | std::ios::in | std::ios::out};
        f.seekp(5000);
        f.put('!');
    }
    CHECK(!tlc::LoadPortrait(folder, 7)); // damaged
    std::filesystem::resize_file(file, 100);
    CHECK(!tlc::LoadPortrait(folder, 7)); // cut short
    std::filesystem::remove_all(folder);
}

void TestGameFormats() {
    const auto plain = tlc::ZstdDecode(Packed, 1 << 20);
    CHECK(plain && plain->size() == 4855u && Fnv(*plain) == 0x64b9158506f29f0cull);
    CHECK(!tlc::ZstdDecode(Packed, 4854));
    CHECK(!tlc::ZstdDecode({}, 100));
    std::uint32_t rng = 99;
    for (int i = 0; i < 20000; ++i) {
        auto bad = Packed;
        for (int k = 0; k <= i % 3; ++k) {
            rng = rng * 1664525 + 1013904223;
            bad[(rng >> 8) % bad.size()] = std::uint8_t(rng >> 24);
        }
        if (i % 4 == 0)
            bad.resize((rng >> 4) % bad.size());
        tlc::ZstdDecode(bad, 1 << 16);
    }

    // A font file of ours: key, size, then a masked body.
    const std::uint32_t key = 0x12345678;
    Bytes font;
    const auto big = [&](std::uint32_t v) {
        for (int i = 3; i >= 0; --i)
            font.push_back(std::uint8_t(v >> (8 * i)));
    };
    big(key ^ 0x7F9A0218u);
    big(key ^ 8u);
    big(key ^ 0x4F54544Fu); // "OTTO"
    big(key ^ 0x01020304u);
    const auto open = tlc::PlainFont(font);
    CHECK(open && open->size() == 8 && (*open)[0] == 'O' && (*open)[4] == 1 && (*open)[7] == 4);
    font[8] ^= 1;
    CHECK(!tlc::PlainFont(font)); // not a font once unmasked
    font.resize(10);
    CHECK(!tlc::PlainFont(font));

    CHECK(tlc::SarcFile(Packed, "a").empty() && tlc::MsbtTexts(Packed).empty() && !tlc::BntxMask(Packed, "a"));
    const int ranks[][2]{{0, 0}, {10, 0}, {11, 1}, {60, 2}, {100, 3}, {120, 4}, {189, 5}, {200, 6}};
    for (const auto& [meter, rank] : ranks)
        CHECK(tlc::FeelingRank(meter) == rank);
}

// Eden's own ASTC decoder behind the host's checks (test_textures.inc).
std::uint32_t EdenAstc(void* calls, std::uint32_t w, std::uint32_t h, std::uint32_t bw, std::uint32_t bh,
                       const std::uint8_t* in, std::size_t in_size, std::uint8_t* out, std::size_t out_size);

// ---- The real module against a fake host ---------------------------------------------------------

struct FakeHost {
    std::vector<std::chrono::steady_clock::time_point> copies; // of the game's picture: two in any second, not three
    std::mutex mutex;
    std::map<std::string, Bytes> files;
    std::map<std::string, std::int64_t> ints;
    std::map<std::string, std::string> texts;
    std::map<std::string, double> floats;
    std::map<std::string, double> views; // what get_f64 answers ("@view_zoom:terrain"...)
    std::map<std::string, std::int64_t> numbers; // what get_i64 answers
    std::vector<std::string> log;
    EdenDsmodHostApi api{};
    EdenDsmodHostSaveApi save{};

    bool Logged(std::string_view start) {
        std::scoped_lock lock{mutex};
        return std::ranges::any_of(log, [&](const std::string& line) { return line.starts_with(start); });
    }

    std::filesystem::path romfs; // empty: no game files
    bool only_base = false;      // an update whose files cannot be used
    std::atomic<bool> no_models{false}; // the game's models cannot be read, for a while
    std::string page = "ile";    // shown, as "__page" tells; the host starts on the first page

    static FakeHost& Me(void* u) {
        return *static_cast<FakeHost*>(u);
    }
    static std::size_t Read(void* u, const char* path, std::uint64_t off, void* out, std::size_t n) {
        auto& h = Me(u);
        std::scoped_lock lock{h.mutex};
        const auto it = h.files.find(path);
        if (it == h.files.end())
            return 0;
        if (!out)
            return it->second.size();
        if (off >= it->second.size())
            return 0;
        n = std::min<std::size_t>(n, it->second.size() - std::size_t(off));
        std::memcpy(out, it->second.data() + off, n);
        return n;
    }
    FakeHost() {
        api.abi_version = EDEN_DSMOD_MODULE_ABI_VERSION;
        api.struct_size = sizeof api;
        api.abi_hash = EDEN_DSMOD_MODULE_ABI_HASH;
        api.userdata = this;
        api.title_id = 0x010051F0207B2000;
        api.publish_i64 = [](void* u, const char* n, std::int64_t v) { Me(u).ints[n] = v; };
        api.publish_text = [](void* u, const char* n, const char* v) { Me(u).texts[n] = v; };
        api.publish_f64 = [](void* u, const char* n, double v) { Me(u).floats[n] = v; };
        api.get_f64 = [](void* u, const char* n, double fallback) {
            const auto it = Me(u).views.find(n);
            return it == Me(u).views.end() ? fallback : it->second;
        };
        api.get_i64 = [](void* u, const char* n, std::int64_t fallback) {
            const auto it = Me(u).numbers.find(n);
            return it == Me(u).numbers.end() ? fallback : it->second;
        };
        api.log = [](void* u, std::uint32_t, const char* m) { // C: the render of the models logs from its own thread
            std::scoped_lock lock{Me(u).mutex};
            Me(u).log.emplace_back(m);
        };
        api.get_text = [](void* u, const char* n) -> const char* {
            return std::string_view{n} == "__page" ? Me(u).page.c_str() : nullptr;
        };
        save.version = EDEN_DSMOD_SAVE_EXT_VERSION;
        save.struct_size = sizeof save;
        save.abi_hash = EDEN_DSMOD_SAVE_EXT_HASH;
        save.userdata = this;
        save.read_save_file = &Read;
    }
    // The game's picture, copied as the real host does: a ticket now, the pixels a few ticks later.
    EdenDsmodHostTextureApi textures{};
    const Bytes* frame = nullptr;
    std::int32_t refuse = 0;
    int requests = 0, cancelled = 0, wait = 0;
    void UseTextures() {
        textures.version = EDEN_DSMOD_TEXTURE_EXT_VERSION;
        textures.struct_size = sizeof textures;
        textures.abi_hash = EDEN_DSMOD_TEXTURE_EXT_HASH;
        textures.userdata = this;
        textures.request = [](void* u, const EdenDsmodTextureRequest* r, std::int32_t* status) -> std::uint64_t {
            CHECK(r->struct_size == sizeof *r && r->width == 1920 && r->height == 1080 && r->flags == 3 && !r->reserved);
            ++Me(u).requests;
            Me(u).wait = 2;
            *status = Me(u).refuse;
            if (!Me(u).refuse)
                Me(u).copies.push_back(std::chrono::steady_clock::now());
            return Me(u).refuse ? 0 : 5;
        };
        textures.poll = [](void* u, std::uint64_t ticket, void* out, std::size_t n, EdenDsmodTextureInfo* info) {
            CHECK(ticket == 5 && info->struct_size == sizeof *info);
            if (Me(u).wait-- > 0)
                return std::int32_t(EDEN_DSMOD_TEXTURE_PENDING);
            info->size = tlc::FrameBytes;
            if (!Me(u).frame || n < tlc::FrameBytes)
                return std::int32_t(EDEN_DSMOD_TEXTURE_INVALID);
            std::memcpy(out, Me(u).frame->data(), tlc::FrameBytes);
            return std::int32_t(EDEN_DSMOD_TEXTURE_READY);
        };
        textures.cancel = [](void* u, std::uint64_t) { ++Me(u).cancelled; };
    }
    void UseRomfs(std::filesystem::path dir) {
        romfs = std::move(dir);
        api.read_romfs = [](void* u, const char* path, std::uint64_t off, void* out, std::size_t n) -> std::size_t {
            std::string_view name{path};
            const bool base = name.starts_with("base:");
            if (Me(u).only_base && !base)
                return 0;
            if (base)
                name.remove_prefix(5);
            if (Me(u).no_models && name.starts_with("Model/"))
                return 0;
            std::ifstream f{Me(u).romfs / name, std::ios::binary | std::ios::ate};
            const auto size = f ? std::size_t(f.tellg()) : 0;
            if (!out || off >= size)
                return size;
            f.seekg(std::streamoff(off));
            f.read(static_cast<char*>(out), std::streamsize(std::min<std::size_t>(n, size - std::size_t(off))));
            return std::size_t(f.gcount());
        };
    }
    void Put(std::map<std::string, Bytes> f) {
        std::scoped_lock lock{mutex};
        files = std::move(f);
    }
};

struct Received {
    std::uint32_t w = 0, h = 0;
    Bytes px;
};
void Sink(void* r, std::uint32_t w, std::uint32_t h, const std::uint8_t* p, std::size_t n) {
    *static_cast<Received*>(r) = {w, h, Bytes(p, p + n)};
}

// Ticks like the host does (values cleared first) until `done` or the deadline.
template <class F>
bool TickUntil(const EdenDsmodModuleApi& module, void* inst, FakeHost& host, int seconds, F done) {
    const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(seconds);
    while (std::chrono::steady_clock::now() < end) {
        host.ints.clear();
        host.texts.clear();
        host.floats.clear();
        module.sample(inst, &host.api);
        if (done())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(16));
    }
    return false;
}

// The pictures of the pages, written by build.py from the manifest: the host asks only for those
// whose widget is shown on the page it shows, so the tests do the same.
// "page|src|src_bind|need_bind|repeat|repeat_bind".
struct PageImage {
    std::string page, src, src_bind, need_bind, repeat_bind;
    int repeat = 1;
};
std::vector<PageImage> Page;

void ReadPage(const std::filesystem::path& file) {
    std::ifstream f{file};
    for (std::string line; std::getline(f, line);) {
        PageImage image;
        std::string repeat;
        std::istringstream in{line};
        std::getline(in, image.page, '|');
        std::getline(in, image.src, '|');
        std::getline(in, image.src_bind, '|');
        std::getline(in, image.need_bind, '|');
        std::getline(in, repeat, '|');
        std::getline(in, image.repeat_bind, '|');
        image.repeat = std::stoi(repeat);
        Page.push_back(std::move(image));
    }
}

std::filesystem::path TestFolder; // where build.py leaves what the tests read
const std::string FrenchTag = ":" + std::to_string(int(tlc::Lang::EUfr)); // [LANG] the end of some keys
const std::string DefaultTag = ":" + std::to_string(int(tlc::DefaultLang)); // the same without a save

// "map_tap" answers yes only for what is to be felt, a resident's sheet: whether it opened anything, that or
// the card of a thing, is seen on what the next tick publishes.
bool MapOpens(const EdenDsmodModuleApi& api, const EdenDsmodModuleExtensions& ext, void* inst, FakeHost& host, std::int64_t at) {
    const bool resident = ext.on_action(inst, "map_tap", at) != 0;
    host.texts.erase("map.card_next");
    api.sample(inst, &host.api);
    CHECK(!resident || !host.texts.contains("map.card_next"));
    return resident || host.texts.contains("map.card_next");
}

std::vector<std::string> ShownPictures(FakeHost& host) {
    std::vector<std::string> out;
    for (const auto& image : Page) {
        if (image.page != host.page)
            continue;
        const bool negated = image.need_bind.starts_with('!');
        if (!image.need_bind.empty() && (host.ints[image.need_bind.substr(negated)] == 0) != negated)
            continue;
        const auto count = image.repeat_bind.empty()
                               ? image.repeat
                               : std::min<std::int64_t>(image.repeat, host.ints[image.repeat_bind]);
        for (int i = 0; i < count; ++i) {
            auto name = image.src.empty() ? image.src_bind : image.src;
            if (const auto at = name.find("{i}"); at != std::string::npos)
                name.replace(at, 3, std::to_string(i));
            if (const auto at = name.find('@'); at != std::string::npos)
                name = name.substr(0, at) + std::to_string(host.ints[name.substr(at + 1)]);
            if (!image.src.empty())
                out.push_back(name);
            else if (const auto text = host.texts.find(name); text != host.texts.end())
                out.push_back(text->second);
        }
    }
    return out;
}

void TestModule() {
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    const auto* save = eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH);
    CHECK(api && ext && save);
    if (!api || !ext || !save)
        return;
    CHECK(!eden_dsmod_get_module(99, EDEN_DSMOD_MODULE_ABI_HASH));
    CHECK(api->supports_build("B39FEF373FB12154D385012AAB3BC99E00000000000000000000000000000000"));
    CHECK(!api->supports_build("FF773E90972D544E"));

    FakeHost host;
    void* inst = api->create(&host.api, "{}");
    CHECK(inst != nullptr);
    if (!inst)
        return;
    save->configure(inst, &host.save);

    // No save yet: waiting, and no value invented.
    CHECK(!TickUntil(*api, inst, host, 1, [&] { return host.ints["tlc.ready"] == 1; }));
    CHECK(host.ints["tlc.waiting"] == 1 && !host.ints.contains("tlc.generation"));

    host.Put(SyntheticSave(8800));
    CHECK(TickUntil(*api, inst, host, 8, [&] { return host.ints["tlc.ready"] == 1; }));
    const auto heading = host.texts["tlc.heading"];
    CHECK(!heading.empty());
    Received pic;
    // No game files and no ASTC decoder: no map, rather than one in colours of our own.
    CHECK(!host.texts["tlc.map"].empty() && !ext->load_image(inst, &host.api, host.texts["tlc.map"].c_str(), &pic, &Sink));
    CHECK(!ext->load_image(inst, &host.api, "module:tlc:terrain:999", &pic, &Sink));
    CHECK(host.floats.contains("map.zoom") && host.floats["map.zoom"] >= 1); // a house: the map opens on it
    CHECK(!ext->on_action(inst, "map_tap", 0)); // the host has not told the view

    // No game files here: the page says so after a few tries, and nothing is drawn in their place.
    CHECK(!ext->on_action(inst, "resident_open", 2) && !ext->on_action(inst, "resident_open", -1));
    CHECK(!ext->on_action(inst, "unknown", 0));
    CHECK(!ext->on_action(inst, "sheet_switch", 0)); // no sheet open
    // The page of things: eight categories; without the game's files, nothing to show, not zero.
    CHECK(ext->on_action(inst, "items_shelf", 7) && ext->on_action(inst, "items_shelf", 0));
    CHECK(!ext->on_action(inst, "items_shelf", 8) && !ext->on_action(inst, "items_shelf", -1));
    host.page = "objets";
    api->sample(inst, &host.api);
    CHECK(!host.ints.contains("inv.count") && !host.texts.contains("inv.paper"));
    // The page of relations: a row puts its resident in the middle; without the game's files, no picture.
    CHECK(ext->on_action(inst, "rel_focus", 0) && !ext->on_action(inst, "rel_focus", -1));
    CHECK(!ext->on_action(inst, "rel_focus", 99) && !ext->on_action(inst, "rel_pair", 0)); // no card open
    CHECK(!ext->on_action(inst, "rel_tap", 0)); // no graph on screen: a tap means nothing
    host.page = "relations";
    api->sample(inst, &host.api);
    CHECK(!host.texts.contains("rel.graph") && host.ints["rel.has_pair"] == 0);
    host.page = "ile";
    CHECK(ext->on_action(inst, "resident_open", 0));
    // From the island's page, a resident turns the page: the module changes nav.tab (C2: once the
    // content has faded out).
    api->sample(inst, &host.api);
    CHECK(host.ints["nav.tab"] == 0 && !host.ints.contains("nav.residents"));
    CHECK(!ext->on_action(inst, "resident_goto", 99) && ext->on_action(inst, "resident_goto", 0));
    CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == 1; }));
    CHECK(!TickUntil(*api, inst, host, 1, [&] { return host.ints["sel.open"] == 1; }));
    CHECK(host.ints["ui.ready"] == 0 && host.ints["ui.loading"] == 1 && host.ints["tlc.residents"] == 0);
    CHECK(std::ranges::count(ShownPictures(host), host.texts["ui.wave"]) == 1); // or nothing ever opens the game
    CHECK(TickUntil(*api, inst, host, 25, [&] {
        for (const auto& name : ShownPictures(host))
            CHECK(!ext->load_image(inst, &host.api, name.c_str(), &pic, &Sink));
        return host.ints["ui.failed"] == 1;
    }));
    CHECK(host.ints["ui.loading"] == 0);
    CHECK(!ext->load_image(inst, &host.api, host.texts["tlc.heading"].c_str(), &pic, &Sink));
    CHECK(ext->on_action(inst, "resident_close", 0));

    // A half-written file must not replace the good values; a complete new save must.
    auto torn = SyntheticSave(9900);
    torn["Player.sav"].resize(40);
    host.Put(std::move(torn));
    CHECK(!TickUntil(*api, inst, host, 7, [&] { return host.texts["tlc.heading"] != heading; }));
    host.Put(SyntheticSave(9900));
    CHECK(TickUntil(*api, inst, host, 8, [&] { return host.texts["tlc.heading"] != heading; }));
    CHECK(std::ranges::count_if(host.log, [](auto& l) { return l.starts_with("TLC save"); }) == 2); // one line per save generation: how we measure the autosave

    const auto t = std::chrono::steady_clock::now();
    api->destroy(inst);
    CHECK(std::chrono::steady_clock::now() - t < std::chrono::seconds(1));
}

Bytes Slurp(const std::filesystem::path& p) {
    std::ifstream f{p, std::ios::binary};
    return {std::istreambuf_iterator<char>(f), {}};
}

// Prints counts only, never names.
void CheckRealSave(const std::filesystem::path& dir, const char* ppm) {
    const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
    const auto t = std::chrono::steady_clock::now();
    const auto p = tlc::SaveContainer::Parse(files[0]);
    const auto m = tlc::SaveContainer::Parse(files[1]);
    const auto a = tlc::SaveContainer::Parse(files[2]);
    CHECK(p && m && a);
    if (!p || !m || !a)
        return;
    const auto island = tlc::DecodeIsland(&*p, &*m, &*a);
    const auto pic = tlc::RenderTerrainDebug(island, 8);
    const std::chrono::duration<double, std::milli> ms = std::chrono::steady_clock::now() - t;
    CHECK(island.name && island.money_raw && island.residents && pic);
    if (!pic || !island.residents)
        return;
    std::size_t unknown = 0;
    for (std::size_t i = 0; i < pic->rgba.size(); i += 4)
        unknown += pic->rgba[i] == 0xff && pic->rgba[i + 1] == 0 && pic->rgba[i + 2] == 0xff;
    std::printf("real save: %zu+%zu+%zu fields, %zu residents, %zu objects, %zu unknown-floor px, %.1f ms\n",
                p->FieldCount(), m->FieldCount(), a->FieldCount(), island.residents->size(),
                island.objects.size(), unknown, ms.count());
    for (const auto& r : *island.residents) {
        std::printf("  slot %u: birthday %d feeling %d trouble %d house %d,%d bonds", r.slot,
                    r.birthday.has_value(), r.feeling ? int(*r.feeling) : -1, r.trouble.value_or(0) != 0,
                    r.house ? r.house->x : -1, r.house ? r.house->y : -1);
        for (const auto& b : r.bonds.value_or(std::vector<tlc::Bond>{}))
            std::printf(" [%u kin %d social %d]", b.slot, int(b.kin), int(b.social));
        std::puts("");
    }
    if (ppm) {
        std::ofstream f{ppm, std::ios::binary};
        f << "P6 " << pic->width << ' ' << pic->height << " 255\n";
        for (std::size_t i = 0; i < pic->rgba.size(); i += 4)
            f.write(reinterpret_cast<const char*>(&pic->rgba[i]), 3);
    }
}
// The module with a real save and the files of a real game. `out` (outside the repository) gets
// every published value and picture: they show the player's game, never commit them.
void CheckRealGame(const std::filesystem::path& dir, const std::filesystem::path& romfs,
                   const std::filesystem::path& out) {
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
    EdenDsmodHostExtensions base{}; // the host's decode_astc, played by Eden's own decoder
    base.struct_size = sizeof base;
    base.decode_astc = &EdenAstc;
    ext->configure(inst, &base);
    std::map<std::string, Received> pictures;
    const auto load = [&](const std::string& key) {
        if (key.empty() || pictures.contains(key))
            return;
        Received pic;
        CHECK(ext->load_image(inst, &host.api, key.c_str(), &pic, &Sink));
        CHECK(pic.px.size() == std::size_t(pic.w) * pic.h * 4 && pic.w > 0);
        pictures[key] = std::move(pic);
    };
    const auto load_all = [&] {
        for (const auto& name : ShownPictures(host))
            load(name);
    };
    const auto dump = [&](const std::string& name) {
        std::ofstream f{out / (name + ".txt"), std::ios::binary};
        for (const auto& [k, v] : host.ints)
            f << k << '\t' << v << '\n';
        for (const auto& [k, v] : host.texts)
            f << k << "\t\"" << v << '\n';
        for (const auto& [k, v] : host.floats)
            f << k << "\t~" << v << '\n';
    };
    CHECK(TickUntil(*api, inst, host, 8, [&] { return host.ints["tlc.ready"] == 1; }));
    CHECK(TickUntil(*api, inst, host, 10, [&] {
        load_all();
        return host.ints["ui.ready"] == 1;
    }));
    load_all();
    CHECK(host.ints["tlc.show_map"] == 1 && host.ints["w0"] > tlc::WaveTop && host.ints["w309"] < 1080);
    CHECK(TickUntil(*api, inst, host, 5, [&] { // the map, its frame and its title
        load_all();
        return pictures.contains(host.texts["tlc.map"]) && pictures.contains(host.texts["tlc.title"]);
    }));
    // C: then the map of the game's models, under another key, without waiting on the host's worker.
    const auto quick = host.texts["tlc.map"];
    CHECK(quick.find('#') == std::string::npos);
    CHECK(TickUntil(*api, inst, host, 240, [&] {
        load_all();
        return host.texts["tlc.map"].starts_with(quick + "#m") && pictures.contains(host.texts["tlc.map"]);
    }));
    const auto& map = pictures[host.texts["tlc.map"]];
    CHECK(map.px != pictures[quick].px);
    CHECK(map.w == tlc::MapPictureWidth && map.h == tlc::MapPictureHeight && host.ints["tlc.map_failed"] == 0);
    CHECK(!host.ints.contains("tlc.map_gaps") && !pictures.contains("module:tlc:legend")); // no legend since 0.6.0
    const auto& title = pictures[host.texts["tlc.title"]];
    CHECK(title.w == tlc::TitleWidth && title.h == tlc::TitleHeight);
    CHECK(pictures["module:tlc:frame"].w == tlc::MapFrameWidth && pictures["module:tlc:frame"].h == tlc::MapFrameHeight);
    dump("map");
    for (int i = 0; i < host.ints["tlc.residents"]; ++i) {
        // Chosen on the island's page; the host follows nav.tab to the page of the residents (C2: once
        // the content has faded out).
        host.page = "ile";
        CHECK(ext->on_action(inst, i % 2 ? "resident_goto" : "resident_open", i));
        const auto before = host.ints["sel.open"] == 1 ? host.texts["sel.sheet"] : std::string{};
        api->sample(inst, &host.api); // nothing drawn yet: what was on screen stays
        CHECK(before.empty() ? host.ints["sel.open"] == 0 : host.texts["sel.sheet"] == before);
        CHECK(host.ints["tlc.show_map"] == 1);
        if (i % 2)
            CHECK(TickUntil(*api, inst, host, 1, [&] { // faded, or behind the wave
                return (host.ints["ui.fx"] == 0 || host.ints["wave.shut_a"] == 1) && host.ints["nav.tab"] == 1;
            }));
        else
            CHECK(host.ints["ui.fx"] == tlc::fx::FxOpaque && host.ints["nav.tab"] == 0);
        host.page = "habitants";
        CHECK(TickUntil(*api, inst, host, 8, [&] { // the first one draws the map: slow on a busy PC
            load_all();
            return host.texts["sel.sheet"] != before && host.ints["sel.fx"] == tlc::fx::FxOpaque;
        }));
        for (const auto& name : ShownPictures(host))
            CHECK(pictures.contains(name));
        dump("sheet" + std::to_string(i));
    }
    // The animation first, then the island's page, by nav.tab (C2: once the content has faded out).
    CHECK(ext->on_action(inst, "resident_close", 0));
    api->sample(inst, &host.api);
    CHECK(host.texts["ui.button"] != "module:tlc:button:-1:6" && host.ints["sel.open"] == 1 && host.ints["nav.tab"] == 1);
    CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["sel.open"] == 0; }));
    CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == 0; }));
    // Back to the residents by their tab: the first resident's sheet rather than an empty page.
    host.page = "relations";
    CHECK(!TickUntil(*api, inst, host, 1, [&] { return host.ints["sel.open"] == 1; }));
    host.page = "habitants";
    CHECK(TickUntil(*api, inst, host, 3, [&] {
        load_all();
        return host.ints["sel.open"] == 1;
    }));
    // Every page, drawn as the host would show it; the tabs are the module's.
    for (const char* page : {"ile", "habitants", "relations", "objets", "batir", "boutique", "atelier"}) {
        host.page = page;
        CHECK(TickUntil(*api, inst, host, 2, [&] {
            load_all();
            return host.ints["sel.fx"] == tlc::fx::FxOpaque || std::string_view{page} != "habitants";
        }));
        for (const auto& name : ShownPictures(host))
            CHECK(pictures.contains(name));
        dump(std::string("page_") + page);
    }
    // The page of relations, each resident in the middle in turn: a tap on someone around opens the
    // card of their tie; on them again or on the card, they take the middle; on the middle, its sheet.
    host.page = "relations";
    {
        tlc::Island island;
        const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
        const auto p = tlc::SaveContainer::Parse(files[0]), m = tlc::SaveContainer::Parse(files[1]),
                   a = tlc::SaveContainer::Parse(files[2]);
        if (p && m && a)
            island = tlc::DecodeIsland(&*p, &*m, &*a);
        const auto count = island.residents ? island.residents->size() : 0;
        CHECK(count > 0 && std::int64_t(count) == host.ints["tlc.residents"]);
        const auto packed = [](float x, float y) {
            return std::int64_t(std::lround(x)) << 32 | (std::int64_t(std::lround(y)) & 0xFFFFFFFF);
        };
        // Until the web in the middle is the one asked for, whole, where it rests.
        const auto web_of = [&](std::size_t i) {
            const auto& shown_ties = tlc::ShownBonds(island, (*island.residents)[i]);
            const int rest = tlc::LayOutRelations(shown_ties.size()).docked ? tlc::DockedRise : 0;
            return TickUntil(*api, inst, host, 5, [&] {
                load_all();
                return host.texts["r" + std::to_string(i) + ".row"].find("row+") != std::string::npos &&
                       pictures.contains(host.texts["rel.graph"]) && host.ints["rel.web_fx"] == 255 && host.ints["rel.h0"] == 0 &&
                       host.ints["rel.has_pair"] == 0 && host.ints["rel.web_dy"] == rest;
            });
        };
        const auto index_of = [&](std::uint32_t slot) {
            return std::size_t(std::ranges::find(*island.residents, slot, &tlc::Resident::slot) - island.residents->begin());
        };
        // A tap on a node of the layout, where the web is now.
        const auto tap_on = [&](const tlc::RelationNode& n) {
            return ext->on_action(inst, "rel_tap", packed(n.x, n.y + float(host.ints["rel.web_dy"])));
        };
        const auto card_open = [&] {
            return TickUntil(*api, inst, host, 3, [&] {
                load_all();
                return host.ints["rel.has_pair"] == 1 && host.ints["rel.fx"] == 255 && host.ints["rel.web_dy"] == 0;
            });
        };
        int pairs = 0;
        for (std::size_t i = 0; i < count; ++i) {
            CHECK(ext->on_action(inst, "rel_focus", std::int64_t(i)));
            const auto& r = (*island.residents)[i];
            CHECK(web_of(i));
            const auto& graph = pictures[host.texts["rel.graph"]];
            CHECK(graph.w == tlc::RelationsWidth && graph.h == tlc::RelationsHeight);
            const auto shown = tlc::ShownBonds(island, r);
            const auto layout = tlc::LayOutRelations(shown.size());
            if (i == 0)
                dump("page_relations");
            for (std::size_t j = 0; j < shown.size() && i < 2; ++j) {
                CHECK(tap_on(layout.around[j]) && card_open());
                const auto& pair = pictures[host.texts["rel.pair"]];
                CHECK(pair.w == tlc::PairWidth && pair.h == tlc::PairHeight && host.ints["rel.pair_dy"] == 0);
                for (const auto& name : ShownPictures(host))
                    CHECK(pictures.contains(name));
                if (i == 0 && j == 0)
                    dump("page_relations_paire");
                ++pairs;
                CHECK(ext->on_action(inst, "rel_tap", packed(1, 1))); // the field: the card closes
                CHECK(web_of(i) && !host.texts.contains("rel.pair"));
            }
            if (i == 1 && !shown.empty()) { // the same one twice: they take the middle
                CHECK(tap_on(layout.around[0]) && tap_on(layout.around[0]));
                const auto other = index_of((*r.bonds)[shown[0]].slot);
                CHECK(web_of(other));
                // Anywhere on the card: the other one takes the middle.
                const auto theirs = tlc::ShownBonds(island, (*island.residents)[other]);
                CHECK(!ext->on_action(inst, "rel_pair", packed(10, 10))); // no card
                CHECK(tap_on(tlc::LayOutRelations(theirs.size()).around.front()) && card_open());
                CHECK(ext->on_action(inst, "rel_pair", packed(10, 10)) && !ext->on_action(inst, "rel_pair", packed(10, 10)));
                CHECK(web_of(index_of((*(*island.residents)[other].bonds)[theirs[0]].slot)));
            }
        }
        // The middle: it closes the card; with none, its sheet, on the page of the residents.
        CHECK(ext->on_action(inst, "rel_focus", 0) && web_of(0));
        CHECK(host.ints["nav.tab"] == 2);
        const auto first = tlc::LayOutRelations(tlc::ShownBonds(island, (*island.residents)[0]).size());
        if (!first.around.empty())
            CHECK(tap_on(first.around[0]) && card_open() && tap_on(first.middle) && web_of(0) && host.ints["nav.tab"] == 2);
        CHECK(tap_on(first.middle));
        CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == 1; })); // C2
        std::printf("real relations: %zu residents, %d cards of pairs opened by a tap\n", count, pairs);
        host.page = "habitants";
        CHECK(TickUntil(*api, inst, host, 3, [&] { // C2: the sheet's fade times the content's, opaque at the end
            load_all();
            return host.ints["sel.open"] == 1 && host.ints["sel.fx"] == tlc::fx::FxOpaque;
        }));
    }
    // The page of things, category by category: only what is in stock, counted on the real save by
    // research/objets.md (foods, clothes, outfits, treasures, outdoors, floors, room styles; creations
    // are not read).
    host.page = "objets";
    std::vector<std::int64_t> in_stock;
    for (int k = 0; k < int(tlc::ItemsShelf::Creations); ++k) { // the last one opens the workshop, below
        CHECK(ext->on_action(inst, "items_shelf", k));
        CHECK(TickUntil(*api, inst, host, 3, [&] {
            load_all();
            const auto shown = ShownPictures(host);
            return host.ints["inv.shelf"] == k && pictures.contains(host.texts["inv.paper"]) &&
                   std::ranges::all_of(shown, [&](const std::string& n) { return pictures.contains(n); }) &&
                   std::int64_t(std::ranges::count_if(shown, [](const std::string& n) {
                       return n.starts_with("module:tlc:item:");
                   })) == host.ints["inv.count"];
        }));
        const auto& paper = pictures[host.texts["inv.paper"]];
        CHECK(paper.w == tlc::ItemsPaperWidth && paper.h == tlc::ItemsPaperHeight);
        const auto& icon = pictures[host.texts["shelf" + std::to_string(k) + ".src"]];
        CHECK(icon.w == tlc::ShelfIconWidth && icon.h == tlc::ShelfIconHeight);
        for (int i = 0; i < host.ints["inv.count"]; ++i) {
            const auto& tile = pictures[host.texts["inv.t" + std::to_string(i)]];
            CHECK(tile.w == tlc::ItemTileWidth && tile.h == tlc::ItemTileHeight);
        }
        in_stock.push_back(host.ints["inv.count"]);
        dump("page_objets_" + std::to_string(k));
    }
    CHECK((in_stock == std::vector<std::int64_t>{6, 5, 1, 1, 2, 12, 0}));
    CHECK(!ext->on_action(inst, "items_shelf", 8) && !ext->on_action(inst, "items_shelf", -1));
    CHECK(ext->on_action(inst, "items_shelf", 0));
    // The foods in the place of the relations, then back: the button of the sheet.
    host.page = "habitants";
    CHECK(host.ints["sel.relations"] == 1 && host.ints["sel.foods"] == 0);
    CHECK(ext->on_action(inst, "sheet_switch", 0));
    CHECK(TickUntil(*api, inst, host, 2, [&] {
        load_all();
        return host.ints["sel.food_fx"] == 255 && host.ints["sel.foods"] == 1 && host.ints["sel.relations"] == 0;
    }));
    const auto& tastes = pictures[host.texts["sel.tastes"]];
    CHECK(tastes.w == tlc::TastesWidth && tastes.h == tlc::TastesHeight);
    CHECK(pictures[host.texts["sel.sheet"]].w == tlc::SheetWidth && pictures[host.texts["sel.sheet"]].h == tlc::SheetHeight);
    for (const auto& name : ShownPictures(host))
        CHECK(pictures.contains(name));
    dump("page_habitants_gouts");
    CHECK(ext->on_action(inst, "sheet_switch", 0));
    CHECK(TickUntil(*api, inst, host, 2, [&] { // the finger goes to the relations at once, the foods fade
        CHECK(host.ints["sel.relations"] == 1);
        return host.ints["sel.rank_fx"] == 255 && host.ints["sel.foods"] == 0;
    }));
    for (int k = 0; k < 4; ++k) {
        for (const char* state : {":on", ":off"}) {
            const auto& tab = pictures["module:tlc:tab:" + std::to_string(k) + state + FrenchTag];
            CHECK(tab.w == tlc::TabWidth && tab.h == tlc::TabHeight);
        }
    }
    // Four tabs, no page "plus" nor its panel (D16).
    for (const char* wrong : {"module:tlc:tab:4:on:6", "module:tlc:tab:4:off:6", "module:tlc:panel:4", "module:tlc:legend",
                              "module:tlc:tab:5:on:6", "module:tlc:tab:1:no:6", "module:tlc:tab::on:6", "module:tlc:tab:1:on", "module:tlc:tab:1:on:13", "module:tlc:button:-1", "module:tlc:button:19:6", "module:tlc:panel:1",
                              "module:tlc:panel:2", "module:tlc:graph:0000000000000000", "module:tlc:pair:0",
                              "module:tlc:panel:2x", "module:tlc:tab:01234:on:6", "module:tlc:panel:3",
                              "module:tlc:shelf:8:on", "module:tlc:shelf:", "module:tlc:shelf:1", "module:tlc:items:9:0", "module:tlc:items:x",
                              "module:tlc:item:0000000000000000"}) {
        Received pic;
        CHECK(!ext->load_image(inst, &host.api, wrong, &pic, &Sink));
    }
    // A tap on a house of the map opens its resident's sheet; on the sea, nothing.
    host.page = "ile";
    api->sample(inst, &host.api);
    const double zoom = host.floats["map.zoom"];
    const auto pan = [&](double centre, double size) { // the host's DefaultView, inside the picture
        return std::clamp((centre - 0.5 / zoom) * size, 0.0, size * (1 - 1 / zoom));
    };
    const double pan_x = pan(host.floats["map.cx"], 1200), pan_y = pan(host.floats["map.cy"], 800);
    host.views = {{"@view_zoom:terrain", zoom}, {"@view_pan_x:terrain", pan_x}, {"@view_pan_y:terrain", pan_y}};
    api->sample(inst, &host.api);
    const auto tap = [&](double cell_x, double cell_y) {
        const auto x = std::int64_t(std::lround((cell_x / tlc::MapWidth * 1200 - pan_x) * zoom));
        const auto y = std::int64_t(std::lround((cell_y / tlc::MapHeight * 800 - pan_y) * zoom));
        return ext->on_action(inst, "map_tap", x << 32 | (y & 0xFFFFFFFF));
    };
    std::vector<tlc::Position> real_houses;
    {
        const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
        const auto p = tlc::SaveContainer::Parse(files[0]), m = tlc::SaveContainer::Parse(files[1]),
                   a = tlc::SaveContainer::Parse(files[2]);
        if (p && m && a) {
            for (const auto& r : tlc::DecodeIsland(&*p, &*m, &*a).residents.value_or(std::vector<tlc::Resident>{}))
                if (r.house)
                    real_houses.push_back(*r.house);
        }
    }
    int opened = 0;
    for (std::size_t i = 0; i < real_houses.size(); ++i) {
        if (!tap(real_houses[i].x + 0.5, real_houses[i].y + 0.5))
            continue;
        // C2: the content fades out, then nav.tab turns the page; then the host comes back to the map.
        opened += TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == 1; });
        host.page = "habitants";
        api->sample(inst, &host.api);
        host.page = "ile";
        api->sample(inst, &host.api);
    }
    CHECK(opened > 0 && !tap(1.5, 1.5) && !tap(-1, 5));
    std::printf("real map: %d of %zu houses open a sheet by a tap, opens at zoom %.2f\n", opened, real_houses.size(), zoom);
    // 0.8.0: from the card of a shop of this island, its page; from the workshop's, the creations.
    {
        std::vector<std::pair<tlc::PlacedObject, int>> shops;
        const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
        const auto p = tlc::SaveContainer::Parse(files[0]), m = tlc::SaveContainer::Parse(files[1]),
                   a = tlc::SaveContainer::Parse(files[2]);
        static constexpr std::array<const char*, 7> Shops{"FacilitySupermarket", "FacilityClothShop", "FacilityInteriorShop",
                                                          "FacilityItemShop", "FacilityBuildingShop", "FacilityPawnShop", "FacilityAtelier"};
        if (p && m && a)
            for (const auto& o : tlc::DecodeIsland(&*p, &*m, &*a).placed.value_or(std::vector<tlc::PlacedObject>{}))
                for (int k = 0; k < int(Shops.size()); ++k)
                    if (o.actor == tlc::Murmur3(Shops[std::size_t(k)]))
                        shops.emplace_back(o, k);
        int pages = 0;
        for (const auto& [o, k] : shops) {
            CHECK(!tap(o.cell.x + 0.5, o.cell.y + 0.5)); // a card: not felt
            host.texts.erase("map.card_next");
            api->sample(inst, &host.api);
            if (!host.texts.contains("map.card_next"))
                continue;
            CHECK(TickUntil(*api, inst, host, 5, [&] {
                load_all();
                return host.ints["map.card_fx"] == 255 && host.ints["map.shop_live"] == 1;
            }));
            for (const auto& name : ShownPictures(host))
                CHECK(pictures.contains(name));
            dump("page_ile_shop_" + std::to_string(k));
            const int to = k == 6 ? tlc::nav::Workshop : tlc::nav::Shop;
            CHECK(ext->on_action(inst, "place_shop", 0));
            pages += TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == to; });
            host.page = k == 6 ? "atelier" : "boutique";
            CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["fx." + host.page] == 255; }));
            CHECK(k == 6 || (host.ints["shop.which"] == k && host.ints["shop.live"] == 0)); // in the order of tlc::Screen
            CHECK(ext->on_action(inst, "page_home", 0));
            CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == 0; }));
            host.page = "ile";
            CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["fx.ile"] == 255; }));
        }
        std::printf("real map: %d of %zu shops open their page\n", pages, shops.size());
        CHECK(pages > 0);
        host.page = "objets"; // and from the category of the creations
        api->sample(inst, &host.api);
        CHECK(ext->on_action(inst, "items_shelf", 7));
        CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["nav.tab"] == tlc::nav::Workshop; }));
        host.page = "atelier";
        CHECK(TickUntil(*api, inst, host, 1, [&] { return host.ints["fx.atelier"] == 255; }));
        host.page = "ile";
        api->sample(inst, &host.api);
    }
    const auto t = std::chrono::steady_clock::now();
    for (int i = 0; i < 2000; ++i)
        api->sample(inst, &host.api);
    const std::chrono::duration<double, std::micro> us = std::chrono::steady_clock::now() - t;
    std::size_t bytes = 0;
    for (const auto& [key, pic] : pictures) {
        bytes += pic.px.size();
        auto name = key;
        std::ranges::replace(name, ':', '_');
        std::ofstream f{out / (name + ".rgba"), std::ios::binary};
        f.write(reinterpret_cast<const char*>(&pic.w), 4).write(reinterpret_cast<const char*>(&pic.h), 4);
        f.write(reinterpret_cast<const char*>(pic.px.data()), std::streamsize(pic.px.size()));
    }
    std::printf("real game: %zu pictures, %.1f MB, sample %.0f us here\n", pictures.size(), double(bytes) / 1e6,
                us.count() / 2000);
    for (const auto& line : host.log)
        std::puts(line.c_str());
    api->destroy(inst);

    // An update that renames the words, then one that cannot be used at all.
    std::string from;
    const auto renamed = tlc::GameArt::LoadWords([&](const std::string& path) -> std::optional<tlc::ByteVector> {
        if (path == "System/RegionLangMask.txt") {
            const std::string text = "JPja\r\nNormal\r\n104\r\n0";
            return tlc::ByteVector(text.begin(), text.end());
        }
        if (path != "Mals/EUfr.Product.104.sarc.zs")
            return std::nullopt;
        return Slurp(romfs / "Mals/EUfr.Product.100.sarc.zs");
    }, "EUfr", &from);
    CHECK(renamed.size() == 645 && from == "Mals/EUfr.Product.104.sarc.zs"); // 399 of 0.6.0, 67 of the four shops [SHOP], 48 of the editor and the menu [BUILD], 124 of the Mii editor [MII], 7 of a secret love [LOVE]
    FakeHost patched;
    patched.UseRomfs(romfs);
    patched.only_base = true;
    patched.Put({{"Player.sav", Slurp(dir / "Player.sav")},
                 {"Mii.sav", Slurp(dir / "Mii.sav")},
                 {"Map.sav", Slurp(dir / "Map.sav")}});
    inst = api->create(&patched.api, "{}");
    save->configure(inst, &patched.save);
    CHECK(TickUntil(*api, inst, patched, 12, [&] {
        Received pic;
        for (const auto& name : ShownPictures(patched))
            if (patched.ints["ui.ready"] == 0)
                ext->load_image(inst, &patched.api, name.c_str(), &pic, &Sink);
        return patched.ints["ui.ready"] == 1 && patched.ints["tlc.residents"] > 0;
    }));
    Received row;
    CHECK(ext->load_image(inst, &patched.api, patched.texts["r0.row"].c_str(), &row, &Sink));
    for (const auto& line : patched.log)
        std::puts(line.c_str());
    api->destroy(inst);

    // Damaged game files: refused or drawn wrong, never a crash.
    std::uint32_t rng = 5;
    for (int round = 0; round < 24; ++round) {
        tlc::GameArt::LoadWords([&](const std::string& path) -> std::optional<tlc::ByteVector> {
            auto raw = tlc::ZstdDecode(Slurp(romfs / path), 64 << 20);
            if (!raw)
                return std::nullopt;
            for (int k = 0; k < 4000; ++k) {
                rng = rng * 1664525 + 1013904223;
                (*raw)[(rng >> 4) % raw->size()] = std::uint8_t(rng >> 24);
            }
            // Wrapped again as one frame of raw blocks, so that the damage reaches the next decoder.
            tlc::ByteVector z{0x28, 0xB5, 0x2F, 0xFD, 0x00, 0x58};
            for (std::size_t at = 0; at < raw->size(); at += 65536) {
                const auto n = std::min<std::size_t>(65536, raw->size() - at);
                const auto head = std::uint32_t(n << 3) | (at + n == raw->size());
                for (int b = 0; b < 3; ++b)
                    z.push_back(std::uint8_t(head >> (8 * b)));
                z.insert(z.end(), raw->begin() + std::ptrdiff_t(at), raw->begin() + std::ptrdiff_t(at + n));
            }
            return z;
        }, "EUfr");
    }
}
void SetPortraitFolder(const std::filesystem::path& folder) {
#ifdef _WIN32
    _putenv_s("TLC_PORTRAITS", folder.string().c_str());
#else
    setenv("TLC_PORTRAITS", folder.string().c_str(), 1);
#endif
}

// The portraits, from real copies of the game's list: seen, kept, and found again by a new session.
void CheckRealList(const std::filesystem::path& dir, const std::filesystem::path& romfs,
                   const std::filesystem::path& out, const std::vector<std::filesystem::path>& frames) {
    const auto* api = eden_dsmod_get_module(EDEN_DSMOD_MODULE_ABI_VERSION, EDEN_DSMOD_MODULE_ABI_HASH);
    const auto* ext = eden_dsmod_get_extensions(EDEN_DSMOD_EXT_VERSION, EDEN_DSMOD_EXT_HASH);
    const auto* save = eden_dsmod_get_save_extensions(EDEN_DSMOD_SAVE_EXT_VERSION, EDEN_DSMOD_SAVE_EXT_HASH);
    const auto* tex = eden_dsmod_get_texture_extensions(EDEN_DSMOD_TEXTURE_EXT_VERSION, EDEN_DSMOD_TEXTURE_EXT_HASH);
    CHECK(tex && !eden_dsmod_get_texture_extensions(99, EDEN_DSMOD_TEXTURE_EXT_HASH));
    // Names read on the game's own list: right, near, and twice the same.
    const auto art = tlc::GameArt::Load([&](const std::string& p) -> std::optional<tlc::ByteVector> {
        auto b = Slurp(romfs / p);
        return b.empty() ? std::nullopt : std::optional{b};
    });
    const auto first = Slurp(frames.back());
    const auto tiles = tlc::FindPortraits(first.data());
    CHECK(art && !tiles.empty());
    if (art && !tiles.empty()) {
        const auto& name = tiles.back().name; // the last resident of the list
        std::vector<std::string> residents; // the save's own names: none written here
        {
            const Bytes files[]{Slurp(dir / "Player.sav"), Slurp(dir / "Mii.sav"), Slurp(dir / "Map.sav")};
            const auto p = tlc::SaveContainer::Parse(files[0]), m = tlc::SaveContainer::Parse(files[1]),
                       a = tlc::SaveContainer::Parse(files[2]);
            if (p && m && a)
                for (const auto& r : tlc::DecodeIsland(&*p, &*m, &*a).residents.value_or(std::vector<tlc::Resident>{}))
                    residents.push_back(r.name);
        }
        CHECK(!residents.empty());
        std::vector<std::string> names;
        for (const auto& t : tiles)
            if (const auto who = tlc::WhichName(*art, t.name, residents))
                names.push_back(residents[*who]);
        std::printf("real list: names read %zu of %zu\n", names.size(), tiles.size());
        CHECK(names.size() == tiles.size());
        if (!names.empty()) {
            const auto& real = names.back();
            CHECK(!tlc::WhichName(*art, name, {real + "e", "X" + real.substr(1)}));
            CHECK(!tlc::WhichName(*art, name, {real, real}));
            CHECK(tlc::WhichName(*art, name, {real + "e", real}) == 1u);
        }
    }

    const auto folder = out / "portraits";
    std::filesystem::remove_all(folder);
    // Many old files of other islands: the oldest go, never those of this island.
    std::filesystem::create_directories(folder);
    for (int i = 0; i < 150; ++i) {
        char file[40];
        std::snprintf(file, sizeof file, "%016x.portrait", 0x1000 + i);
        std::ofstream{folder / file} << "old";
    }
    SetPortraitFolder(folder);
    const auto rows = [](FakeHost& host) {
        std::vector<std::string> keys;
        for (int i = 0; i < host.ints["tlc.residents"]; ++i)
            keys.push_back(host.texts["r" + std::to_string(i) + ".row"]);
        return keys;
    };
    const auto session = [&](FakeHost& host, auto play) {
        host.UseRomfs(romfs);
        host.Put({{"Player.sav", Slurp(dir / "Player.sav")},
                  {"Mii.sav", Slurp(dir / "Mii.sav")},
                  {"Map.sav", Slurp(dir / "Map.sav")}});
        host.UseTextures();
        void* inst = api->create(&host.api, "{}");
        save->configure(inst, &host.save);
        tex->configure(inst, &host.textures);
        Received pic;
        const auto load = [&] {
            for (const auto& name : ShownPictures(host))
                ext->load_image(inst, &host.api, name.c_str(), &pic, &Sink);
        };
        CHECK(TickUntil(*api, inst, host, 12, [&] {
            if (host.ints["ui.ready"] == 0)
                load();
            return host.ints["tlc.residents"] > 0;
        }));
        play(inst, load);
        for (const auto& line : host.log)
            if (line.starts_with("TLC p"))
                std::puts(line.c_str());
        api->destroy(inst);
    };
    const Bytes elsewhere(tlc::FrameBytes, 90);
    std::vector<std::string> before, after;
    { // Open for one copy only: those who had no portrait have one.
        SetPortraitFolder(out / "portraits_once");
        FakeHost host;
        host.frame = &elsewhere;
        session(host, [&](void* inst, auto) {
            const auto bare = rows(host);
            host.frame = &first;
            const auto copies = host.copies.size();
            CHECK(TickUntil(*api, inst, host, 5, [&] { return host.copies.size() > copies + 1; })); // the first one is read
            host.frame = &elsewhere;
            TickUntil(*api, inst, host, 3 * Slow, [&] { return false; });
            const auto now = rows(host);
            std::size_t given = 0;
            for (std::size_t i = 0; i < now.size() && i < bare.size(); ++i)
                given += now[i] != bare[i];
            std::printf("real list: %zu portraits from one copy\n", given);
            CHECK(given == tiles.size());
        });
        std::filesystem::remove_all(out / "portraits_once");
        SetPortraitFolder(folder);
    }
    {
        FakeHost host;
        host.frame = &elsewhere;
        session(host, [&](void* inst, auto load) {
            before = rows(host);
            CHECK(!TickUntil(*api, inst, host, 3, [&] { return rows(host) != before; }));
            host.refuse = EDEN_DSMOD_TEXTURE_NOT_FOUND;
            CHECK(!TickUntil(*api, inst, host, 3, [&] { return rows(host) != before; }));
            host.refuse = 0;
            host.frame = nullptr;
            CHECK(TickUntil(*api, inst, host, 5, [&] { return host.cancelled > 0; }));
            CHECK(ext->on_action(inst, "resident_open", 0));
            CHECK(TickUntil(*api, inst, host, 40, [&] { // the first sheet: catalogue and map too (10 s alone, more after all the rest)
                load();
                return host.ints["sel.open"] == 1;
            }));
            const auto sheet = host.texts["sel.sheet"];
            for (const auto& frame : frames) {
                const auto copy = Slurp(frame);
                CHECK(copy.size() == tlc::FrameBytes);
                host.frame = &copy;
                TickUntil(*api, inst, host, 5, [&] { return false; });
                host.frame = &elsewhere;
            }
            CHECK(TickUntil(*api, inst, host, 5, [&] {
                load();
                return host.texts["sel.sheet"] != sheet; // the sheet on screen gets its face
            }));
            CHECK(ext->on_action(inst, "resident_close", 0));
            CHECK(TickUntil(*api, inst, host, 2, [&] { return host.ints["sel.open"] == 0; }));
            after = rows(host);
            const auto asked = host.requests;
            TickUntil(*api, inst, host, 5, [&] { return false; });
            CHECK(host.requests <= asked + 10); // list closed: one copy every 0.6 s, for the pages

            // The same list, one face changed: only that resident's picture changes, without a new save.
            auto edited = Slurp(frames.back());
            for (int y = 280; y < 300; ++y)
                for (int x = 512; x < 532; ++x)
                    edited[(std::size_t(y) * 1920 + std::size_t(x)) * 4] ^= 0x80;
            host.frame = &edited;
            CHECK(TickUntil(*api, inst, host, 5, [&] {
                const auto now = rows(host);
                std::size_t moved = 0;
                for (std::size_t i = 0; i < now.size() && i < after.size(); ++i)
                    moved += now[i] != after[i];
                return moved == 1;
            }));
            const auto changed = Slurp(frames.front()); // where that face was first seen
            host.frame = &changed; // and back
            CHECK(TickUntil(*api, inst, host, 5, [&] { return rows(host) == after; }));
            host.frame = &elsewhere;
        });
    }
    std::size_t changed = 0;
    for (std::size_t i = 0; i < before.size() && i < after.size(); ++i)
        changed += before[i] != after[i];
    const auto files = std::distance(std::filesystem::directory_iterator{folder}, {}) - 140 + std::ptrdiff_t(before.size());
    std::printf("real list: %zu of %zu residents have a portrait, %d files\n", changed, before.size(), int(files));
    CHECK(changed == before.size() && std::size_t(files) == changed);
    FakeHost next;
    next.frame = &elsewhere;
    session(next, [&](void*, auto) { CHECK(rows(next) == after); });
    SetPortraitFolder({});
}

#include "test_save_more.inc"
#include "test_catalog.inc"
#include "test_textures.inc"
#include "test_island_map.inc"
#include "test_portraits_more.inc"
#include "test_profile.inc"
#include "test_inventory.inc"
#include "test_relations.inc"
#include "test_love.inc"
#include "test_image_pipeline.inc" // R
#include "test_transitions.inc"
#include "test_outfit.inc"
#include "test_piece.inc" // B2
#include "test_layout.inc" // A
#include "test_map_render.inc" // M
#include "test_places.inc" // E
#include "test_item_tap.inc" // D2
#include "test_switch.inc" // C2
#include "test_motion.inc"
#include "test_relation_page.inc"
#include "test_bfres.inc"
#include "test_raster.inc"
#include "test_map_scene.inc"
#include "test_cards.inc"
#include "test_names.inc"
#include "test_taps.inc"
#include "test_locate.inc"
#include "test_context.inc"
#include "test_pad.inc" // [GO]
#include "test_gestures.inc"
#include "test_places_gestures.inc"
#include "page_test.inc"
#include "test_build.inc"  // [BUILD]
#include "test_shop.inc"   // [SHOP]
#include "test_studio.inc" // [STUDIO]
#include "test_logo.inc"   // [LOGO]
#include "test_news.inc"   // [NEWS]
#include "test_journal.inc" // [JOURNAL]
#include "test_draw.inc"   // [DESSIN]
#include "test_mii.inc"    // [MII]
#include "test_tour.inc"
#include "test_wave.inc" // [WAVE]
// 0.9.0: one file per package
#include "test_lang.inc"  // [LANG]
#include "test_sound.inc" // [SOUND]
#include "test_live.inc"  // [LIVE]
#include "test_seen.inc"  // [SEEN]
#include "test_light.inc" // [LIGHT]
#include "test_walk.inc"  // [WALK]
} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::puts("run through tools/build.py test");
        return 2;
    }
    std::setvbuf(stdout, nullptr, _IONBF, 0); // what was done is said, whatever stops the rest
    ReadPage(argv[1]);
    TestFolder = std::filesystem::path{argv[1]}.parent_path();
    motion_test::ReadLayout(std::filesystem::path{argv[1]}.parent_path() / "page_layout.txt");
    ++argv, --argc;
    TestHash();
    TestDecode();
    TestHostile();
    TestPortraits();
    TestGameFormats();
    TestModule();
    TestTransitions();
    TestSwitch(); // C2
    TestOutfitIcons();
    {
        const char* save_dir = argc > 1 ? argv[1] : nullptr;
        const char* romfs = argc > 3 ? argv[3] : nullptr;
        TestSaveMore(save_dir, romfs);
        TestCatalog(save_dir, romfs);
        TestTextures(save_dir, romfs);
        TestIslandMap(save_dir, romfs);
        TestMapRender(); // M
        TestPortraitsMore(save_dir, romfs);
        TestProfile(save_dir, romfs);
        TestOwned(save_dir, romfs);
        TestItemCard(save_dir, romfs, argc > 4 ? argv[4] : nullptr); // D1
        TestRelations(romfs, argc > 4 ? argv[4] : nullptr);
        love_test::Read();
        if (romfs)
            love_test::Draw(romfs);
        TestImagePipeline(save_dir, romfs); // R
        TestLayout(romfs); // A
        TestPlaces(save_dir, romfs, argc > 4 ? argv[4] : nullptr); // E
        TestPieceTap(save_dir, romfs, argc > 4 ? argv[4] : nullptr); // B2
        TestItemTap(save_dir, romfs, argc > 4 ? argv[4] : nullptr); // D2
        // 0.7.0: each runs what it can without a save (save_dir), the game (romfs) or somewhere to
        // write its pictures (out).
        const char* out = argc > 4 ? argv[4] : nullptr;
        TestMotion(save_dir, romfs, out);
        TestRelationPage(save_dir, romfs, out);
        TestBfres(save_dir, romfs, out);
        TestRaster(save_dir, romfs, out);
        TestMapScene(save_dir, romfs, out);
        TestCards(save_dir, romfs, out);
        TestNames(save_dir, romfs, out);
        TestTaps(save_dir, romfs, out);
        TestLocate(save_dir, romfs, out);
        // 0.8.0
        TestContext();
        pad_test::Run(); // [GO]
        gestures_test::Run();
        places_gestures_test::Run();
        TestBuildPage(save_dir, romfs, out);  // [BUILD]
        TestShopPage(save_dir, romfs, out);   // [SHOP]
        TestStudioPage(save_dir, romfs, out); // [STUDIO]
        TestLogoPage(save_dir, romfs, out);   // [LOGO]
        TestNewsPage();                       // [NEWS]
        TestJournal();                        // [JOURNAL]
        draw_test::Run();                     // [DESSIN]
        mii_test::Run();                      // [MII]
        TestTour(save_dir, romfs);
        TestWave(save_dir, romfs); // [WAVE]
        // 0.9.0
        TestLang(save_dir, romfs);  // [LANG]
        TestSound(romfs);           // [SOUND]
        TestSeen(save_dir, romfs);  // [SEEN]
        TestLight();                // [LIGHT]
        TestWalk(save_dir, romfs);  // [WALK]
        live_test::Run();           // [LIVE]
    }
    if (argc > 4)
        CheckRealGame(argv[1], argv[3], argv[4]);
    if (argc > 5)
        CheckRealList(argv[1], argv[3], argv[4], {argv + 5, argv + argc});
    if (argc > 1)
        CheckRealSave(argv[1], argc > 2 ? argv[2] : nullptr);
    if (failures)
        std::printf("%d FAILED\n", failures);
    else
        std::puts("all tests passed");
    return failures != 0;
}
