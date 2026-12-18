// SPDX-License-Identifier: GPL-3.0-or-later
// The island drawn from the game's own 3D models. Slow: never from sample, tick or the host's asset
// worker. No Eden dependency.
#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <tuple>
#include <vector>

#include "bfres.h"
#include "catalog.h"
#include "daylight.h"
#include "island.h"
#include "raster.h"

namespace tlc {

// How one copy of a model looks.
struct ModelLook {
    int lod = 0;       // level of detail, 0 the finest
    int variation = 0; // texture variation, for names that end in ".00"
    std::optional<std::uint8_t> color_row; // houses: ActorParts::color_row of the resident; unknown: grey
    // The player's creation, for the material the game replaces ("Dummy_..."); null: that part is left out.
    // Must live as long as the store.
    const Rgba* creation = nullptr;
    auto operator<=>(const ModelLook&) const = default;
};

// One mesh of a model, ready for a Piece.
struct ScenePart {
    const ModelMesh* mesh = nullptr;
    int uv = 0;
    Paint paint;
    bool seen = true;   // false: only its shadow exists
    bool blend = false; // drawn after the light, with Raster::Blend
    bool casts = false;
};

// Reads models and paints their materials, each once. Everything it gives lives as long as it does:
// destroy it at the end of a map and only the picture stays.
class ModelStore {
public:
    // side: texels kept on the longer side of a texture (the smallest level that has them).
    // light: the hour of the picture; a graded one also gives the materials the light they make themselves.
    ModelStore(CatalogReader read, AstcDecoder astc, int side = 128, const Light& light = {});

    // nullptr: no such file, damaged, or the texture of a solid part cannot be read: the caller falls back.
    const std::vector<ScenePart>* Get(const ModelRef& ref, const ModelLook& look = {});
    // The same model without its look: its box (`high.y` is its top) and its triangles.
    const Model* Shape(const ModelRef& ref, int lod = 0);
    std::vector<std::string> Names(const std::string& file); // models of a file

    std::size_t Bytes() const; // held by models and textures, the last unpacked file included
    int Models() const { return int(models_.size()); }
    int Textures() const { return int(textures_.size()); }

private:
    const ByteVector* File(const std::string& file);
    // A texture by the name a material gives it, "" or unreadable: nullptr.
    const Rgba* Texture(std::string_view name, int variation);
    const Rgba* Painted(const std::string& key, std::optional<Rgba> image);
    bool Lit(const ModelMaterial& material, const std::array<float, 3>& gives) const;
    std::optional<ScenePart> Dress(const ModelMesh& mesh, const ModelMaterial& material, const ModelLook& look);

    CatalogReader read_;
    AstcDecoder astc_;
    int side_;
    const Light light_; // paints point to it
    std::string file_name_;
    std::optional<ByteVector> file_; // the coasts take 14 models from one file
    std::map<std::tuple<std::string, std::string, int>, std::unique_ptr<Model>> models_; // null: unreadable
    std::map<std::tuple<std::string, std::string, ModelLook>, std::optional<std::vector<ScenePart>>> dressed_;
    std::map<std::string, std::unique_ptr<Rgba>, std::less<>> textures_; // null: unreadable
};

// The island without its balloons: what MapArt::Draw lays them on.
struct MapGround {
    static constexpr int IdPx = 4;
    Picture picture; // MapPictureWidth x MapPictureHeight
    // Every IdPx pixels: 1 + the index in Island::placed of the object seen there, 0 for the ground and the sea.
    std::vector<std::uint16_t> id;
    struct Place {
        bool drawn = false; // false: no readable model, the caller shows its icon
        float top = 0;      // y, in cells, of its highest pixel
    };
    std::vector<Place> placed; // as Island::placed
    struct Counts {
        int models = 0, textures = 0, load_ms = 0, shadow_ms = 0, draw_ms = 0;
        std::size_t triangles = 0, peak_bytes = 0; // the picture included
    } counts;

    // The object seen at a place of the map, in cells.
    std::optional<std::size_t> ObjectSeen(float x, float y) const;
};

// Draws the island from the game's models, floors and edge masks. Land keeps the places of the quick map:
// a cell is MapCellPx wide, and height moves things up. nullopt: `stop` was set, or the floors or coasts
// cannot be read (the quick map remains). Slow, and single-threaded. `light`: that of the hour (Daylight::Of);
// without one, the map as it always was.
std::optional<MapGround> RenderGround(const Island& island, const Catalog& catalog, const CatalogReader& read,
                                      const AstcDecoder& astc, const std::atomic<bool>& stop, const Light& light = {});

// One object of the island alone, for the cards: three quarters, a little from above, in the plain light of the map,
// on nothing. side x side, the object as large as it takes, its middle in the middle. With its fixed parts, as on
// the map. `creation`: as ModelLook. nullopt: no model, or it cannot be read. One model or a few: tens of
// milliseconds; asset worker, never sample or tick. Not for a shop: the map's own light, always the same.
std::optional<Picture> ObjectPicture(const CatalogItem& item, const Catalog& catalog, const CatalogReader& read,
                                     const AstcDecoder& astc, int side, const Rgba* creation = nullptr);

// What is shown of the thing whose icon is `path` (IconPath): that icon; else the same picture in its other size;
// else, for an object of the island, its model. nullopt: the game has nothing. `catalog` null: no model.
enum class PictureFrom : std::uint8_t { Icon, Large, Model };
std::optional<Picture> ThingPicture(const std::string& path, const Catalog* catalog, const CatalogReader& read,
                                    const AstcDecoder& astc, int side, PictureFrom* from = nullptr);

// The piece that fits a coast cell. `mask`: which of its 8 neighbours are of its kind, north first, clockwise,
// bit 0 to 7; a corner counts only with both its sides. `shape` is the number in the piece's name, one of 14.
struct CoastPiece {
    int shape = 0, turn = 0; // degrees
};
std::optional<CoastPiece> CoastOf(int mask); // nullopt: 255, or a corner without its sides

// The kerbs around a point where four cells meet. `road`, `land`: NW, NE, SE, SW. `flip` picks between two
// pieces that only differ by their joints.
struct CurbPiece {
    const char* name; // after "CurbStone_"
    int turn = 0;
    bool operator==(const CurbPiece& o) const { return std::string_view{name} == o.name && turn == o.turn; }
};
std::vector<CurbPiece> CurbsOf(const std::array<bool, 4>& road, const std::array<bool, 4>& land, bool flip);

} // namespace tlc
