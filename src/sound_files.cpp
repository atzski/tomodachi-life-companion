// SPDX-License-Identifier: GPL-3.0-or-later
#include "sound_files.h"

#include <algorithm>
#include <array>
#include <cstring>

namespace tlc {
namespace {
bool Fits(SoundBytes b, std::size_t at, std::size_t n) { return at <= b.size() && n <= b.size() - at; }
std::uint32_t U32(SoundBytes b, std::size_t at) {
    return Fits(b, at, 4) ? b[at] | b[at + 1] << 8 | b[at + 2] << 16 | std::uint32_t{b[at + 3]} << 24 : 0;
}
std::uint16_t U16(SoundBytes b, std::size_t at) {
    return Fits(b, at, 2) ? std::uint16_t(b[at] | b[at + 1] << 8) : 0;
}
bool Magic(SoundBytes b, std::size_t at, const char* four) {
    return Fits(b, at, 4) && std::memcmp(b.data() + at, four, 4) == 0;
}
constexpr std::size_t Head = 0x10, Channel = 0x4C;

// 8 bytes: a header (predictor, shift), then 14 samples of 4 bits.
bool Dsp(SoundBytes in, const std::array<int, 16>& coef, int h1, int h2, std::span<std::int16_t> out) {
    if (in.size() < out.size() / 14 * 8 + (out.size() % 14 ? 1 + (out.size() % 14 + 1) / 2 : 0))
        return false;
    for (std::size_t i = 0, frame = 0; i < out.size(); frame += 8) {
        const int shift = in[frame] & 15, pair = in[frame] >> 4 & 7;
        const std::int64_t c1 = coef[pair * 2], c2 = coef[pair * 2 + 1];
        for (int k = 0; k < 14 && i < out.size(); ++k, ++i) {
            int v = in[frame + 1 + k / 2];
            v = k % 2 ? v & 15 : v >> 4;
            if (v > 7)
                v -= 16;
            const auto x = (v * (std::int64_t{2048} << shift) + 1024 + c1 * h1 + c2 * h2) >> 11;
            h2 = h1;
            h1 = int(std::clamp<std::int64_t>(x, -32768, 32767));
            out[i] = std::int16_t(h1);
        }
    }
    return true;
}
} // namespace

std::uint32_t SoundHash(std::string_view name) {
    std::uint32_t h = ~0u;
    for (const unsigned char c : name) {
        h ^= c;
        for (int i = 0; i < 8; ++i)
            h = h >> 1 ^ (h & 1 ? 0xEDB88320u : 0);
    }
    return ~h;
}

std::optional<SoundBytes> FindInBars(SoundBytes b, std::string_view name) {
    if (!Magic(b, 0, "BARS") || U16(b, 8) != 0xFEFF)
        return std::nullopt;
    const std::size_t n = U32(b, 12);
    if (!Fits(b, Head, 0) || n > (b.size() - Head) / 12)
        return std::nullopt;
    const auto want = SoundHash(name);
    for (std::size_t i = 0; i < n; ++i) // a few hundred entries, read once
        if (U32(b, Head + 4 * i) == want) {
            const std::size_t at = U32(b, Head + 4 * n + 8 * i + 4);
            return Magic(b, at, "BWAV") ? std::optional{b.subspan(at)} : std::nullopt;
        }
    return std::nullopt;
}

std::optional<Pcm> DecodeBwav(SoundBytes b, std::uint32_t max_frames) {
    if (!Magic(b, 0, "BWAV") || U16(b, 4) != 0xFEFF || U16(b, 0xC) != 0)
        return std::nullopt;
    const std::size_t channels = U16(b, 0xE);
    if (channels == 0 || channels > 2 || !Fits(b, Head, channels * Channel))
        return std::nullopt;
    Pcm out;
    out.rate = U32(b, Head + 4);
    const auto frames = U32(b, Head + 0xC);
    if (out.rate < 8000 || out.rate > 48000 || frames == 0 || frames > max_frames)
        return std::nullopt;
    std::vector<std::int32_t> sum(frames);
    std::vector<std::int16_t> one(frames);
    for (std::size_t c = 0; c < channels; ++c) {
        const auto at = Head + c * Channel;
        if (U32(b, at + 4) != out.rate || U32(b, at + 0xC) != frames)
            return std::nullopt;
        const std::size_t data = U32(b, at + 0x34);
        if (!Fits(b, data, 0))
            return std::nullopt;
        const auto in = b.subspan(data);
        if (const auto codec = U16(b, at); codec == 1) {
            std::array<int, 16> coef;
            for (std::size_t i = 0; i < coef.size(); ++i)
                coef[i] = std::int16_t(U16(b, at + 0x10 + 2 * i));
            if (!Dsp(in, coef, std::int16_t(U16(b, at + 0x46)), std::int16_t(U16(b, at + 0x48)), one))
                return std::nullopt;
        } else if (codec == 0 && Fits(in, 0, std::size_t{frames} * 2)) {
            for (std::size_t i = 0; i < frames; ++i)
                one[i] = std::int16_t(U16(in, 2 * i));
        } else {
            return std::nullopt; // Opus and others: none of our sounds
        }
        for (std::size_t i = 0; i < frames; ++i)
            sum[i] += one[i];
    }
    out.mono.resize(frames);
    for (std::size_t i = 0; i < frames; ++i)
        out.mono[i] = std::int16_t(sum[i] / int(channels));
    return out;
}
} // namespace tlc
