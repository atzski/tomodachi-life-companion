// SPDX-License-Identifier: GPL-3.0-or-later
#include "catalog.h"

#include <algorithm>
#include <cstdio>
#include <memory>

#include "byml.h"
#include "save_container.h"
#include "zstd_decode.h"

namespace tlc {
namespace {

constexpr std::size_t MaxFile = 64 * 1024 * 1024;

// "Work/Data/FoodParam/Abc.data__food__Param.gyml" -> "Abc": the row name the game hashes.
std::string_view RowName(std::string_view row) {
    const auto slash = row.rfind('/');
    if (slash != std::string_view::npos)
        row.remove_prefix(slash + 1);
    return row.substr(0, row.find('.'));
}

// Third line of the game's own version file: the number its archives carry ("100" for 1.0.0).
std::string ProductNumber(const CatalogReader& read) {
    const auto file = read("System/RegionLangMask.txt");
    if (!file)
        return {};
    const std::string text{file->begin(), file->end()};
    std::size_t at = 0;
    for (int line = 0; line < 2; ++line) {
        at = text.find('\n', at);
        if (at == std::string::npos)
            return {};
        ++at;
    }
    const auto end = std::min(text.find_first_not_of("0123456789", at), text.size());
    return end - at <= 6 ? text.substr(at, end - at) : std::string{};
}

// A file packed with zstd: the update's own number first, then 1.0.0, then the game without its update.
std::optional<ByteVector> Unpacked(const CatalogReader& read, const std::string& number, const std::string& head,
                                   const std::string& tail) {
    std::vector<std::string> paths;
    if (!number.empty() && number != "100")
        paths.push_back(head + ".Product." + number + tail);
    paths.push_back(head + ".Product.100" + tail);
    paths.push_back("base:" + paths.back());
    for (const auto& path : paths) {
        const auto packed = read(path);
        if (auto plain = packed ? ZstdDecode(*packed, MaxFile) : std::nullopt)
            return plain;
    }
    return std::nullopt;
}

// One RSDB table: a BYML array of dictionaries, one per row. Not movable: rows point into it.
class Table {
public:
    Table(const CatalogReader& read, const std::string& number, const std::string& name) {
        bytes_ = Unpacked(read, number, "RSDB/" + name, ".rstbl.byml.zs");
        if (bytes_)
            doc_ = Byml::Parse(*bytes_);
        if (doc_ && doc_->Root().kind() == Byml::Kind::Array)
            root_ = doc_->Root();
    }
    Table(const Table&) = delete;
    Table& operator=(const Table&) = delete;

    bool Ok() const { return root_.Valid(); }
    std::size_t Size() const { return root_.Size(); }
    Byml::Node Row(std::size_t i) const { return root_.At(i); }

private:
    std::optional<ByteVector> bytes_;
    std::optional<Byml> doc_;
    Byml::Node root_;
};

std::optional<std::string> Text(const Byml::Node& row, std::string_view key) {
    const auto v = row.Get(key).String();
    return v ? std::optional{std::string(*v)} : std::nullopt;
}

std::optional<std::int32_t> Number(const Byml::Node& row, std::string_view key) {
    const auto v = row.Get(key).Integer();
    return v && *v >= INT32_MIN && *v <= INT32_MAX ? std::optional{std::int32_t(*v)} : std::nullopt;
}

// Hash columns are unsigned; a stored 0 means "none" in every table read here.
std::optional<std::uint32_t> Hash(const Byml::Node& row, std::string_view key) {
    const auto v = row.Get(key).Integer();
    return v && *v > 0 && *v <= INT64_C(0xFFFFFFFF) ? std::optional{std::uint32_t(*v)} : std::nullopt;
}

std::optional<std::uint32_t> Index(const Byml::Node& row, std::string_view key) {
    const auto v = Number(row, key);
    return v && *v >= 0 ? std::optional{std::uint32_t(*v)} : std::nullopt; // -1: no save slot
}

std::optional<std::string> RowNameOf(const Byml::Node& row) {
    const auto v = row.Get("__RowId").String();
    return v ? std::optional{std::string(RowName(*v))} : std::nullopt;
}

// Rows by Murmur3 of their row name (Price, Name, MapEditSetting...).
std::unordered_map<std::uint32_t, Byml::Node> ByRowName(const Table& t) {
    std::unordered_map<std::uint32_t, Byml::Node> out;
    for (std::size_t i = 0; i < t.Size(); ++i) {
        const auto row = t.Row(i);
        if (const auto name = RowNameOf(row))
            out.emplace(Murmur3(*name), row);
    }
    return out;
}

// The words of one language: ReplaceMsg files of the Mals archive, read once each.
class Words {
public:
    Words(const CatalogReader& read, const std::string& number, const std::string& language) {
        if (language.size() == 4 && std::all_of(language.begin(), language.end(), [](char c) {
                return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z');
            }))
            archive_ = Unpacked(read, number, "Mals/" + language, ".sarc.zs");
        read_aloud_ = language == "JPja";
    }
    bool Ok() const { return archive_.has_value(); }

    // The name, and in Japanese how it is read.
    void Name(CatalogItem& item, const std::string& file, const std::string& label) {
        item.name = Get(file, label);
        if (!read_aloud_ || !item.name)
            return;
        auto found = readings_.find(file);
        if (found == readings_.end())
            found = readings_.emplace(file, MsbtTexts(SarcFile(*archive_, "ReplaceMsg/" + file + ".msbt"), true)).first;
        if (const auto text = found->second.find(label); text != found->second.end())
            item.reading = text->second;
    }
    std::optional<std::string> Get(const std::string& file, const std::string& label) {
        if (!archive_)
            return std::nullopt;
        auto found = files_.find(file);
        if (found == files_.end())
            found = files_.emplace(file, MsbtTexts(SarcFile(*archive_, "ReplaceMsg/" + file + ".msbt"))).first;
        const auto text = found->second.find(label);
        return text == found->second.end() ? std::nullopt : std::optional{text->second};
    }

private:
    std::optional<ByteVector> archive_;
    std::unordered_map<std::string, Messages> files_;
    std::unordered_map<std::string, Messages> readings_;
    bool read_aloud_ = false;
};

// Name table: ActotNameMstxtType is Murmur3 of the text file's name (measured: 2710390094 =
// "MapObjectFacility_Name", 3524344894 = "MapObjectObj_Name"); its caption file swaps _Name for
// _Caption and prefixes the label with "Caption_".
constexpr const char* NameFiles[]{"MapObjectObj_Name", "MapObjectFacility_Name", "Ground_Name",
                                  "RoomStyleVariation_Name"};

void NameFromTable(CatalogItem& item, const Byml::Node* row, Words& words) {
    if (!row)
        return;
    const auto type = Hash(*row, "ActotNameMstxtType");
    const auto label = Text(*row, "MstxtLabel");
    if (!type || !label)
        return;
    for (const std::string file : NameFiles) {
        if (Murmur3(file) != *type)
            continue;
        words.Name(item, file, *label);
        item.caption = words.Get(file.substr(0, file.size() - 5) + "_Caption", "Caption_" + *label);
    }
}

const Byml::Node* RowOf(const std::unordered_map<std::uint32_t, Byml::Node>& rows, std::uint32_t hash) {
    const auto found = rows.find(hash);
    return found == rows.end() ? nullptr : &found->second;
}

// The actor's own row, else the one of the actor it is a colour variant of (Actor.ParentActorHash:
// 1397 of the 1452 "_NN" actors point to the name without "_NN", the others to nothing).
const Byml::Node* OwnOrParent(const std::unordered_map<std::uint32_t, Byml::Node>& rows, const CatalogItem& item) {
    if (const auto* row = RowOf(rows, item.hash))
        return row;
    return item.parent ? RowOf(rows, *item.parent) : nullptr;
}

// The nine cells of ActorOnGridRegionSetting, in footprint bit order.
constexpr const char* RegionCells[9]{"NorthWest_XM1ZM1", "North_X0ZM1", "NorthEast_XP1ZM1",
                                     "West_XM1Z0",       "Center_X0Z0", "East_XP1Z0",
                                     "SouthWest_XM1ZP1", "South_X0ZP1", "SouthEast_XP1ZP1"};

// Column prefixes of CoordinateClothInfo, which are also the values of Cloth.Type.
constexpr const char* PieceTypes[]{"Headwear", "Tops", "Topslong", "BottomsA", "BottomsB", "Accessory", "Shoes", "All"};

// "Work/Model/House/OneRoom/output/OneRoom.fmdb" -> file OneRoom, model OneRoom: the folder above
// "output" is the BFRES (all 1201 filled rows). Some rows are empty: no model of their own.
std::optional<ModelRef> ModelOf(const Byml::Node* row) {
    const auto path = row ? row->Get("Fmdb").String() : std::nullopt;
    constexpr std::string_view Middle = "/output/", Tail = ".fmdb";
    if (!path || !path->ends_with(Tail))
        return std::nullopt;
    const auto middle = path->rfind(Middle);
    if (middle == path->npos)
        return std::nullopt;
    auto file = path->substr(0, middle), fmdl = path->substr(middle + Middle.size());
    file.remove_prefix(file.rfind('/') + 1); // npos + 1 is 0
    fmdl.remove_suffix(Tail.size());
    if (file.empty() || fmdl.empty())
        return std::nullopt;
    return ModelRef{std::string(file), std::string(fmdl)};
}

// "Work/Component/X/Y.gyml" in a table is "Component/X/Y.bgyml" in the actor's archive.
std::string PackedName(const Byml::Node& actor, std::string_view component) {
    const auto path = actor.Get("ComponentsKey").Get(component).String();
    constexpr std::string_view Head = "Work/", Tail = ".gyml";
    if (!path || !path->starts_with(Head) || !path->ends_with(Tail) || path->size() <= Head.size() + Tail.size())
        return {};
    return std::string(path->substr(Head.size(), path->size() - Head.size() - Tail.size())) + ".bgyml";
}

// The parameters of one file, packed or not. Keeps the bytes its nodes point into.
struct Parameters {
    ByteVector bytes;
    std::optional<Byml> doc;
    explicit Parameters(std::optional<ByteVector> file) : bytes{file ? std::move(*file) : ByteVector{}} {
        doc = Byml::Parse(bytes);
    }
    Parameters(const Parameters&) = delete;
    Byml::Node Root() const { return doc ? doc->Root() : Byml::Node{}; }
};

CatalogItem NewItem(Shelf shelf, const std::string& key) {
    CatalogItem item;
    item.shelf = shelf;
    item.key = key;
    item.hash = Murmur3(key);
    return item;
}

std::string TwoDigits(unsigned v) {
    char text[16];
    std::snprintf(text, sizeof text, "%02u", v);
    return text;
}

} // namespace

void Catalog::Add(CatalogItem item) {
    const std::size_t at = items_.size();
    by_hash_.emplace(Key(item.shelf, item.hash), at);
    if (item.save_index)
        by_index_.emplace(Key(item.shelf, *item.save_index), at);
    items_.push_back(std::move(item));
}

std::size_t Catalog::Bytes() const {
    const auto text = [](const std::string& s) { return s.capacity() > std::string{}.capacity() ? s.capacity() : 0; };
    std::size_t out = items_.capacity() * sizeof(CatalogItem) + history_.capacity() * sizeof(HistoryKind) +
                      (by_hash_.size() + by_index_.size() + history_by_hash_.size()) * 32 + sub_actors_.size() * 48;
    for (const auto& i : items_) {
        for (const auto* s : {&i.key, &i.icon, &i.parts_file, &i.colors_file, &i.albedo, &i.edge})
            out += text(*s);
        for (const auto* s : {&i.name, &i.plural, &i.caption})
            out += *s ? text(**s) : 0;
        out += i.pieces.capacity() * sizeof(OutfitPiece);
    }
    return out;
}

const CatalogItem* Catalog::Find(Shelf shelf, std::uint32_t hash) const {
    const auto found = by_hash_.find(Key(shelf, hash));
    return found == by_hash_.end() ? nullptr : &items_[found->second];
}

const CatalogItem* Catalog::Find(Shelf shelf, std::string_view key) const {
    const auto* item = Find(shelf, Murmur3(key));
    return item && item->key == key ? item : nullptr;
}

const CatalogItem* Catalog::AtSaveIndex(Shelf shelf, std::uint32_t index) const {
    const auto found = by_index_.find(Key(shelf, index));
    return found == by_index_.end() ? nullptr : &items_[found->second];
}

const SubActor* Catalog::FindSubActor(std::uint32_t hash) const {
    const auto found = sub_actors_.find(hash);
    return found == sub_actors_.end() ? nullptr : &found->second;
}

const HistoryKind* Catalog::FindHistory(std::uint32_t hash) const {
    const auto found = history_by_hash_.find(hash);
    return found == history_by_hash_.end() ? nullptr : &history_[found->second];
}

std::optional<Catalog> Catalog::Load(const CatalogReader& read, const std::string& language) {
    Catalog out;
    const std::string number = ProductNumber(read);

    // Texts: the player's language; Mals has 13 languages, the save can name 15 (USpt, EUru...).
    std::unique_ptr<Words> words;
    for (const std::string& code : {language, std::string(language.rfind("EU", 0) == 0 ? "EUen" : "USen")}) {
        words = std::make_unique<Words>(read, number, code);
        if (words->Ok()) {
            out.language_ = code;
            break;
        }
    }

    const Table price_table(read, number, "Price");
    const auto prices = ByRowName(price_table);
    const auto price_of = [&](const Byml::Node* row) { return row ? Number(*row, "Price") : std::nullopt; };

    // Foods: key FoodParam.Name, save slot TemporaryId, icon Food%03d of TextureId (465/465 each).
    const Table food(read, number, "FoodParam");
    out.has_[std::size_t(Shelf::Food)] = food.Ok();
    for (std::size_t i = 0; i < food.Size(); ++i) {
        const auto row = food.Row(i);
        auto key = Text(row, "Name");
        if (!key || key->empty())
            continue;
        auto item = NewItem(Shelf::Food, *key);
        item.save_index = Index(row, "TemporaryId");
        item.kind = Hash(row, "Type");
        item.price = Number(row, "Price");
        if (const auto texture = Index(row, "TextureId")) {
            char stem[24];
            std::snprintf(stem, sizeof stem, "Food%03u", unsigned(*texture));
            item.icon = stem;
        }
        words->Name(item, "Food_Name", *key);
        item.plural = words->Get("Food_NamePlural", *key + "_Plural");
        item.caption = words->Get("Food_Caption", "Caption_" + *key);
        out.Add(std::move(item));
    }

    // Clothes: key = row name (Cloth.KeyHash = Murmur3 of it, 1087/1087), slot ClothIndex,
    // name in Cloth<Type>_Name, price Price[PriceKey], icon <row>_<colour>. No caption exists.
    const Table cloth(read, number, "Cloth");
    out.has_[std::size_t(Shelf::Cloth)] = cloth.Ok();
    for (std::size_t i = 0; i < cloth.Size(); ++i) {
        const auto row = cloth.Row(i);
        auto key = Text(row, "__RowId");
        if (!key || key->empty())
            continue;
        auto item = NewItem(Shelf::Cloth, *key);
        item.save_index = Index(row, "ClothIndex");
        if (const auto type = Text(row, "Type")) {
            item.kind = Murmur3(*type);
            words->Name(item, "Cloth" + *type + "_Name", *key);
        }
        if (const auto price = Text(row, "PriceKey"))
            item.price = price_of(RowOf(prices, Murmur3(*price)));
        item.icon = *key;
        item.by_color = true;
        out.Add(std::move(item));
    }

    // Outfits: the save hashes the short name "CoordinateNNNN" and indexes by SaveIndex, which
    // differs from NNNN on 24 rows: name and icon always come from the row name.
    const Table outfit(read, number, "Coordinate");
    const Table outfit_info(read, number, "CoordinateClothInfo");
    std::unordered_map<std::uint32_t, Byml::Node> infos; // __RowId is itself a hash here
    for (std::size_t i = 0; i < outfit_info.Size(); ++i) {
        const auto row = outfit_info.Row(i);
        if (const auto id = Hash(row, "__RowId"))
            infos.emplace(*id, row);
    }
    out.has_[std::size_t(Shelf::Coordinate)] = outfit.Ok();
    for (std::size_t i = 0; i < outfit.Size(); ++i) {
        const auto row = outfit.Row(i);
        const auto key = RowNameOf(row);
        if (!key || key->empty())
            continue;
        auto item = NewItem(Shelf::Coordinate, *key);
        item.save_index = Index(row, "SaveIndex");
        words->Name(item, "Coordinate_Name", *key);
        item.icon = *key;
        item.by_color = true;
        const auto ref = Hash(row.Get("ComponentsHash"), "CoordinateClothInfoRef");
        if (const auto* info = ref ? RowOf(infos, *ref) : nullptr) {
            const auto colors = info->Get("Color");
            if (colors.kind() == Byml::Kind::Array)
                item.variants = std::uint32_t(colors.Size());
            for (const std::string type : PieceTypes) {
                const auto cloth_hash = Hash(*info, type + "Hash");
                if (!cloth_hash)
                    continue;
                OutfitPiece piece{*cloth_hash, Murmur3(type), {}};
                for (std::size_t v = 0; v < colors.Size(); ++v) {
                    const auto color = Number(colors.At(v), type);
                    if (!color || *color < 0 || *color > 255)
                        break; // a variant without this colour: the list stops being usable
                    piece.colors.push_back(std::uint8_t(*color));
                }
                item.pieces.push_back(std::move(piece));
            }
        }
        out.Add(std::move(item));
    }

    // Treasures: key GoodsParam.Name, icon IconName (263/263), names in Goods_* files.
    const Table goods(read, number, "GoodsParam");
    out.has_[std::size_t(Shelf::Goods)] = goods.Ok();
    for (std::size_t i = 0; i < goods.Size(); ++i) {
        const auto row = goods.Row(i);
        auto key = Text(row, "Name");
        if (!key || key->empty())
            continue;
        auto item = NewItem(Shelf::Goods, *key);
        item.kind = Hash(row, "Attribute");
        item.price = Number(row, "BuyingPrice");
        item.resale = Number(row, "SellingPrice");
        item.icon = Text(row, "IconName").value_or("");
        words->Name(item, "Goods_Name", *key);
        item.plural = words->Get("Goods_NamePlural", *key + "_Plural");
        item.caption = words->Get("Goods_Caption", "Caption_" + *key);
        out.Add(std::move(item));
    }

    const Table name_table(read, number, "Name");
    const auto names = ByRowName(name_table);

    // Outdoor objects: Actor rows of a "MapObject_*" category (all 385 keys of the save's
    // BuildingInfo2 and all 173 placed objects). Icon: the actor's own name (377 of the 385).
    const Table actors(read, number, "Actor");
    const Table edit(read, number, "MapEditSetting");
    const Table regions(read, number, "ActorOnGridRegionSetting");
    const auto edits = ByRowName(edit);
    std::unordered_map<std::uint32_t, std::uint16_t> region_cells;
    for (std::size_t i = 0; i < regions.Size(); ++i) {
        const auto row = regions.Row(i);
        const auto name = RowNameOf(row);
        if (!name)
            continue;
        std::uint16_t cells = 0;
        bool complete = true;
        for (int c = 0; c < 9; ++c) {
            const auto on = row.Get(RegionCells[c]).Bool();
            complete = complete && on.has_value();
            cells |= std::uint16_t((on.value_or(false) ? 1u : 0u) << c);
        }
        if (complete)
            region_cells.emplace(Murmur3(*name), cells);
    }
    const Table models(read, number, "ModelInfo");
    const auto model_rows = ByRowName(models);
    out.has_[std::size_t(Shelf::MapObject)] = actors.Ok();
    for (std::size_t i = 0; i < actors.Size(); ++i) {
        const auto row = actors.Row(i);
        const auto key = Text(row, "Key");
        const auto category = Text(row, "Category");
        if (!key || key->empty() || !category || category->rfind("MapObject_", 0) != 0)
            continue;
        auto item = NewItem(Shelf::MapObject, *key);
        item.kind = Murmur3(*category);
        item.parent = Hash(row, "ParentActorHash");
        NameFromTable(item, OwnOrParent(names, item), *words);
        item.price = price_of(OwnOrParent(prices, item));
        if (const auto* setting = OwnOrParent(edits, item)) {
            const auto region = Hash(*setting, "ActorOnGridRegionHash");
            const auto found = region ? region_cells.find(*region) : region_cells.end();
            if (found != region_cells.end())
                item.footprint = found->second;
        }
        item.model = ModelOf(OwnOrParent(model_rows, item));
        // The blocks and fronts of the player's own ("ObjUgc01_00") share rows of another name
        // ("Ugc01_00Common"), which only their components tell.
        if (!item.model && category->starts_with("MapObject_Ugc_"))
            if (const auto ref = row.Get("ComponentsKey").Get("ModelInfoRef").String())
                item.model = ModelOf(RowOf(model_rows, Murmur3(RowName(*ref))));
        item.parts_file = PackedName(row, "MapObjectSubActorRef");
        item.colors_file = PackedName(row, "OuterHouseChangeColorSettingRef");
        item.icon = *key;
        out.Add(std::move(item));
    }

    const Table sub_actors(read, number, "SubActorSet");
    for (std::size_t i = 0; i < sub_actors.Size(); ++i) {
        const auto row = sub_actors.Row(i);
        const auto name = RowNameOf(row);
        const auto actor = Hash(row, "ActorHash");
        if (!name || !actor)
            continue;
        SubActor part;
        part.actor = *actor;
        const auto at = row.Get("FreePosition");
        const auto x = at.Get("X").Float(), y = at.Get("Y").Float(), z = at.Get("Z").Float();
        const auto turn = row.Get("FreeDirection").Float();
        part.fixed = Hash(row, "Type") == Murmur3("Free") && x && y && z && turn;
        if (part.fixed) {
            part.x = *x;
            part.y = *y;
            part.z = *z;
            part.turn = *turn;
        }
        part.hidden = row.Get("InitInvisible").Bool().value_or(false) || row.Get("NoCreateActor").Bool().value_or(false);
        out.sub_actors_.emplace(Murmur3(*name), part);
    }

    // Floors: FloorModel rows (39); the save's FloorKeyHash is Murmur3 of the row name.
    // Names through the Name table, icon Floor_<name> (36 of 39 exist).
    const Table floors(read, number, "FloorModel");
    out.has_[std::size_t(Shelf::MapFloor)] = floors.Ok();
    for (std::size_t i = 0; i < floors.Size(); ++i) {
        const auto row = floors.Row(i);
        const auto key = RowNameOf(row);
        if (!key || key->empty())
            continue;
        auto item = NewItem(Shelf::MapFloor, *key);
        item.road = row.Get("IsRoad").Bool();
        item.lowland = row.Get("IsLowland").Bool();
        item.priority = Number(row, "Priority");
        item.albedo = Text(row, "AlbedoTextureName").value_or("");
        // Edge00_Line_Msk, Edge00_Corner_Msk, Edge00_LShape_Msk -> "Edge00" (the 39 rows of 1.0.0).
        const auto line = Text(row, "EdgeLineMaskTextureName").value_or("");
        if (constexpr std::string_view tail = "_Line_Msk"; line.size() > tail.size() && line.ends_with(tail)) {
            const auto prefix = line.substr(0, line.size() - tail.size());
            if (Text(row, "EdgeCornerMaskTextureName") == prefix + "_Corner_Msk" &&
                Text(row, "EdgeLShapeMaskTextureName") == prefix + "_LShape_Msk")
                item.edge = prefix;
        }
        NameFromTable(item, RowOf(names, item.hash), *words);
        item.icon = "Floor_" + *key;
        out.Add(std::move(item));
    }

    // Room styles: 272 of the 273 belong to a RoomStyleVariationGroup, whose NameRef and PriceRef
    // give their name and price (Variation[].RoomStyleHash = Murmur3 of the style's row name).
    const Table rooms(read, number, "RoomStyleParam");
    const Table groups(read, number, "RoomStyleVariationGroup");
    const Table group_data(read, number, "RoomStyleVariationGroupData");
    const auto group_rows = ByRowName(group_data);
    std::unordered_map<std::uint32_t, Byml::Node> group_of; // style hash -> group row
    for (std::size_t i = 0; i < groups.Size(); ++i) {
        const auto group = groups.Row(i);
        const auto ref = group.Get("ComponentsKey").Get("RoomStyleVariationGroupDataRef").String();
        const auto* data = ref ? RowOf(group_rows, Murmur3(RowName(*ref))) : nullptr;
        const auto list = data ? data->Get("Variation") : Byml::Node{};
        for (std::size_t v = 0; v < list.Size(); ++v) {
            if (const auto style = Hash(list.At(v), "RoomStyleHash"))
                group_of.emplace(*style, group);
        }
    }
    const auto component = [](const Byml::Node& group, std::string_view ref) {
        const auto path = group.Get("ComponentsKey").Get(ref).String();
        return path ? std::optional{Murmur3(RowName(*path))} : std::nullopt;
    };
    out.has_[std::size_t(Shelf::RoomStyle)] = rooms.Ok();
    for (std::size_t i = 0; i < rooms.Size(); ++i) {
        const auto row = rooms.Row(i);
        const auto key = RowNameOf(row);
        if (!key || key->empty())
            continue;
        auto item = NewItem(Shelf::RoomStyle, *key);
        if (const auto category = Text(row, "Category"))
            item.kind = Murmur3(*category);
        const Byml::Node* name_row = RowOf(names, item.hash);
        const Byml::Node* price_row = RowOf(prices, item.hash);
        if (const auto* group = RowOf(group_of, item.hash)) {
            const auto name_ref = component(*group, "NameRef");
            const auto price_ref = component(*group, "PriceRef");
            if (!name_row && name_ref)
                name_row = RowOf(names, *name_ref);
            if (!price_row && price_ref)
                price_row = RowOf(prices, *price_ref);
        }
        NameFromTable(item, name_row, *words);
        item.price = price_of(price_row);
        item.icon = "Room_Style_" + *key;
        out.Add(std::move(item));
    }

    // History: the save's DataStringId is Murmur3 of a MiiHistoryParam row name (or an integer
    // id of TroubleParam / InvitingDemo, not read here).
    const Table history(read, number, "MiiHistoryParam");
    out.has_history_ = history.Ok();
    for (std::size_t i = 0; i < history.Size(); ++i) {
        const auto row = history.Row(i);
        const auto key = RowNameOf(row);
        if (!key || key->empty())
            continue;
        const std::uint32_t hash = Murmur3(*key);
        out.history_by_hash_.emplace(hash, out.history_.size());
        out.history_.push_back({*key, hash, Text(row, "MsgLabelPrefix"), Number(row, "MiiNum")});
    }

    bool any = out.has_history_;
    for (const bool has : out.has_)
        any = any || has;
    if (!any)
        return std::nullopt;
    return out;
}

std::optional<TypeColor> TypeColorOf(std::uint32_t cloth, std::optional<std::uint8_t> personality) {
    // ClothModelParam.IsEnableCharacterColor: these four and no other; Coordinate0000 is made of them.
    constexpr std::array<std::uint32_t, 5> Default{Murmur3("Coordinate0000"), Murmur3("ClothTopsTshirtLongDefault"),
                                                   Murmur3("ClothBottomsPantsLongDefault"), Murmur3("ClothSocksDefault"),
                                                   Murmur3("ClothShoesStandardDefault")};
    if (std::ranges::find(Default, cloth) == Default.end())
        return std::nullopt;
    // By Resident::personality. Read on the pictures themselves, each beside the colour of the type on the sheet; the
    // icons are in the order of the game's grid of types (docs/DATA_MODELS.md).
    constexpr std::array<TypeColor, 16> Of{{{13, 2}, {14, 4}, {9, 1}, {10, 3}, {15, 6}, {16, 8}, {11, 5}, {12, 7},
                                            {5, 10}, {6, 12}, {1, 9}, {2, 11}, {7, 14}, {8, 16}, {3, 13}, {4, 15}}};
    return personality && *personality < Of.size() ? Of[*personality] : TypeColor{0, 0};
}

std::optional<std::string> IconPath(const CatalogItem& item, std::optional<std::uint8_t> color) {
    if (item.icon.empty() || (item.by_color && (!color || *color > 99)))
        return std::nullopt;
    return "Icon/" + item.icon + (item.by_color ? "_" + TwoDigits(*color) : std::string{}) + ".bntx.zs";
}

std::string LargeIcon(const std::string& path) {
    constexpr std::string_view End = ".bntx.zs";
    return path.ends_with(End) ? path.substr(0, path.size() - End.size()) + "_Large" + std::string{End} : "";
}

const CatalogItem* MapObjectOf(const Catalog& catalog, const std::string& path) {
    for (const auto& item : catalog.Items())
        if (item.shelf == Shelf::MapObject && IconPath(item) == path)
            return &item;
    return nullptr;
}

std::optional<ActorParts> PartsOf(const CatalogReader& read, const Catalog& catalog, const CatalogItem& item) {
    if (item.parts_file.empty() && item.colors_file.empty())
        return std::nullopt;
    const auto packed = read("Pack/Actor/" + item.key + ".pack.zs");
    const auto archive = packed ? ZstdDecode(*packed, MaxFile) : std::nullopt;
    if (!archive)
        return std::nullopt;
    const auto file = [&](const std::string& name) {
        const auto bytes = name.empty() ? ByteView{} : SarcFile(*archive, name);
        return ByteVector(bytes.begin(), bytes.end()); // a copy: BYML offsets of 4 bytes, whatever the archive's
    };
    const Parameters parts{file(item.parts_file)}, colors{file(item.colors_file)};
    if (!parts.doc && !colors.doc)
        return std::nullopt;
    ActorParts out;
    const auto list = parts.Root().Get("SubActorInfoHash");
    for (std::size_t i = 0; i < list.Size(); ++i) {
        const auto hash = list.At(i).Integer();
        if (hash && *hash > 0 && *hash <= INT64_C(0xFFFFFFFF))
            if (const auto* part = catalog.FindSubActor(std::uint32_t(*hash)))
                out.parts.push_back(*part);
    }
    // The personalities in the order of Resident::personality (docs/DESIGN_SYSTEM.md), by the game's names.
    static constexpr std::string_view Types[16]{
        "fuwafuwa", "nikoniko", "honwaka", "mattari", "kirakira", "gangan",   "waiwai",   "meramera",
        "mojimoji", "kicchiri", "sin",     "jikkuri", "tekipaki", "baribari", "sabasaba", "bassari"};
    const auto root = colors.Root();
    constexpr std::string_view Head = "Hilight_"; // the game's spelling
    for (std::size_t i = 0; i < root.Size(); ++i) {
        const auto key = root.KeyAt(i);
        if (!key || key->size() < Head.size() + 4 || !key->starts_with(Head) || (*key)[Head.size() + 2] != '_')
            continue;
        const int tens = (*key)[Head.size()] - '0', ones = (*key)[Head.size() + 1] - '0';
        std::string type{key->substr(Head.size() + 3)};
        std::transform(type.begin(), type.end(), type.begin(),
                       [](char c) { return c >= 'A' && c <= 'Z' ? char(c + 32) : c; }); // "GanGan"
        const auto found = std::find(std::begin(Types), std::end(Types), type);
        if (tens >= 0 && tens <= 9 && ones >= 0 && ones <= 9 && tens * 10 + ones < 16 && found != std::end(Types))
            out.color_row[std::size_t(found - std::begin(Types))] = std::uint8_t(tens * 10 + ones);
    }
    return out;
}

MapStyle LoadMapStyle(const CatalogReader& read) {
    MapStyle out;
    const Parameters cliff{read("Parameter/GfxCliffSystem/System.gfx__CliffSystemParam.bgyml")};
    const auto models = cliff.Root().Get("CliffModel");
    for (std::size_t i = 0; i < models.Size(); ++i) {
        const auto row = models.At(i);
        if (const auto file = Text(row, "ModelName"))
            out.cliffs.push_back({*file, Number(row, "VariationAnimFrame").value_or(0), row.Get("Ratio").Float()});
    }
    const Parameters ground{read("Parameter/GfxGroundSystem/System.gfx__GroundSystemParam.bgyml")};
    const auto root = ground.Root();
    out.curb_file = Text(root, "CurbModelResName").value_or("");
    out.ground_repeat = root.Get("GridUVScale").Float();
    out.ground_turn = root.Get("GridUVRotate").Float();
    return out;
}

std::optional<ByteVector> ReadTable(const CatalogReader& read, const std::string& name) {
    return Unpacked(read, ProductNumber(read), "RSDB/" + name, ".rstbl.byml.zs");
}

} // namespace tlc
