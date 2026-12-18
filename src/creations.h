// SPDX-License-Identifier: GPL-3.0-or-later
// What the player made in the game's workshop: the list in Player.sav, the pictures beside it
// ("Ugc/Ugc<Kind>NNN..."), who wears or owns them and where they lie on the island. Read only, no
// dependency on Eden. Format: docs/DATA_MODELS.md, "Créations"; observed, checked on synthetic surfaces
// and on one real face paint, never on a real creation of the workshop (docs/KNOWN_ISSUES.md).
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "game_files.h"
#include "island.h"

namespace tlc {

// Order of the tabs of the game's own list (UGCEditor_UGCListAll_00), then what that list leaves out.
enum class CreationKind : std::uint8_t { Cloth, Food, Goods, Exterior, MapObject, MapFloor, Interior, FacePaint };
inline constexpr std::size_t CreationKindCount = 8;

struct Creation {
    CreationKind kind{};
    std::uint32_t slot = 0;   // in the save's table of its kind, NNN of its files
    std::uint32_t hash = 0;   // UGC.<Kind>.Hash: how houses and placed objects name it
    std::uint32_t type = 0;   // Murmur3 of "TShirtH", "Cube"...; 0: its kind has none, or unknown
    std::string name;         // the player's own words; empty: none
    std::uint64_t made = 0;   // EntryTime, 0: unknown
    std::uint32_t look = 0;   // digest of its pictures and place in the table: changes when it is drawn again
    std::uint32_t ground = 0; // how Island::floor and PlacedObject::creation name it; 0 is never one
    // Files as the save holds them (zstd); null: missing, or past the memory kept for them.
    std::shared_ptr<const ByteVector> thumb, canvas, texture;
    std::vector<std::uint32_t> residents; // slots of who wears it, owns it, or lives in it; in order, once each
    std::vector<Position> cells;          // where it is seen on the island, west to east; once each
};

struct CreationList {
    std::vector<Creation> all; // newest first
    const Creation* Find(std::uint32_t ground) const;
};

using SaveReader = std::function<std::optional<ByteVector>(const std::string& path)>;

// Every slot of Player.sav that is not Lock. nullopt: the tables are not in this save, which is not the
// same thing as an empty list. `file` reads another file of the save; empty: no pictures.
std::optional<CreationList> ReadCreations(const SaveContainer& player, const SaveReader& file);

// Fills `creations` with their uses, gives it to the island, and names the cells and objects that show one:
// Island::floor then holds Creation::ground in place of the game's "UGC" (which stays where nothing is known).
void PlaceCreations(Island& island, CreationList creations, const SaveContainer& mii, const SaveContainer& map);

// The three files of a creation, unpacked. Nothing says their size but the size itself: any other length
// than those of SurfaceSizes is refused. Square, sRGB, straight alpha.
enum class SurfaceUse : std::uint8_t { Canvas, Texture, Thumb };
std::optional<Picture> DecodeSurface(ByteView plain, SurfaceUse use);
// The same from a file of the save.
std::optional<Picture> ReadSurface(const ByteVector* packed, SurfaceUse use);

// What is shown of it: its small picture (Thumb, else what it is made of); what is drawn on (Canvas, else
// Texture, else Thumb); what the game lays on things (Texture, else Canvas). nullopt: no readable file.
std::optional<Picture> CreationThumb(const Creation& c);
std::optional<Picture> CreationDrawing(const Creation& c);
std::optional<Picture> CreationTexture(const Creation& c);
// The texture over the colour of the game's ground (Parameter/UGCSystem, BaseColorGround), `side` x `side`,
// linear light x 255: what one cell of the floor, or a block, is covered with.
std::optional<Rgba> CreationCover(const Creation& c, int side);

// The colours a drawing is made of, the most present first, at most `most`: colours that are really in it,
// far enough apart to be told from each other. Pixels less than half opaque do not count.
struct DrawnColour {
    std::uint8_t r = 0, g = 0, b = 0;
    bool operator==(const DrawnColour&) const = default;
};
std::vector<DrawnColour> ColoursOf(const Picture& drawing, std::size_t most = 9);

// Where a colour is in the game's picker (UGCEditor_DlgColor_00), each from 0 to 1: the field goes from white
// to the hue, black at the bottom; the bar goes red, magenta, blue, cyan, green, yellow, red.
struct PickerPlace {
    float x = 0, y = 0, hue = 0;
};
PickerPlace PlaceInPicker(const DrawnColour& c);
DrawnColour PickerHue(float hue);                // the colour of the bar
DrawnColour PickerAt(float hue, float x, float y); // of the field

// What the game puts over the canvas for that type of thing: what is cut off, where the folds are. Names of
// textures of Tex/Pack/UgcEditorMask.bntx.zs, from the tables UgcObj and UgcClothParam; empty: none.
struct CanvasGuide {
    std::string mask, folds;
};
CanvasGuide GuideOf(const SaveReader& rom, const Creation& c);

} // namespace tlc
