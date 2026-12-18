// SPDX-License-Identifier: GPL-3.0-or-later
#include "zstd_decode.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cstring>

namespace tlc {
namespace {

using Bytes = std::span<const std::uint8_t>;

constexpr std::size_t MaxBlock = 128 * 1024;

struct Bad {}; // thrown inside this file only

void Need(bool ok) {
    if (!ok)
        throw Bad{};
}

std::uint64_t Little(Bytes b, std::size_t at, std::size_t n) {
    Need(at <= b.size() && n <= b.size() - at);
    std::uint64_t v = 0;
    for (std::size_t i = 0; i < n; ++i)
        v |= std::uint64_t(b[at + i]) << (8 * i);
    return v;
}

// Bits read from the end of the stream towards its start. Reading past the start gives zeros and
// makes `left` negative, as the format expects of the last state updates.
class BackBits {
public:
    explicit BackBits(Bytes b) : data_{b} {
        Need(!b.empty() && b.back() != 0);
        left_ = std::int64_t(b.size()) * 8 - std::countl_zero(b.back()) - 1;
    }
    std::uint32_t Peek(int n) const {
        if (n == 0)
            return 0;
        std::int64_t from = left_ - n;
        std::uint64_t v = 0;
        int shift = 0;
        if (from < 0) {
            if (from <= -n)
                return 0;
            shift = int(-from);
            from = 0;
        }
        const std::size_t at = std::size_t(from >> 3);
        const std::size_t have = std::min<std::size_t>(8, data_.size() - at);
        if (have == 8 && std::endian::native == std::endian::little)
            std::memcpy(&v, data_.data() + at, 8);
        else
            for (std::size_t i = 0; i < have; ++i)
                v |= std::uint64_t(data_[at + i]) << (8 * i);
        v >>= (from & 7);
        return std::uint32_t((v << shift) & ((std::uint64_t{1} << n) - 1));
    }
    void Skip(int n) {
        left_ -= n;
    }
    std::uint32_t Read(int n) {
        const auto v = Peek(n);
        Skip(n);
        return v;
    }
    std::int64_t Left() const {
        return left_;
    }

private:
    Bytes data_;
    std::int64_t left_;
};

struct FseCell {
    std::uint8_t symbol, bits;
    std::uint16_t base;
};
struct FseTable {
    int log = -1; // -1: not set yet
    std::vector<FseCell> cells;
};

FseTable BuildFse(std::span<const std::int16_t> counts, int log) {
    const std::uint32_t size = 1u << log;
    FseTable t{log, std::vector<FseCell>(size)};
    std::array<std::uint32_t, 256> next{};
    std::uint32_t high = size;
    for (std::size_t s = 0; s < counts.size(); ++s) {
        if (counts[s] == -1) {
            Need(high > 0);
            t.cells[--high].symbol = std::uint8_t(s);
            next[s] = 1;
        }
    }
    const std::uint32_t step = (size >> 1) + (size >> 3) + 3;
    std::uint32_t pos = 0;
    for (std::size_t s = 0; s < counts.size(); ++s) {
        if (counts[s] <= 0)
            continue;
        next[s] = std::uint32_t(counts[s]);
        for (int i = 0; i < counts[s]; ++i) {
            t.cells[pos].symbol = std::uint8_t(s);
            do {
                pos = (pos + step) & (size - 1);
            } while (pos >= high && pos != 0);
        }
    }
    Need(pos == 0);
    for (auto& c : t.cells) {
        const std::uint32_t n = next[c.symbol]++;
        Need(n != 0);
        c.bits = std::uint8_t(log - (std::bit_width(n) - 1));
        c.base = std::uint16_t((n << c.bits) - size);
    }
    return t;
}

// Reads a table description; `at` moves past it.
FseTable ReadFse(Bytes b, std::size_t& at, int max_log, std::size_t max_symbols) {
    std::uint64_t bit = std::uint64_t(at) * 8;
    const auto peek = [&](int n) {
        std::uint32_t v = 0;
        for (int i = 0; i < n; ++i) {
            const std::uint64_t p = bit + std::uint64_t(i);
            if ((p >> 3) < b.size())
                v |= std::uint32_t((b[std::size_t(p >> 3)] >> (p & 7)) & 1) << i;
        }
        return v;
    };
    Need(at < b.size());
    const int log = int(peek(4)) + 5;
    bit += 4;
    Need(log <= max_log);
    std::int32_t remaining = (1 << log) + 1;
    std::vector<std::int16_t> counts;
    while (remaining > 1) {
        Need((bit >> 3) < b.size() && counts.size() < max_symbols);
        const int bits = std::bit_width(std::uint32_t(remaining));
        const std::uint32_t low_max = (1u << bits) - 1 - std::uint32_t(remaining);
        const std::uint32_t full = peek(bits);
        std::uint32_t v = full & ((1u << (bits - 1)) - 1);
        if (v < low_max) {
            bit += std::uint64_t(bits - 1);
        } else {
            v = full;
            if (v >= (1u << (bits - 1)))
                v -= low_max;
            bit += std::uint64_t(bits);
        }
        const int count = int(v) - 1;
        remaining -= count < 0 ? -count : count;
        Need(remaining >= 1);
        counts.push_back(std::int16_t(count));
        if (count == 0) {
            for (;;) {
                const auto skip = peek(2);
                bit += 2;
                Need(counts.size() + skip <= max_symbols && (bit >> 3) <= b.size());
                counts.insert(counts.end(), skip, 0);
                if (skip != 3)
                    break;
            }
        }
    }
    at = std::size_t((bit + 7) >> 3);
    Need(at <= b.size());
    return BuildFse(counts, log);
}

struct HufCell {
    std::uint8_t symbol, bits;
};
struct HufTable {
    int log = 0; // 0: not set yet
    std::vector<HufCell> cells;
};

HufTable ReadHuffman(Bytes b, std::size_t& at) {
    Need(at < b.size());
    const std::uint8_t head = b[at++];
    std::array<std::uint8_t, 256> weights{};
    std::size_t count = 0;
    if (head >= 128) {
        count = head - 127u;
        const std::size_t bytes = (count + 1) / 2;
        Need(bytes <= b.size() - at);
        for (std::size_t i = 0; i < count; ++i)
            weights[i] = i % 2 ? b[at + i / 2] & 15 : b[at + i / 2] >> 4;
        at += bytes;
    } else {
        Need(head != 0 && head <= b.size() - at);
        const Bytes part = b.subspan(at, head);
        at += head;
        std::size_t used = 0;
        const FseTable t = ReadFse(part, used, 6, 256);
        BackBits bits{part.subspan(used)};
        std::uint32_t s[2]{bits.Read(t.log), bits.Read(t.log)};
        Need(bits.Left() >= 0);
        for (int turn = 0;; turn ^= 1) {
            const FseCell c = t.cells[s[turn]];
            Need(count < 254);
            weights[count++] = c.symbol;
            if (bits.Left() < c.bits) {
                weights[count++] = t.cells[s[turn ^ 1]].symbol;
                break;
            }
            s[turn] = c.base + bits.Read(c.bits);
        }
    }
    std::uint32_t total = 0;
    for (std::size_t i = 0; i < count; ++i) {
        Need(weights[i] <= 11);
        total += weights[i] ? 1u << (weights[i] - 1) : 0;
    }
    Need(total != 0);
    const int log = std::bit_width(total);
    Need(log <= 11);
    const std::uint32_t rest = (1u << log) - total;
    Need(std::has_single_bit(rest));
    weights[count++] = std::uint8_t(std::bit_width(rest));
    HufTable t{log, std::vector<HufCell>(std::size_t{1} << log)};
    std::size_t pos = 0;
    for (int w = 1; w <= log; ++w) {
        for (std::size_t s = 0; s < count; ++s) {
            if (weights[s] != w)
                continue;
            const std::size_t n = std::size_t{1} << (w - 1);
            Need(pos + n <= t.cells.size());
            std::fill_n(t.cells.begin() + std::ptrdiff_t(pos), n,
                        HufCell{std::uint8_t(s), std::uint8_t(log + 1 - w)});
            pos += n;
        }
    }
    Need(pos == t.cells.size());
    return t;
}

void HuffmanStream(const HufTable& t, Bytes b, std::uint8_t* out, std::size_t n) {
    BackBits bits{b};
    for (std::size_t i = 0; i < n; ++i) {
        const HufCell c = t.cells[bits.Peek(t.log)];
        out[i] = c.symbol;
        bits.Skip(c.bits);
    }
    Need(bits.Left() == 0);
}

constexpr std::array<std::int16_t, 36> LitDefault{4, 3, 2, 2, 2, 2, 2, 2, 2, 2,  2,  2,
                                                  2, 1, 1, 1, 2, 2, 2, 2, 2, 2,  2,  2,
                                                  2, 3, 2, 1, 1, 1, 1, 1, -1, -1, -1, -1};
constexpr std::array<std::int16_t, 53> MatchDefault{
    1, 4, 3, 2, 2, 2, 2, 2, 2, 1, 1, 1, 1, 1, 1, 1, 1, 1,  1,  1,  1,  1,  1,  1,  1, 1, 1,
    1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, -1, -1, -1, -1, -1, -1, -1};
constexpr std::array<std::int16_t, 29> OffsetDefault{1, 1, 1, 1, 1, 1, 2, 2, 2, 1,
                                                     1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
                                                     1, 1, 1, 1, -1, -1, -1, -1, -1};

struct Extra {
    std::uint32_t base;
    std::uint8_t bits;
};
constexpr std::array<Extra, 36> LitCodes{{{0, 0},    {1, 0},    {2, 0},     {3, 0},     {4, 0},
                                          {5, 0},    {6, 0},    {7, 0},     {8, 0},     {9, 0},
                                          {10, 0},   {11, 0},   {12, 0},    {13, 0},    {14, 0},
                                          {15, 0},   {16, 1},   {18, 1},    {20, 1},    {22, 1},
                                          {24, 2},   {28, 2},   {32, 3},    {40, 3},    {48, 4},
                                          {64, 6},   {128, 7},  {256, 8},   {512, 9},   {1024, 10},
                                          {2048, 11}, {4096, 12}, {8192, 13}, {16384, 14}, {32768, 15},
                                          {65536, 16}}};
Extra MatchCode(std::uint32_t code) {
    constexpr std::array<Extra, 21> Tail{{{35, 1}, {37, 1}, {39, 1}, {41, 1}, {43, 2}, {47, 2}, {51, 3},
                                          {59, 3}, {67, 4}, {83, 4}, {99, 5}, {131, 7}, {259, 8}, {515, 9},
                                          {1027, 10}, {2051, 11}, {4099, 12}, {8195, 13}, {16387, 14},
                                          {32771, 15}, {65539, 16}}};
    return code < 32 ? Extra{code + 3, 0} : Tail[code - 32];
}

struct Frame {
    std::vector<std::uint8_t>& out;
    std::size_t start, limit;
    HufTable huffman;
    FseTable tables[3]; // literal lengths, offsets, match lengths
    std::uint32_t repeat[3]{1, 4, 8};
    std::vector<std::uint8_t> literals;

    void Grow(std::size_t n) const {
        Need(n <= limit - out.size());
    }

    std::size_t Literals(Bytes b) {
        Need(!b.empty());
        const int type = b[0] & 3, format = (b[0] >> 2) & 3;
        if (type < 2) {
            const std::size_t head = format == 1 ? 2 : format == 3 ? 3 : 1;
            const auto raw = Little(b, 0, head);
            const std::size_t n = std::size_t(head == 1 ? raw >> 3 : raw >> 4);
            Need(n <= MaxBlock);
            if (type == 0) {
                Need(n <= b.size() - head);
                literals.assign(b.begin() + std::ptrdiff_t(head), b.begin() + std::ptrdiff_t(head + n));
                return head + n;
            }
            Need(b.size() > head);
            literals.assign(n, b[head]);
            return head + 1;
        }
        const std::size_t head = format < 2 ? 3 : format == 2 ? 4 : 5;
        const int width = format < 2 ? 10 : format == 2 ? 14 : 18;
        const auto raw = Little(b, 0, head) >> 4;
        const std::size_t n = std::size_t(raw & ((1u << width) - 1));
        const std::size_t packed = std::size_t((raw >> width) & ((1u << width) - 1));
        Need(n <= MaxBlock && packed <= b.size() - head);
        const Bytes body = b.subspan(head, packed);
        std::size_t at = 0;
        if (type == 2)
            huffman = ReadHuffman(body, at);
        Need(huffman.log != 0);
        literals.resize(n);
        if (format == 0) {
            HuffmanStream(huffman, body.subspan(at), literals.data(), n);
            return head + packed;
        }
        std::size_t sizes[3];
        for (auto& s : sizes) {
            s = std::size_t(Little(body, at, 2));
            at += 2;
        }
        const std::size_t part = (n + 3) / 4;
        Need(part * 3 <= n);
        for (std::size_t i = 0; i < 4; ++i) {
            const std::size_t size = i < 3 ? sizes[i] : body.size() - at;
            Need(size <= body.size() - at);
            HuffmanStream(huffman, body.subspan(at, size), literals.data() + part * i,
                          i < 3 ? part : n - part * 3);
            at += size;
        }
        return head + packed;
    }

    void Table(int which, int mode, Bytes b, std::size_t& at) {
        constexpr int MaxLog[3]{9, 8, 9};
        constexpr std::size_t MaxSymbols[3]{36, 32, 53};
        auto& t = tables[which];
        if (mode == 0) {
            t = which == 0   ? BuildFse(LitDefault, 6)
                : which == 1 ? BuildFse(OffsetDefault, 5)
                             : BuildFse(MatchDefault, 6);
        } else if (mode == 1) {
            Need(at < b.size() && b[at] < MaxSymbols[which]);
            t = {0, {FseCell{b[at++], 0, 0}}};
        } else if (mode == 2) {
            t = ReadFse(b, at, MaxLog[which], MaxSymbols[which]);
        }
        Need(t.log >= 0);
    }

    void Compressed(Bytes b) {
        std::size_t at = Literals(b);
        Need(at < b.size());
        std::size_t count = b[at++];
        if (count >= 255) {
            count = std::size_t(Little(b, at, 2)) + 0x7F00;
            at += 2;
        } else if (count >= 128) {
            count = ((count - 128) << 8) + std::size_t(Little(b, at, 1));
            ++at;
        }
        std::size_t lit = 0;
        if (count != 0) {
            Need(at < b.size());
            const std::uint8_t modes = b[at++];
            Table(0, modes >> 6, b, at);
            Table(1, (modes >> 4) & 3, b, at);
            Table(2, (modes >> 2) & 3, b, at);
            BackBits bits{b.subspan(at)};
            std::uint32_t s[3];
            for (int i = 0; i < 3; ++i)
                s[i] = bits.Read(tables[i].log);
            for (std::size_t i = 0; i < count; ++i) {
                const FseCell l = tables[0].cells[s[0]], o = tables[1].cells[s[1]], m = tables[2].cells[s[2]];
                Need(o.symbol < 32);
                // An offset can take 31 bits: read it in two halves.
                std::uint64_t offset = std::uint64_t{1} << o.symbol;
                const int high = o.symbol > 16 ? o.symbol - 16 : 0;
                offset += (std::uint64_t(bits.Read(high)) << (o.symbol - high));
                offset += bits.Read(o.symbol - high);
                const Extra me = MatchCode(m.symbol), le = LitCodes[l.symbol];
                const std::size_t match = me.base + bits.Read(me.bits);
                const std::size_t run = le.base + bits.Read(le.bits);
                Need(bits.Left() >= 0);
                std::uint32_t distance;
                if (offset > 3) {
                    distance = std::uint32_t(offset - 3);
                    repeat[2] = repeat[1];
                    repeat[1] = repeat[0];
                    repeat[0] = distance;
                } else {
                    const std::size_t pick = std::size_t(offset) - 1 + (run == 0);
                    distance = pick == 3 ? repeat[0] - 1 : repeat[pick];
                    if (pick != 0) {
                        if (pick != 1)
                            repeat[2] = repeat[1];
                        repeat[1] = repeat[0];
                        repeat[0] = distance;
                    }
                }
                Need(run <= literals.size() - lit);
                Grow(run + match);
                out.insert(out.end(), literals.begin() + std::ptrdiff_t(lit),
                           literals.begin() + std::ptrdiff_t(lit + run));
                lit += run;
                Need(distance != 0 && distance <= out.size() - start);
                const std::size_t from = out.size() - distance, to = out.size();
                out.resize(to + match);
                std::uint8_t* p = out.data();
                if (distance >= match)
                    std::memcpy(p + to, p + from, match);
                else
                    for (std::size_t k = 0; k < match; ++k)
                        p[to + k] = p[from + k];
                if (i + 1 < count) {
                    s[0] = l.base + bits.Read(l.bits);
                    s[2] = m.base + bits.Read(m.bits);
                    s[1] = o.base + bits.Read(o.bits);
                    Need(bits.Left() >= 0);
                }
            }
            Need(bits.Left() == 0);
        }
        Grow(literals.size() - lit);
        out.insert(out.end(), literals.begin() + std::ptrdiff_t(lit), literals.end());
    }
};

void DecodeAll(Bytes in, std::vector<std::uint8_t>& out, std::size_t limit) {
    std::size_t at = 0;
    while (at < in.size()) {
        const auto magic = std::uint32_t(Little(in, at, 4));
        at += 4;
        if ((magic & 0xFFFFFFF0u) == 0x184D2A50u) { // skippable frame
            const auto n = std::size_t(Little(in, at, 4));
            at += 4;
            Need(n <= in.size() - at);
            at += n;
            continue;
        }
        Need(magic == 0xFD2FB528u);
        const std::uint8_t flags = std::uint8_t(Little(in, at++, 1));
        const bool single = flags & 0x20;
        Need(!(flags & 0x08) && !(flags & 3)); // reserved bit, dictionary
        if (!single)
            ++at; // window size: we keep the whole output anyway
        constexpr std::size_t SizeBytes[4]{0, 2, 4, 8};
        const std::size_t n = flags >> 6 ? SizeBytes[flags >> 6] : single ? 1 : 0;
        if (n != 0) {
            const std::uint64_t size = Little(in, at, n) + (n == 2 ? 256 : 0);
            Need(size <= limit - out.size());
            out.reserve(out.size() + std::size_t(size));
        }
        at += n;
        Frame frame{out, out.size(), limit, {}, {}, {1, 4, 8}, {}};
        for (bool last = false; !last;) {
            const auto head = std::uint32_t(Little(in, at, 3));
            at += 3;
            last = head & 1;
            const std::size_t size = head >> 3;
            Need(size <= MaxBlock);
            switch ((head >> 1) & 3) {
            case 0:
                Need(size <= in.size() - at);
                frame.Grow(size);
                out.insert(out.end(), in.begin() + std::ptrdiff_t(at), in.begin() + std::ptrdiff_t(at + size));
                at += size;
                break;
            case 1:
                frame.Grow(size);
                out.insert(out.end(), size, std::uint8_t(Little(in, at, 1)));
                ++at;
                break;
            case 2:
                Need(size <= in.size() - at);
                frame.Compressed(in.subspan(at, size));
                at += size;
                break;
            default:
                throw Bad{};
            }
        }
        if (flags & 0x04) {
            Need(in.size() - at >= 4);
            at += 4;
        }
    }
}

} // namespace

std::optional<std::vector<std::uint8_t>> ZstdDecode(Bytes in, std::size_t max_output) {
    std::vector<std::uint8_t> out;
    try {
        Need(!in.empty());
        DecodeAll(in, out, max_output);
    } catch (const Bad&) {
        return std::nullopt;
    }
    return out;
}

} // namespace tlc
