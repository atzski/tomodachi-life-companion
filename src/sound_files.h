// SPDX-License-Identifier: GPL-3.0-or-later
// Reads the game's own sounds: BARS 2.1 archives of BWAV files (DSP-ADPCM or PCM16).
// Written for this project from the layout measured on the RomFS. Every offset is checked;
// nullopt means absent, damaged or not a kind we read, never silence.
#pragma once
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

namespace tlc {
using SoundBytes = std::span<const std::uint8_t>;

struct Pcm {
    std::uint32_t rate = 0;
    std::vector<std::int16_t> mono; // channels averaged: our sounds are short and not placed
};

std::uint32_t SoundHash(std::string_view name); // CRC-32, the key of a BARS entry

// The BWAV called `name`, from its header to the end of the archive.
std::optional<SoundBytes> FindInBars(SoundBytes bars, std::string_view name);

// A prefetch entry (only the start, the rest is in a file of its own) is refused.
std::optional<Pcm> DecodeBwav(SoundBytes bwav, std::uint32_t max_frames = 48000 * 4);
} // namespace tlc
