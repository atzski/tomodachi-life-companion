// SPDX-License-Identifier: GPL-3.0-or-later
// The page of relations: one resident in the middle, the people they have a tie with around.
// Geometry only, nothing of Eden and no drawing: the picture (GameArt::Relations), the faces that
// move over it and the taps (module.cpp) use the same layout. Sizes and rules are ours:
// docs/DECISIONS.md (D13, D18).
#pragma once

#include <cstddef>
#include <utility>
#include <vector>

#include "island.h"
#include "motion.h"

namespace tlc {

// The picture of the page (manifest.json, "rel.field" and "graph", at (300, 8) of the canvas) and
// its field, where the residents are laid out.
inline constexpr int RelationsWidth = 924, RelationsHeight = 932;
// No title over the field since 0.6.0: it starts near the top of the card (ours).
inline constexpr float FieldX = 24, FieldY = 24, FieldWidth = 876, FieldHeight = 832;
// The card of a pair ("rel.pair"), docked at the bottom of the field, its corner at (PairX, PairY) of
// the picture. Up to DockedTies, the web is laid out over it, in DockedHeight, and hides nothing; with
// no card open it goes down by DockedRise, to the middle of the field. With more ties the web takes
// the whole field, and the card lies over its bottom, or PairTop higher over its top. Over the card, PairCloud
// px of nothing but the cloud of a secret love.
inline constexpr int PairWidth = 852, PairCloud = 16, PairHeight = PairCloud + 160, PairX = 36,
                     PairY = 688 - PairCloud, PairTop = PairY - 32 + PairCloud;
inline constexpr std::size_t DockedTies = 25; // beyond, faces under 66 px
inline constexpr float DockedHeight = 656;
inline constexpr int DockedRise = int(FieldHeight - DockedHeight) / 2;
// In the card of a pair: the two faces (centres, diameter). On their right, the sign that takes one to the other.
inline constexpr float PairFaceLeft = 104, PairFaceRight = 640, PairFaceY = PairCloud + 66, PairFace = 92;
// One face alone ("rel.sel", "rel.hero0", "rel.hero1"): its centre is the picture's.
inline constexpr int RelationFaceSide = 224;
// The key of the colours, under the field, when the words have no room under the names.
inline constexpr int RelationKeyWidth = 876, RelationKeyHeight = 48;
inline constexpr float SelectedRing = 10; // how far the orange ring goes from the face
inline constexpr float RelationSlop = 32; // how far from a face a tap still means it

// Ours, as the two above: the face that is chosen answers with a small pop (the times of
// Button_Main_00 "Decide"), and the web goes up or down under a card in 8 frames, the time of the
// card's entrance, still at both ends.
inline constexpr auto RelationPop = motion::Table<12>({{0, 1, 0}, {3, .95, 0}, {6, 1.08, 0}, {12, 1, 0}}, 1000);
inline constexpr auto RelationRise = motion::Table<8>({{0, 0, 0}, {8, 1, 0}}, 1000);

struct RelationNode {
    float x, y, diameter; // centre of the face, in the picture
};

struct RelationLayout {
    RelationNode middle;
    std::vector<RelationNode> around; // one per tie, in the order of the ties
    std::size_t rings = 0;
    float label = 0;             // room under a face for its name (and its word)
    bool words_below = false;    // few people: the word of each tie under its name; else a key of colours
    bool docked = false;         // laid out over the card of a pair
};

// Faces as large as `count` lets them be, on rings around the middle: the first ties (the strongest,
// Resident::bonds order) on the inner ring. Same count, same layout.
RelationLayout LayOutRelations(std::size_t count);

// Size of a name under a face of `diameter` (of the game's font, 48 units high), never under 20 px,
// and the room it takes there, with the word of the tie on a second line or not.
float RelationNameScale(float diameter);
float RelationLabelRoom(float diameter, bool word = false);
// How far from the middle a link to the face `i` starts to be seen: past the name under the middle, half as wide as
// `name`, when it goes through it; else 0.
float RelationLinkStart(const RelationLayout& layout, std::size_t i, float name);
// The width a name may take under its face (a longer one is squeezed).
float RelationNameWidth(float diameter);

// Where the link to the face `i` ends: its centre, or the edge of the words under it when the link
// would run through them (a face above the middle). Half of the width of the name, and of the word of the
// tie when it is below.
std::pair<float, float> RelationLinkEnd(const RelationLayout& layout, std::size_t i, float name, float word);
// The badge of a fight, at the top of a face, inside the field.
struct RelationBadge {
    float x, y, width, height, scale;
};
// With a cloud over the face (below), at its bottom.
RelationBadge RelationBadgeOf(const RelationNode& n, bool cloud = false);
// The cloud of a secret love ("Amour secret"), over the head of the one in love: its top and the height of its body.
struct RelationCloud {
    float y, height;
};
RelationCloud RelationCloudOf(const RelationNode& n);

// Index in `around` of the face (or name) at (x, y), around.size() for the one in the middle,
// SIZE_MAX for none. Where there is none, the nearest face around within `slop` px of its edge.
std::size_t RelationAt(const RelationLayout& layout, float x, float y, float slop = 0);

// The love a tie keeps secret, in the order of the four frames of the game's own list of ties
// (MiiTouch_RelationRanking_00, TypeLove): none, the one I love, the one who loves me, both. Ours: none
// before they have met, nor once they are a couple, where nothing is secret any more.
enum class Love : std::uint8_t { None, Loves, Loved, Mutual };
Love LoveOf(const Bond& b);

// What a tie is shown as: the social one once they have met, else the family one (as the sheet).
Relation ShownTie(const Bond& b);

// `from`'s tie to the resident in `slot`; null when there is none or no list of ties.
const Bond* TieTo(const Resident& from, std::uint32_t slot);

// The ties the page shows around a resident, in the order of `around`: indices in r.bonds of those
// with a resident of the island (an empty slot has no face nor name), in the order of the list.
// Empty when r has no list of ties.
std::vector<std::size_t> ShownBonds(const Island& island, const Resident& r);

} // namespace tlc
