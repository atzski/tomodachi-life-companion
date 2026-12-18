// SPDX-License-Identifier: GPL-3.0-or-later
// What the game's own tables say about every thing a save can name: foods, clothes, outfits,
// treasures, outdoor objects, floors, room styles, history entries. Built from the player's RomFS
// (RSDB tables, Mals texts), never shipped. Each rule was measured on the base RomFS (1.0.0): see
// the comments in catalog.cpp. Slow (several MB read and unpacked): never call Load() from sample
// or tick.
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "game_files.h"

namespace tlc {

// Whole file of the game's RomFS, nullopt when it cannot be read (same shape as RomReader).
using CatalogReader = std::function<std::optional<ByteVector>(const std::string& path)>;

// The game's own inventory categories (Menu_Item_00).
enum class Shelf : std::uint8_t { Food, Cloth, Coordinate, Goods, MapObject, MapFloor, RoomStyle };
inline constexpr std::size_t ShelfCount = 7;

// One piece of a full outfit, and its colour in each of the outfit's colour variants.
struct OutfitPiece {
    std::uint32_t cloth; // Murmur3 of the Cloth row = Cloth.KeyHash
    std::uint32_t type;  // Murmur3 of the piece's Cloth type ("Tops", "Shoes"...)
    std::vector<std::uint8_t> colors; // CoordinateClothInfo.Color[variant]; meaning probable
};

// A 3D model of the game: Model/<file>.bfres.zs, and the name of the model inside it.
struct ModelRef {
    std::string file, fmdl;
    std::string Path() const { return "Model/" + file + ".bfres.zs"; }
};

struct CatalogItem {
    Shelf shelf = Shelf::Food;
    std::string key;        // the name the save hashes: FoodParam.Name, Cloth row, "CoordinateNNNN", actor...
    std::uint32_t hash = 0; // Murmur3(key)
    // Index of the item in the save's arrays: FoodParam.TemporaryId, Cloth.ClothIndex,
    // Coordinate.SaveIndex (never the number in the outfit's name). nullopt elsewhere or when -1.
    std::optional<std::uint32_t> save_index;
    // Murmur3 of the row's type: FoodParam.Type, Cloth.Type, GoodsParam.Attribute, Actor.Category.
    std::optional<std::uint32_t> kind;
    std::optional<std::uint32_t> parent; // actor colour variant: Murmur3 of the actor it varies

    // Words of the game in the catalogue's language; nullopt when the game has none.
    std::optional<std::string> name, plural, caption;
    std::string reading; // Japanese only: the name with the kana written over its kanji in their place, to sort by; else ""

    // File stem under Icon/ by the proven rule of its shelf, empty when there is none; the file
    // itself may still be missing (see IconPath). Cloth and outfits add "_<colour, 2 digits>".
    std::string icon;
    bool by_color = false;

    std::optional<std::int32_t> price;  // as stored (FoodParam.Price, Price table, BuyingPrice); unit unverified
    std::optional<std::int32_t> resale; // GoodsParam.SellingPrice

    // Outdoor objects: cells taken around the object's position, bit (dy + 1) * 3 + (dx + 1),
    // north is dy = -1 (MapEditSetting -> ActorOnGridRegionSetting).
    std::optional<std::uint16_t> footprint;
    // Outdoor objects: their model (ModelInfo.Fmdb, 420 of the 508; colour variants take the one of
    // the actor they vary), and the files of Pack/Actor/<key>.pack.zs that ActorParts reads.
    std::optional<ModelRef> model;
    std::string parts_file, colors_file;
    std::optional<bool> road, lowland; // floors (FloorModel)
    // Floors (FloorModel): drawing order (higher over lower), the 3D floor's texture under Tex/
    // (AlbedoTextureName, empty when it has none: Water, Seaside, UGC, RoomInvalid), and the prefix
    // shared by its three edge masks Tex/<edge>_{Line,Corner,LShape}_Msk (empty when they differ).
    std::optional<std::int32_t> priority;
    std::string albedo, edge;
    std::vector<OutfitPiece> pieces;    // outfits
    std::optional<std::uint32_t> variants; // outfits: size of CoordinateClothInfo.Color
};

// A kind of line in the residents' history (MiiHistoryParam).
struct HistoryKind {
    std::string key;    // row name; the save keeps Murmur3(key) in MiiHistory.Info.DataStringId
    std::uint32_t hash;
    std::optional<std::string> message_prefix; // MsgLabelPrefix, for ProgramMsg/MiiTouch/BalloonTalk/BalloonTalkHistory
    std::optional<std::int32_t> residents; // MiiNum
};

// An actor the game puts with another one: the park's fountain, a house's door (SubActorSet).
struct SubActor {
    std::uint32_t actor = 0; // Murmur3 of its key: Catalog::Find(Shelf::MapObject, actor)
    // Type "Free": at a fixed place of its parent, in units, then turned by `turn` degrees. Any other
    // type follows a bone or an animation, not read here: `at` then means nothing.
    bool fixed = false;
    float x = 0, y = 0, z = 0, turn = 0;
    bool hidden = false; // InitInvisible or NoCreateActor: not there by default
};

class Catalog {
public:
    // nullopt only when no table at all can be read. `language` is the game's code ("EUfr", from
    // Player.LastRegionLanguageID); when the game has no texts in it, those of the same region's
    // English are used ("EUen", else "USen") and Language() says so.
    static std::optional<Catalog> Load(const CatalogReader& read, const std::string& language);

    // Whether the table of a shelf was read: an unknown item of a shelf that was not read is not
    // the same as an item the game does not have.
    bool Has(Shelf shelf) const { return has_[std::size_t(shelf)]; }
    bool HasHistory() const { return has_history_; }

    const std::vector<CatalogItem>& Items() const { return items_; }
    const std::vector<HistoryKind>& History() const { return history_; }

    const CatalogItem* Find(Shelf shelf, std::uint32_t hash) const;
    const CatalogItem* Find(Shelf shelf, std::string_view key) const;
    // Food, Cloth, Coordinate: the item of a save slot index (for Cloth and Coordinate, slot / 16).
    const CatalogItem* AtSaveIndex(Shelf shelf, std::uint32_t index) const;
    const HistoryKind* FindHistory(std::uint32_t hash) const;
    const SubActor* FindSubActor(std::uint32_t hash) const; // by Murmur3 of the row name

    // Language of the words, "" when no text archive could be read.
    const std::string& Language() const { return language_; }
    std::size_t Bytes() const; // held, near enough: the items and their words

private:
    static std::uint64_t Key(Shelf shelf, std::uint32_t value) {
        return std::uint64_t(shelf) << 32 | value;
    }
    void Add(CatalogItem item);

    std::vector<CatalogItem> items_;
    std::vector<HistoryKind> history_;
    std::unordered_map<std::uint64_t, std::size_t> by_hash_, by_index_;
    std::unordered_map<std::uint32_t, std::size_t> history_by_hash_;
    std::unordered_map<std::uint32_t, SubActor> sub_actors_;
    std::array<bool, ShelfCount> has_{};
    bool has_history_ = false;
    std::string language_;
};

// "Icon/<stem>[_NN].bntx.zs"; nullopt when the item has no icon rule, or needs a colour and has none.
std::optional<std::string> IconPath(const CatalogItem& item, std::optional<std::uint8_t> color = std::nullopt);
// The same picture in its other size, which some things alone have (the fountain's park, the travel tickets): the
// same name and "_Large". Of the 11 places with both, they are one picture (3.6 / 255 apart at most).
std::string LargeIcon(const std::string& path);
// The map object whose icon that path is; nullptr: none.
const CatalogItem* MapObjectOf(const Catalog& catalog, const std::string& path);

// The clothes a resident arrives in take the colour of their type: the save keeps 0, and the game has 17 pictures of
// them, 0 the grey one. The two orders are not the same; nullopt: another garment, its own colour holds.
// `cloth`: Murmur3 of the Cloth row or of "Coordinate0000". Type unknown: 0.
struct TypeColor {
    std::uint8_t icon;    // Icon/<key>_NN
    std::uint8_t texture; // Tex/<project>_Alb.NN
};
std::optional<TypeColor> TypeColorOf(std::uint32_t cloth, std::optional<std::uint8_t> personality);

// What Pack/Actor/<key>.pack.zs adds to an outdoor object.
struct ActorParts {
    std::vector<SubActor> parts; // in the file's order
    // Houses: line of the 16 of a "_Cgr" gradient, by personality 0-15 (Resident::personality). Read from
    // the names "Hilight_NN_<type>" of OuterHouseChangeColorSetting: NN is the line, meaning deduced.
    std::array<std::optional<std::uint8_t>, 16> color_row{};
};
// Reads one archive: not for sample or tick. nullopt: the object has no such file, or it is damaged.
std::optional<ActorParts> PartsOf(const CatalogReader& read, const Catalog& catalog, const CatalogItem& item);

// The models the game lays along coasts and roads, from its own parameter files.
struct CoastModel {
    std::string file;  // name of the BFRES
    int variation = 0; // texture variation: "<texture>.NN"
    std::optional<float> ratio; // the game's own weight; the first one has none
};
struct MapStyle {
    std::vector<CoastModel> cliffs;       // GfxCliffSystem: CliffModel
    std::string curb_file;                // GfxGroundSystem: CurbModelResName; ModelNames lists its pieces
    std::optional<float> ground_repeat;   // GridUVScale: cells one floor texture covers
    std::optional<float> ground_turn;     // GridUVRotate: degrees
};
// A file that cannot be read leaves its members empty.
MapStyle LoadMapStyle(const CatalogReader& read);

// One table of RSDB/, unpacked ("UgcObj"): the installed update's, else the game's. Slow.
std::optional<ByteVector> ReadTable(const CatalogReader& read, const std::string& name);

} // namespace tlc
