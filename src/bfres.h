// SPDX-License-Identifier: GPL-3.0-or-later
// Reads the game's 3D models (Model/*.bfres.zs, once unpacked): FRES 10.2, little-endian. Only what a
// still picture needs: triangles in model space, texture coordinates, texture names and drawing states.
// Every read is checked; a damaged file gives nullopt. No Eden dependency. Format: docs/ASSETS.md.
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "game_files.h"

namespace tlc {

struct Vec2 {
    float x = 0, y = 0;
};
struct Vec3 {
    float x = 0, y = 0, z = 0; // y up, z south, x east; a map cell is 2 units wide
};

// A place: three rows of a 3 x 4 matrix.
struct Affine {
    float m[3][4]{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}};

    Vec3 Turn(Vec3 v) const; // without the move
    Vec3 Move(Vec3 v) const;
    std::optional<Affine> Inverse() const; // nullopt: flat
};
Affine operator*(const Affine& a, const Affine& b);

// Scale, then turn, then move. `turn`: a quaternion (x, y, z, w), or the angles of Rz * Ry * Rx in radians.
struct BonePlace {
    std::array<float, 3> scale{1, 1, 1}, at{};
    std::array<float, 4> turn{0, 0, 0, 1};
    bool euler = false;

    Affine Matrix() const;
};
struct ModelBone {
    std::string name;
    int parent = -1;  // comes before it; -1: none
    BonePlace rest;   // from its parent
    Affine world;     // at rest, in the model's space
};

struct ModelMaterial {
    enum class Mode : std::uint8_t { Opaque, Mask, Translucent, Custom }; // gsys_render_state_mode
    std::string name;
    Mode mode = Mode::Opaque;
    bool both = false;        // gsys_render_state_display_face = both
    bool casts = false;       // gsys_dynamic_depth_shadow
    bool shadow_only = false; // gsys_dynamic_depth_shadow_only: casts, and is never seen
    std::array<float, 3> color{1, 1, 1}; // const_color_albedo, linear
    // What the material does with the light of the hour, from the options and parameters of its shader.
    struct OwnLight {
        std::array<float, 3> emission{};       // emission_color times emission_intensity; 0: gives no light
        std::array<float, 3> night_emission{}; // what it gives once the game has turned its lights on
        std::array<float, 3> through{};        // leaves: transmission_color_backlight times transmission_rate
        int emission_uv = 0;                   // texture coordinates of "_e0"
        bool shaded = true;                    // false: the light does not change it
    } own;
    std::vector<std::pair<std::string, std::string>> textures; // sampler ("_a0") -> name under Tex/

    // Name of the texture of a sampler, empty when the material has none.
    std::string_view Texture(std::string_view sampler) const;
};

struct ModelMesh {
    std::string name;
    std::size_t material = 0; // in Model::materials
    std::vector<Vec3> at, normal;        // same size; normals are not unit length
    std::array<std::vector<Vec2>, 3> uv; // _u0.._u2, empty when absent
    std::vector<std::uint32_t> index;    // three per triangle, all below at.size()
    // The bones that carry a vertex, in Model::bones, and their shares, which add up to 1. Only when the
    // model was read with its bones; then as many as `at`.
    struct Hold {
        std::array<std::uint16_t, 4> bone{};
        std::array<float, 4> share{1, 0, 0, 0};
    };
    std::vector<Hold> holds;
};

struct Model {
    std::string name;
    std::vector<ModelMaterial> materials;
    std::vector<ModelMesh> meshes;
    std::vector<ModelBone> bones; // only when read with its bones
    Vec3 low, high; // box of the meshes that are seen
};

// Names of the models of a file, in order; empty when it is damaged.
std::vector<std::string> ModelNames(ByteView bfres);

// The model called `fmdl` ("" takes the first), at rest, at a level of detail (the last one when it has
// fewer). Left out: what the game only uses to pick an object (gpu_pick_only, GpuPick, GpuClick) and its
// water rings (Wave). nullopt: no such model, damaged, or a vertex format this reader does not know.
// `bones`: also its skeleton and what carries each vertex, for a model that moves (skeleton.h).
std::optional<Model> ReadModel(ByteView bfres, std::string_view fmdl, int lod = 0, bool bones = false);

// One curve of an animation: value and slope per frame at some frames, joined by cubics.
struct AnimationCurve {
    std::uint8_t target = 0; // 0-2 scale x y z, 3-5 move x y z, 6-9 turn x y z w
    std::vector<std::array<float, 3>> keys; // frame, value, slope; frames never go down, at least one

    float At(float frame) const; // the first value before, the last one after
};
struct AnimationBone {
    std::string name;
    BonePlace base;
    bool scale = false, turn = false, move = false; // the parts `base` or a curve gives; others stay at rest
    std::vector<AnimationCurve> curves;
};
struct Animation {
    int frames = 0; // of its loop
    std::vector<AnimationBone> bones;
};
// A skeletal animation (FSKA) by its name. nullopt: none of that name, damaged, or a kind of curve this
// reader does not know. Checked on Walk and Wait of the game.
std::optional<Animation> ReadAnimation(ByteView bfres, std::string_view name);

} // namespace tlc
