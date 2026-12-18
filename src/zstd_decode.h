// SPDX-License-Identifier: GPL-3.0-or-later
// Zstandard decoder (RFC 8878), written for this project: the host gives us the game's files as
// they are on the cartridge. No dictionaries, the checksum is skipped, not verified.
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <vector>

namespace tlc {

// nullopt: damaged or unsupported input, or more than `max_output` bytes.
std::optional<std::vector<std::uint8_t>> ZstdDecode(std::span<const std::uint8_t> in,
                                                    std::size_t max_output);

} // namespace tlc
