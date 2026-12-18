// SPDX-License-Identifier: GPL-3.0-or-later
// Reads the file formats of the player's own game: archives, textures, texts, fonts.
// Nothing from the game ships with the companion. Formats and checks: docs/ASSETS.md.
#pragma once

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace tlc {

using ByteView = std::span<const std::uint8_t>;
using ByteVector = std::vector<std::uint8_t>;

// One file of a SARC archive; empty when it is missing or the archive is damaged.
ByteView SarcFile(ByteView archive, std::string_view name);

// A texture read as one or two channels of 0-255 values (BC4, BC5).
struct Mask {
    int width = 0, height = 0;
    ByteVector r, g; // g: BC5 only

    // Bilinear, at texel coordinates (0.5 is the centre of the first one), clamped at the borders.
    float At(float x, float y, bool second = false) const;
};
std::optional<Mask> BntxMask(ByteView bntx, std::string_view name);

// An ASTC decoder with the signature of EdenDsmodHostExtensions::decode_astc: row-major 16-byte blocks,
// exactly ceil(w / bw) * ceil(h / bh) * 16 bytes, to w * h * 4 bytes of RGBA8; w and h at most 2048.
// On the console it is the host's; in the PC tests, Eden's own decoder. Empty: ASTC is unavailable.
struct AstcDecoder {
    using Fn = std::uint32_t (*)(void* userdata, std::uint32_t width, std::uint32_t height,
                                 std::uint32_t block_width, std::uint32_t block_height, const std::uint8_t* input,
                                 std::size_t input_size, std::uint8_t* output, std::size_t output_size);
    Fn decode = nullptr;
    void* userdata = nullptr;
};

// RGBA8, rows top down, straight alpha. srgb: the colour bytes are sRGB-encoded (BNTX type 6),
// otherwise they are linear values.
struct Rgba {
    int width = 0, height = 0;
    bool srgb = false;
    ByteVector pixels; // width * height * 4
};

// Layer 0 of a texture, with its channel selectors applied. Formats: BC1, BC3, BC4, BC5, BC7, ASTC 4x4 to
// 12x12 (through `astc`), UNORM or sRGB, block-linear. An empty name takes the first texture (an Icon/
// file holds one). max_side: 0 reads level 0; otherwise the smallest level whose longer side is at least
// that many texels (level 0 when even it is smaller). nullopt: missing, damaged, another format, or ASTC
// without a decoder.
std::optional<Rgba> BntxImage(ByteView bntx, std::string_view name, const AstcDecoder& astc, int max_side = 0);

// Level 0 of a surface without a header, block-linear, as the game writes them in its save ("Ugc/..."): w and h
// in texels, `log` the log2 of its block height in GOBs. Linear values. nullopt: too short, or larger than 4096.
enum class RawFormat : std::uint8_t { Rgba8, Bc1, Bc3 };
std::optional<Rgba> RawSurface(ByteView pixels, std::uint32_t w, std::uint32_t h, RawFormat format, std::uint32_t log);

// Box filter over the covered area, in linear light (sRGB images are converted both ways) and weighted
// by alpha, so transparent texels do not darken the edges. Meant for icons of 64 to 160 px.
std::optional<Rgba> Downscale(const Rgba& image, int width, int height);

// Label -> UTF-8 text. A control tag that stands for a word or a number becomes one '\x01'. The tags
// that add none leave nothing: (0, 0) ruby, group 6 pronunciation, group 201 grammar (gender, article
// and capital of the noun beside it). What the groups do is deduced from where the game puts them.
using Messages = std::map<std::string, std::string, std::less<>>;
// `readings`: what a ruby tag covers is replaced by its kana.
Messages MsbtTexts(ByteView msbt, bool readings = false);

// A "bfotf"/"bfttf" file is a plain OpenType font under a fixed XOR mask.
std::optional<ByteVector> PlainFont(ByteView file);

} // namespace tlc
