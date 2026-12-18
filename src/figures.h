// SPDX-License-Identifier: GPL-3.0-or-later
// The small residents of the map: the game's body, the clothes the save says they wear, the game's walk, and
// for the head the portrait cut out of the game's own list. Drawn once each, from the player's game files.
// Slow: never from sample or tick. No Eden dependency.
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include "catalog.h"
#include "island.h"
#include "skeleton.h"

namespace tlc {

// Towards the bottom of the map, its right, its left, its top.
enum class Facing : std::uint8_t { Down, Right, Left, Up };

// A portrait without its background: straight alpha, same size. Only the yellow that touches the border
// goes (PortraitGround, which portraits.cpp makes uniform), so that a yellow glass or light hair stays; and
// what hangs under the chin, which the body draws. nullopt: not a portrait of the list.
std::optional<Rgba> HeadOf(const Picture& portrait);
// The skin of a portrait, sRGB; nullopt when none can be told.
std::optional<std::array<std::uint8_t, 3>> SkinOf(const Picture& portrait);

// One thing worn: its row of the game's Cloth table, and its colour.
struct Worn {
    std::uint32_t cloth = 0;
    int color = 0;
};
// The pieces of an outfit; a full outfit (Coordinate) is opened into its pieces.
std::vector<Worn> WornBy(const Resident& resident, const Catalog& catalog);

struct FigureSheet {
    static constexpr int Steps = 8; // pictures of a whole walk, two steps
    // Pictures of one size, feet at (width / 2, foot). Order: Right, Left, Down, each Steps pictures; then
    // Up, only when the hair seen from behind is known.
    std::vector<Picture> walk;
    Picture stand; // facing us
    int width = 0, height = 0, foot = 0;

    bool Back() const { return walk.size() > 3 * std::size_t(Steps); }
    // Without a back, Up gives the side to its right.
    const Picture& At(Facing facing, int step) const;
    std::size_t Bytes() const;
};

class FigureMaker {
public:
    // Reads the body, its walk and the tables of the clothes; the 44 MB of animations are let go at once.
    // Null: a file is missing or damaged, and the map keeps its markers.
    static std::shared_ptr<const FigureMaker> Load(const CatalogReader& read, const AstcDecoder& astc);

    // `height`: pixels from the feet to the top of the head of a figure. `tint`: what the light of the
    // map multiplies the colours by, linear; white: none.
    // nullopt: no portrait, outfit unknown, or its main pieces cannot be read: no figure.
    std::optional<FigureSheet> Make(const Resident& resident, const Catalog& catalog, const Picture* portrait, int height,
                                    std::array<float, 3> tint = {1, 1, 1}) const;

    // What a figure of `height` pixels covers in one whole walk (FigureSheet::Steps pictures), in pixels.
    float Stride(Facing facing, int height) const;
    std::size_t Bytes() const;

private:
    struct Cloth {
        std::uint32_t type = 0;          // Murmur3 of Cloth.Type
        std::string file, fmdl, project; // ClothModelParam.ModelUnit
    };
    struct Dressed;
    struct Hair {
        std::string fmdl; // MiiParts.ModelUnit.Fmdb, its last part
        bool more = false; // has other models beside it (IsUseHairPartsModel), which are not read
    };
    std::optional<Rgba> Texture(const std::string& name, int color) const;
    // Head and hair models of a resident, at the bone Head; nullopt: unknown, or not those of the portrait.
    std::optional<std::vector<ModelMesh>> Behind(const Resident& resident, const Rgba& head) const;
    std::optional<Dressed> Dress(const Resident& resident, const Catalog& catalog, const Picture& portrait) const;

    CatalogReader read_;
    AstcDecoder astc_;
    Model skeleton_, body_;
    std::optional<Model> skull_;
    std::unordered_map<int, Hair> hairs_; // by MiiParts.PartsIndex, which CharInfoEx names
    Animation walk_, wait_;
    float stride_ = 0; // units
    std::unordered_map<std::uint32_t, Cloth> clothes_; // by Murmur3 of the row
};

} // namespace tlc
