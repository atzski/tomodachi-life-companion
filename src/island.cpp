// SPDX-License-Identifier: GPL-3.0-or-later
#include "island.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>

namespace tlc {
namespace {
struct FloorColour {
    std::uint32_t hash;
    std::uint32_t rgb;
};
// Floor names are hashed with the same function as the field names.
constexpr std::array FloorColours{
    FloorColour{Murmur3("Water"), 0x4f9fc8},   FloorColour{Murmur3("Grass"), 0x7cc455},
    FloorColour{Murmur3("Beach"), 0xf0dfa0},   FloorColour{Murmur3("Seaside"), 0xa8d8d0},
    FloorColour{Murmur3("Concrete"), 0xb9b9b4}, FloorColour{Murmur3("Soil"), 0xb98a55},
    FloorColour{Murmur3("Clover"), 0x56a547},  FloorColour{Murmur3("Sand"), 0xe6cf8a},
    FloorColour{Murmur3("Snow"), 0xf4f8fb},    FloorColour{Murmur3("Stone"), 0x9a8f86},
    FloorColour{Murmur3("Asphalt_Road"), 0x6d6d72},
};
constexpr std::uint32_t UnknownFloor = 0xff00ff; // deliberately loud: a floor we cannot name
constexpr std::uint32_t ObjectColour = 0x2b2b2b;
constexpr std::uint32_t HighlightColour = 0xd02020;

std::uint32_t ColourOf(std::uint32_t hash) {
    for (const auto& f : FloorColours) {
        if (f.hash == hash)
            return f.rgb;
    }
    return UnknownFloor;
}

std::optional<std::int32_t> At(const std::optional<std::vector<std::uint32_t>>& v, std::size_t i) {
    if (!v || i >= v->size())
        return std::nullopt;
    return std::int32_t((*v)[i]);
}

// Indexed by the enums of island.h.
constexpr std::array RelationHashes{
    Murmur3("Other"),       Murmur3("Know"),        Murmur3("Friend"),
    Murmur3("ExFriend"),    Murmur3("Lover"),       Murmur3("ExLover"),
    Murmur3("Couple"),      Murmur3("Divorce"),     Murmur3("Parent"),
    Murmur3("Child"),       Murmur3("BrotherSisterOlder"), Murmur3("BrotherSisterYounger"),
    Murmur3("GrandParent"), Murmur3("GrandChild"),  Murmur3("Relative"),
};
constexpr std::array FeelingHashes{
    Murmur3("None"),     Murmur3("Normal"), Murmur3("Good"),    Murmur3("Irritate"), Murmur3("Deject"),
    Murmur3("Careless"), Murmur3("Angry"),  Murmur3("Depress"), Murmur3("Worry"),
};

template <class E, std::size_t N>
std::optional<E> EnumAt(const std::array<std::uint32_t, N>& hashes,
                        const std::optional<std::vector<std::uint32_t>>& v, std::size_t i) {
    if (!v || i >= v->size())
        return std::nullopt;
    const auto it = std::ranges::find(hashes, (*v)[i]);
    if (it == hashes.end())
        return std::nullopt; // a value we do not know is not guessed
    return E(it - hashes.begin());
}

std::optional<Birthday> BirthdayAt(const std::optional<std::vector<std::uint32_t>>& day,
                                   const std::optional<std::vector<std::uint32_t>>& month,
                                   std::size_t i) {
    const auto d = At(day, i), m = At(month, i);
    if (!d || !m || *d < 1 || *d > 31 || *m < 1 || *m > 12)
        return std::nullopt;
    return Birthday{*d, *m};
}

// Two scales of 1-8 fold into one of four steps.
std::size_t Quadrant(std::int32_t a, std::int32_t b) {
    const int x = std::clamp(a - 1, 0, 7), y = std::clamp(b - 1, 0, 7);
    return std::size_t((x + y + (y >= 4)) >> 2);
}

// Personality from the five sliders of the Mii. The rule is a fact published by ltd-save-editor
// (docs/REFERENCES.md); the result was compared with the game's own sheet.
std::optional<std::uint8_t> Personality(const std::optional<std::vector<std::uint32_t>> (&axes)[4],
                                        std::size_t i) {
    std::array<std::int32_t, 4> v{};
    for (std::size_t k = 0; k < 4; ++k) {
        const auto at = At(axes[k], i);
        if (!at || *at < 1 || *at > 8)
            return std::nullopt;
        v[k] = *at;
    }
    return PersonalityOf(v);
}

std::optional<std::uint32_t> Raw(const std::optional<std::vector<std::uint32_t>>& v, std::size_t i) {
    if (!v || i >= v->size())
        return std::nullopt;
    return (*v)[i];
}

template <std::size_t N>
std::optional<std::array<std::int32_t, N>> Group(const std::optional<std::vector<std::uint32_t>>& v,
                                                 std::size_t i) {
    if (!v || i >= v->size() / N)
        return std::nullopt;
    std::array<std::int32_t, N> out;
    for (std::size_t k = 0; k < N; ++k)
        out[k] = std::int32_t((*v)[i * N + k]);
    return out;
}

constexpr std::array<const char*, ClothPartCount> ClothParts{
    "Headwear", "Accessory", "All", "Tops", "Topslong", "BottomsA", "BottomsB", "Shoes", "Coordinate",
};
constexpr std::size_t CharInfoSize = 152; // GameDataList DefaultValue of Mii.CharInfoEx

// Food, clothes, age and the like. Every name was checked by Murmur3 against GameDataList and a real save.
void DecodeLife(const SaveContainer& mii, std::vector<Resident>& residents) {
    const auto year = mii.Words("Mii.MiiMisc.BirthdayInfo.Year");
    const auto ultra_best = mii.Words("Mii.MiiMisc.EatInfo.UltraBestId");
    const auto best = mii.Words("Mii.MiiMisc.EatInfo.BestId");
    const auto ranked = mii.Words("Mii.MiiMisc.EatInfo.RankedFoodId.Id");
    const auto worst = mii.Words("Mii.MiiMisc.EatInfo.WorstId");
    const auto ultra_worst = mii.Words("Mii.MiiMisc.EatInfo.UltraWorstId");
    const auto given = mii.Blobs("Mii.MiiMisc.EatInfo.GivenFlag");
    const auto fullness = mii.Words("Mii.MiiMisc.EatInfo.EatFullness");
    const auto targets = mii.Words("Mii.Trouble.Info.TargetMiiIndex");
    const auto ends = mii.Words64("Mii.Trouble.Info.EndGameTime");
    const auto chars = mii.Blobs("Mii.CharInfoEx");
    std::array<std::optional<std::vector<std::uint32_t>>, ClothPartCount> keys, colors;
    for (std::size_t k = 0; k < ClothPartCount; ++k) {
        const std::string part = std::string("Mii.MiiMisc.ClothInfo.") + ClothParts[k];
        keys[k] = mii.Words(part + ".KeyHash");
        colors[k] = mii.Words(part + ".ColorIndex");
    }
    for (auto& r : residents) {
        const std::size_t s = r.slot;
        if (const auto y = At(year, s); y && *y > 0)
            r.birth_year = y;
        r.food.ultra_best = Raw(ultra_best, s);
        r.food.best = Raw(best, s);
        if (const auto three = Group<3>(ranked, s))
            r.food.ranked = std::array{std::uint32_t((*three)[0]), std::uint32_t((*three)[1]),
                                       std::uint32_t((*three)[2])};
        r.food.worst = Raw(worst, s);
        r.food.ultra_worst = Raw(ultra_worst, s);
        // Bit n of the resident's element, low bit first, is the food of TemporaryId n.
        if (given && s < given->size() && !(*given)[s].empty()) {
            const auto& bytes = (*given)[s];
            auto& bits = r.given_food.emplace(bytes.size() * 8);
            for (std::size_t i = 0; i < bits.size(); ++i)
                bits[i] = (bytes[i / 8] >> (i % 8) & 1) != 0;
        }
        if (const auto f = At(fullness, s); f && *f >= 0 && *f <= 100)
            r.fullness = f;
        if (std::ranges::all_of(keys, [&](const auto& v) { return v && s < v->size(); })) {
            auto& worn = r.outfit.emplace();
            for (std::size_t k = 0; k < ClothPartCount; ++k) {
                if ((*keys[k])[s] != 0)
                    worn.push_back({ClothPart(k), (*keys[k])[s], At(colors[k], s)});
            }
        }
        r.trouble_targets = Group<4>(targets, s);
        if (ends && s < ends->size())
            r.trouble_end = (*ends)[s];
        // An unused slot has size 0 or a null createId (its first 16 bytes).
        if (chars && s < chars->size() && (*chars)[s].size() == CharInfoSize &&
            std::any_of((*chars)[s].begin(), (*chars)[s].begin() + 16, [](std::uint8_t b) { return b != 0; })) {
            r.char_info = (*chars)[s];
        }
    }
}

void DecodeHistory(const SaveContainer& player, Island& out) {
    const auto id = player.Words64("MiiHistory.Info.MiiHistoryId");
    const auto text = player.Words("MiiHistory.Info.DataStringId");
    const auto who = player.Words("MiiHistory.Info.MiiIndexArray");
    if (!id || !text || !who || text->size() != id->size() || who->size() != id->size() * 4)
        return;
    const auto time = player.Words64("MiiHistory.Info.Time");
    const auto kind = player.Words("MiiHistory.Info.ItemType");
    const auto item = player.Words("MiiHistory.Info.ItemRawId");
    const auto ugc = player.Words("MiiHistory.Info.UgcTextIndex");
    auto& lines = out.history.emplace();
    for (std::size_t i = 0; i < id->size(); ++i) {
        const auto n = std::int64_t((*id)[i]);
        if (n < 0)
            continue; // a free line
        lines.push_back({n, (*text)[i], *Group<4>(who, i),
                         time && i < time->size() ? std::optional{(*time)[i]} : std::nullopt,
                         Raw(kind, i), Raw(item, i), At(ugc, i)});
    }
    std::ranges::stable_sort(lines, {}, &HistoryEntry::id);
}

// RotY is stored in degrees (0, 90, 180, 270 seen); anything else is not trusted.
std::optional<std::int32_t> Degrees(const std::optional<std::vector<float>>& v, std::size_t i) {
    if (!v || i >= v->size() || !std::isfinite((*v)[i]) || std::fabs((*v)[i]) > 360.0f)
        return std::nullopt;
    return std::int32_t(std::lround((*v)[i]));
}

// Pair i links Id_a and Id_b; its two directed values are at 2i (how a sees b) and 2i + 1.
void DecodeBonds(const SaveContainer& mii, std::vector<Resident>& residents) {
    const auto a = mii.Words("Relation.Info.RelationId.Id_a");
    const auto b = mii.Words("Relation.Info.RelationId.Id_b");
    const auto social = mii.Words("Relation.Info.DirectionalInfo.BaseRelationType");
    const auto kin = mii.Words("Relation.Info.DirectionalInfo.BloodType");
    const auto meter = mii.Words("Relation.Info.DirectionalInfo.Meter");
    const auto fight = mii.Flags("Relation.Info.IsFight");
    const auto bits = mii.Words("Relation.Info.DirectionalInfo.BitFlag");
    if (!a || !b || !social || !kin || a->size() != b->size() ||
        social->size() != a->size() * 2 || kin->size() != a->size() * 2) {
        return;
    }
    for (auto& r : residents)
        r.bonds.emplace();
    const auto find = [&](std::uint32_t slot) {
        return std::ranges::find(residents, slot, &Resident::slot);
    };
    for (std::size_t i = 0; i < a->size(); ++i) {
        const auto ra = find((*a)[i]), rb = find((*b)[i]);
        if (ra == residents.end() || rb == residents.end())
            continue;
        std::optional<bool> fighting;
        if (fight && i < fight->size())
            fighting = (*fight)[i];
        const auto loves = [&](std::size_t at) -> std::optional<bool> {
            constexpr std::uint32_t OneSideLove = 2;
            return bits && bits->size() == a->size() * 2 ? std::optional{((*bits)[at] & OneSideLove) != 0} : std::nullopt;
        };
        const auto add = [&](Resident& from, const Resident& to, std::size_t at) {
            const auto k = EnumAt<Relation>(RelationHashes, kin, at).value_or(Relation::Other);
            const auto s = EnumAt<Relation>(RelationHashes, social, at).value_or(Relation::Other);
            if (k != Relation::Other || s != Relation::Other)
                from.bonds->push_back({to.slot, k, s, fighting, At(meter, at), loves(at), loves(at ^ 1)});
        };
        add(*ra, *rb, i * 2);
        add(*rb, *ra, i * 2 + 1);
    }
    // People who have met first, strongest feelings on top.
    for (auto& r : residents)
        std::ranges::stable_sort(*r.bonds, std::greater{}, [](const Bond& x) {
            return x.social == Relation::Other ? -2 : x.meter.value_or(-1);
        });
}
} // namespace

// [MII] The rule of Personality() above, for settings that come from elsewhere.
std::uint8_t PersonalityOf(const std::array<std::int32_t, 4>& v) {
    constexpr std::uint8_t Types[4][4]{{10, 11, 14, 15}, {8, 9, 12, 13}, {2, 3, 6, 7}, {0, 1, 4, 5}};
    return Types[Quadrant(v[2], v[3])][Quadrant(v[0], v[1])];
}

int FeelingRank(std::int32_t meter) {
    int rank = 0;
    for (const int from : {11, 41, 81, 120, 160, 190})
        rank += meter >= from;
    return rank;
}

Island DecodeIsland(const SaveContainer* player, const SaveContainer* mii,
                    const SaveContainer* map) {
    Island out;
    if (player) {
        out.name = player->Text("Player.IslandName");
        out.money_raw = player->UInt("Player.Money");
        out.in_euros = player->UInt("Player.Currency") == Murmur3("Euro");
        if (const auto hash = player->UInt("Player.LastRegionLanguageID")) {
            for (const char* code : {"EUfr", "EUen", "EUde", "EUes", "EUit", "EUnl", "EUpt", "EUru", "USen", "USfr",
                                     "USes", "USpt", "JPja", "KRko", "CNzh", "TWzh"}) {
                if (Murmur3(code) == *hash)
                    out.language = code;
            }
        }
        const auto year = player->UInt("DailyLog.CurrentPlayYear");
        const auto month = player->UInt("DailyLog.CurrentPlayMonth");
        const auto day = player->UInt("DailyLog.CurrentPlayDay");
        if (year && month && day && *year > 0 && *year < 10000 && *month >= 1 && *month <= 12 && *day >= 1 &&
            *day <= 31) {
            out.today = GameDate{std::int32_t(*year), std::int32_t(*month), std::int32_t(*day)};
        }
        DecodeHistory(*player, out);
    }
    if (mii) {
        if (const auto names = mii->Texts("Mii.Name.Name")) {
            const auto level = mii->Words("Mii.MiiMisc.SatisfyInfo.Level");
            const auto meter = mii->Words("Mii.MiiMisc.SatisfyInfo.Meter");
            const auto day = mii->Words("Mii.MiiMisc.BirthdayInfo.Day");
            const auto month = mii->Words("Mii.MiiMisc.BirthdayInfo.Month");
            const auto feeling = mii->Words("Mii.Feeling.Type");
            const auto trouble = mii->Words("Mii.Trouble.Info.Id");
            auto& residents = out.residents.emplace();
            for (std::size_t i = 0; i < names->size(); ++i) {
                if (!(*names)[i].empty()) // a slot with no name holds no resident
                    residents.push_back({std::uint32_t(i), (*names)[i], At(level, i), At(meter, i),
                                         BirthdayAt(day, month, i),
                                         EnumAt<Feeling>(FeelingHashes, feeling, i),
                                         Raw(trouble, i),
                                         std::nullopt, std::nullopt, false, std::nullopt});
            }
            const std::optional<std::vector<std::uint32_t>> axes[4]{
                mii->Words("Mii.CharacterParam.Gaiety"), mii->Words("Mii.CharacterParam.Activeness"),
                mii->Words("Mii.CharacterParam.Audaciousness"), mii->Words("Mii.CharacterParam.Sociability")};
            const auto pronoun = mii->Words("Mii.Name.PronounType");
            for (auto& r : residents) {
                r.personality = Personality(axes, r.slot);
                r.feminine = std::uint32_t(At(pronoun, r.slot).value_or(0)) == Murmur3("She");
            }
            DecodeBonds(*mii, residents);
            DecodeLife(*mii, residents);
        }
    }
    if (map) {
        auto floor = map->Words("MapGrid.GridX.GridZ.FloorKeyHash");
        if (floor && floor->size() == std::size_t(MapWidth) * MapHeight)
            out.floor = std::move(floor);
        const auto key = map->Words("MapObject.ActorKey");
        const auto x = map->Words("MapObject.Location.GridPosX");
        const auto y = map->Words("MapObject.Location.GridPosY");
        if (key && x && y && key->size() == x->size() && key->size() == y->size()) {
            const auto link = map->Words("MapObject.MapLink.LinkedMapId");
            const auto rot = map->Floats("MapObject.MapObjectMisc.RotY");
            // A block or a front of the player's own: one or the other, 0 without (2150 values each).
            const auto block = map->Words("MapObject.UgcObje.UgcId"), front = map->Words("MapObject.UgcExteriorId");
            const auto made = [&](std::size_t i) {
                const auto id = block && i < block->size() ? (*block)[i] : 0;
                return id != 0 ? id : front && i < front->size() ? (*front)[i] : 0;
            };
            auto& placed = out.placed.emplace();
            for (std::size_t i = 0; i < key->size(); ++i) {
                if ((*key)[i] == 0)
                    continue; // an empty slot
                const Position cell{std::int32_t((*x)[i]), std::int32_t((*y)[i])};
                out.objects.push_back(cell);
                const auto linked = At(link, i);
                placed.push_back({(*key)[i], cell, Degrees(rot, i),
                                  linked && *linked >= 0 ? linked : std::nullopt, made(i)});
            }
            // A resident names a house id; the placed object linked to that id is the house.
            const auto home = mii ? mii->Words("Mii.Location.HouseMapId") : std::nullopt;
            if (link && home && out.residents && link->size() == key->size()) {
                for (auto& r : *out.residents) {
                    const auto id = At(home, r.slot);
                    if (!id || *id < 0)
                        continue;
                    for (std::size_t i = 0; i < link->size(); ++i) {
                        if ((*key)[i] != 0 && (*link)[i] == std::uint32_t(*id)) {
                            r.house = Position{std::int32_t((*x)[i]), std::int32_t((*y)[i])};
                            break;
                        }
                    }
                }
            }
        }
    }
    return out;
}

namespace {
constexpr std::array ItemStateHashes{
    Murmur3("Lock"), Murmur3("New"), Murmur3("Arrived"), Murmur3("Opened"), Murmur3("Obtained"),
};

// Field prefixes in Player.sav, by InventoryShelf.
constexpr std::array<const char*, 7> ShelfPrefixes{
    "Player.FoodInfo",   "Player.ClothInfo.OwnInfoArray", "Player.CoordinateInfo.OwnInfoArray",
    "Player.GoodsInfo2", "Player.BuildingInfo2",          "Player.FloorInfo",
    "Player.InteriorRoomStyleInfo",
};
constexpr std::uint32_t ColorsPerSlot = 16; // Cloth and Coordinate: index = item * 16 + colour

std::optional<ItemState> StateOf(std::uint32_t hash) {
    const auto it = std::ranges::find(ItemStateHashes, hash);
    if (it == ItemStateHashes.end())
        return std::nullopt;
    return ItemState(it - ItemStateHashes.begin());
}

// A slot never unlocked and empty says nothing about the player.
bool Worth(const StockEntry& e) {
    return e.state != ItemState::Lock || e.count.value_or(0) > 0;
}
} // namespace

std::optional<std::vector<StockEntry>> ReadInventory(const SaveContainer& player, InventoryShelf shelf) {
    if (shelf == InventoryShelf::Goods || shelf == InventoryShelf::RoomStyle)
        return std::nullopt;
    const std::string prefix = ShelfPrefixes[std::size_t(shelf)];
    const auto own = player.Words(prefix + ".OwnNum");
    const auto state = player.Words(prefix + ".State");
    if (!own || !state || own->size() != state->size())
        return std::nullopt;
    const bool keyed = shelf == InventoryShelf::MapObject || shelf == InventoryShelf::MapFloor;
    const bool coloured = shelf == InventoryShelf::Cloth || shelf == InventoryShelf::Coordinate;
    const auto keys = keyed ? player.Words(prefix + ".KeyHash") : std::nullopt;
    if (keyed && (!keys || keys->size() != own->size()))
        return std::nullopt;
    const auto fresh = player.Flags(prefix + ".IsNewlyOwned");
    const auto last = player.Words64(prefix + ".LastObtainedSec");
    std::vector<StockEntry> out;
    for (std::size_t i = 0; i < own->size(); ++i) {
        if (keyed && (*keys)[i] == 0)
            continue; // an unused slot
        const auto index = std::uint32_t(i);
        StockEntry e{index,
                     keyed      ? (*keys)[i]
                     : coloured ? index / ColorsPerSlot
                                : index,
                     std::uint8_t(coloured ? index % ColorsPerSlot : 0),
                     std::int32_t((*own)[i]),
                     StateOf((*state)[i]),
                     fresh && i < fresh->size() ? std::optional<bool>{(*fresh)[i]} : std::nullopt,
                     last && i < last->size() ? std::optional{(*last)[i]} : std::nullopt};
        if (Worth(e))
            out.push_back(e);
    }
    return out;
}

std::optional<std::vector<StockEntry>> ReadNamedInventory(const SaveContainer& player, InventoryShelf shelf,
                                                          const std::vector<std::string>& names) {
    if (shelf != InventoryShelf::Goods && shelf != InventoryShelf::RoomStyle)
        return std::nullopt;
    const std::string prefix = std::string(ShelfPrefixes[std::size_t(shelf)]) + '.';
    std::vector<StockEntry> out;
    bool any = false;
    for (std::size_t i = 0; i < names.size(); ++i) {
        const std::string base = prefix + names[i];
        const auto own = player.Int(base + ".OwnNum");
        const auto state = player.UInt(base + ".State");
        if (!own && !state)
            continue; // a name this save does not know
        any = true;
        StockEntry e{std::uint32_t(i), std::uint32_t(i), 0, own,
                     state ? StateOf(*state) : std::nullopt, player.Bool(base + ".IsNewlyOwned"),
                     player.UInt64(base + ".LastObtainedSec")};
        if (Worth(e))
            out.push_back(e);
    }
    if (!any)
        return std::nullopt;
    return out;
}

std::optional<Picture> RenderTerrainDebug(const Island& island, std::uint32_t cell_px,
                                          const Position* highlight) {
    if (!island.floor || cell_px == 0 || cell_px > 16)
        return std::nullopt;
    Picture pic{MapWidth * cell_px, MapHeight * cell_px, {}};
    pic.rgba.resize(std::size_t(pic.width) * pic.height * 4);
    const auto fill = [&](std::uint32_t x, std::uint32_t y, std::uint32_t inset, std::uint32_t rgb) {
        for (std::uint32_t py = y * cell_px + inset; py < (y + 1) * cell_px - inset; ++py) {
            for (std::uint32_t px = x * cell_px + inset; px < (x + 1) * cell_px - inset; ++px) {
                auto* p = &pic.rgba[(std::size_t(py) * pic.width + px) * 4];
                p[0] = std::uint8_t(rgb >> 16);
                p[1] = std::uint8_t(rgb >> 8);
                p[2] = std::uint8_t(rgb);
                p[3] = 0xff;
            }
        }
    };
    for (std::uint32_t x = 0; x < MapWidth; ++x) {
        for (std::uint32_t y = 0; y < MapHeight; ++y)
            fill(x, y, 0, ColourOf((*island.floor)[std::size_t(x) * MapHeight + y]));
    }
    for (const auto& o : island.objects) {
        if (o.x >= 0 && o.y >= 0 && o.x < std::int32_t(MapWidth) && o.y < std::int32_t(MapHeight))
            fill(std::uint32_t(o.x), std::uint32_t(o.y), cell_px / 4, ObjectColour);
    }
    if (highlight) {
        for (std::int32_t dx = -1; dx <= 1; ++dx) {
            for (std::int32_t dy = -1; dy <= 1; ++dy) {
                const auto x = highlight->x + dx, y = highlight->y + dy;
                if (x >= 0 && y >= 0 && x < std::int32_t(MapWidth) && y < std::int32_t(MapHeight))
                    fill(std::uint32_t(x), std::uint32_t(y), 0, HighlightColour);
            }
        }
    }
    return pic;
}

} // namespace tlc
