// SPDX-License-Identifier: GPL-3.0-or-later
// Declaration of the decoder in ../../../astc.cpp, as Eden's video_core/textures/astc.h gives it.
#pragma once
#include <cstdint>
#include <span>

namespace Tegra::Texture::ASTC {

// Row-major 16-byte blocks -> RGBA8, width * height * depth * 4 bytes.
void Decompress(std::span<const std::uint8_t> data, std::uint32_t width, std::uint32_t height,
                std::uint32_t depth, std::uint32_t block_width, std::uint32_t block_height,
                std::span<std::uint8_t> output);

} // namespace Tegra::Texture::ASTC
