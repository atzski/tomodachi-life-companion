// SPDX-License-Identifier: GPL-3.0-or-later
// Draws triangles of game models as the map sees them: a parallel view from the south, where height moves
// a point up the picture. No scene here: colour, normal, height and object number per pixel. The light is
// put on later, but for what is drawn over it (Paint::light).
// No Eden dependency. The picture can be drawn in bands, so that a whole island never needs a full buffer.
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "bfres.h"
#include "daylight.h"

namespace tlc {

// sx = (x + lean_x * y) * scale, sy = (z + lean_z * y) * scale, in pixels of the whole picture.
// The map: lean (0, -K). The shadows on the ground: lean = -light.xz / light.y.
struct View {
    float scale = 10;
    float lean_x = 0, lean_z = -1;
};

// What a mesh is painted with. Texels repeat past 0-1 and are read between four of them.
struct Paint {
    const Rgba* texture = nullptr; // null: plain colour. Must outlive the drawing.
    std::array<float, 3> color{1, 1, 1}; // linear, multiplies the texture
    bool cut_out = false; // texels whose alpha is under Raster::CutOut are holes
    bool both = false;    // back faces are drawn too
    // The light that the thing gives by itself, whatever falls on it: a texture ("_e0") times a colour.
    const Rgba* glow = nullptr; // null: none. Must outlive the drawing
    int glow_uv = 0;
    std::array<float, 3> glow_color{};
    std::array<float, 3> through{}; // of the sun, what comes through a leaf; linear
    const Light* light = nullptr;   // Raster::Blend: the light on the paint. Null: shown as it is
};

// One copy of a mesh in the world: turned by `turn` degrees around its height, then moved.
struct Piece {
    const ModelMesh* mesh = nullptr; // must outlive the drawing
    int uv = 0;                      // which of its texture coordinates
    Paint paint;
    Vec3 at;
    float turn = 0;
    std::uint16_t id = 0; // written in Band::id
};

// Lines [top, top + height) of the picture.
struct Band {
    int width = 0, top = 0, height = 0;
    struct Texel {
        float r = 0, g = 0, b = 0;
    };
    std::vector<float> depth;      // height of the thing seen, in units; the highest wins
    std::vector<Texel> color;      // linear
    std::vector<std::array<std::int8_t, 4>> normal; // x, y, z times 127
    std::vector<std::uint16_t> id;
    // Only when Reset was asked for them: Paint::glow, and Paint::through.
    std::vector<Texel> glow, through;

    // Same size on the next band: keeps the memory. Everything is at `floor`, black, facing up, id 0.
    void Reset(int w, int from, int h, float floor, bool own_light = false);
};

// Highest thing that stops the light, per pixel of the ground seen from the light. 16 bits: 1/1024 unit.
struct ShadowMap {
    static constexpr float Lowest = -4, Step = 1.f / 1024; // up to 60 units
    int width = 0, height = 0;
    std::vector<std::uint16_t> top; // 0: nothing

    void Reset(int w, int h);
    static std::uint16_t Pack(float y);
    // Height at a pixel, Lowest outside or where there is nothing.
    float At(int x, int y) const;
};

struct Raster {
    static constexpr float CutOut = 0.4f; // the study's threshold, our choice

    // First and one past the last line of the picture a piece can touch: to skip it band by band.
    static std::pair<int, int> Lines(const Piece& piece, const View& view);
    // Colour, normal, height and id where the piece is strictly higher than what is there. Two triangles
    // that share an edge leave no hole and never draw a pixel twice. Returns the pixels written.
    static std::size_t Solid(const Piece& piece, const View& view, Band& band);
    // Mixes the paint over Band::color by its alpha, where the piece is higher. Height, normal and id stay.
    static std::size_t Blend(const Piece& piece, const View& view, Band& band);
    // Height only, both faces. `view` is the light's.
    static std::size_t Shadow(const Piece& piece, const View& view, ShadowMap& map);
};

} // namespace tlc
