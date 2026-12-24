#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstdlib>
#include <string>
#include <vector>

namespace discord {

struct QrMatrix {
    int size = 0; // 21..57 (Versions 1..10)
    std::vector<uint8_t> modules; // size * size, 1 = dark, 0 = light

    bool Get(int r, int c) const {
        if (r < 0 || c < 0 || r >= size || c >= size) return false;
        return modules[static_cast<size_t>(r) * size + c] != 0;
    }
};

namespace detail {

struct QrVersionInfo {
    int total_codewords;
    int ec_codewords_per_block;
    int num_blocks_g1;
    int data_codewords_g1;
    int num_blocks_g2;
    int data_codewords_g2;
};

// ISO/IEC 18004 Error Correction Level Q (25% recovery) tables for Versions 1..10.
// Matches real Discord's QR density (~41x41 V6-Q for 67-char https://discord.com/ra/<fp>)
// and easily tolerates a small centered Clyde badge.
inline constexpr std::array<QrVersionInfo, 10> kQrQTable = {{
    {26, 13, 1, 13, 0, 0},    // V1-Q  (21x21, 13 data cw)
    {44, 22, 1, 22, 0, 0},    // V2-Q  (25x25, 22 data cw)
    {70, 18, 2, 17, 0, 0},    // V3-Q  (29x29, 34 data cw)
    {100, 26, 2, 24, 0, 0},   // V4-Q  (33x33, 48 data cw)
    {134, 18, 2, 15, 2, 16},  // V5-Q  (37x37, 62 data cw)
    {172, 24, 4, 19, 0, 0},   // V6-Q  (41x41, 76 data cw)
    {196, 18, 2, 14, 4, 15},  // V7-Q  (45x45, 88 data cw)
    {242, 22, 4, 18, 2, 19},  // V8-Q  (49x49, 110 data cw)
    {292, 20, 4, 16, 4, 17},  // V9-Q  (53x53, 132 data cw)
    {346, 24, 6, 19, 2, 20},  // V10-Q (57x57, 154 data cw)
}};

inline uint8_t GfMul(uint8_t a, uint8_t b) {
    uint8_t res = 0;
    for (int i = 0; i < 8; ++i) {
        if (b & 1) res ^= a;
        bool hi = (a & 0x80) != 0;
        a = static_cast<uint8_t>(a << 1);
        if (hi) a ^= 0x1D; // x^8 + x^4 + x^3 + x^2 + 1 (0x11D)
        b >>= 1;
    }
    return res;
}

// Reed-Solomon generator polynomial coefficients (omitting the implicit leading x^degree = 1):
// (x - alpha^0)(x - alpha^1)...(x - alpha^(degree-1))
// gen[0] = coeff of x^(degree-1), ..., gen[degree-1] = constant term.
inline std::vector<uint8_t> RsGeneratorPoly(int degree) {
    std::vector<uint8_t> gen(static_cast<size_t>(degree), 0);
    gen[static_cast<size_t>(degree) - 1] = 1;
    uint8_t root = 1;
    for (int i = 0; i < degree; ++i) {
        for (int j = 0; j < degree; ++j) {
            gen[j] = GfMul(gen[j], root);
            if (j + 1 < degree) gen[j] ^= gen[j + 1];
        }
        root = GfMul(root, 2);
    }
    return gen;
}

inline std::vector<uint8_t> RsComputeRemainder(const std::vector<uint8_t>& data, int ec_len) {
    std::vector<uint8_t> gen = RsGeneratorPoly(ec_len);
    std::vector<uint8_t> rem(static_cast<size_t>(ec_len), 0);
    for (uint8_t b : data) {
        uint8_t factor = static_cast<uint8_t>(b ^ rem[0]);
        std::rotate(rem.begin(), rem.begin() + 1, rem.end());
        rem[static_cast<size_t>(ec_len) - 1] = 0;
        for (int i = 0; i < ec_len; ++i) {
            rem[i] ^= GfMul(gen[i], factor);
        }
    }
    return rem;
}

inline std::vector<int> GetAlignmentPositions(int version) {
    if (version <= 1) return {};
    int num_align = version / 7 + 2;
    int step = (version == 32) ? 26 : ((version * 4 + num_align * 2 + 1) / (num_align * 2 - 2)) * 2;
    std::vector<int> pos(static_cast<size_t>(num_align));
    pos[0] = 6;
    for (int i = num_align - 1, p = version * 4 + 10; i >= 1; --i, p -= step) {
        pos[static_cast<size_t>(i)] = p;
    }
    return pos;
}

inline void SetFunctionModule(std::vector<uint8_t>& modules, std::vector<uint8_t>& is_func, int size, int r, int c, bool dark) {
    if (r < 0 || c < 0 || r >= size || c >= size) return;
    modules[static_cast<size_t>(r) * size + c] = dark ? 1 : 0;
    is_func[static_cast<size_t>(r) * size + c] = 1;
}

inline void DrawFinderPattern(std::vector<uint8_t>& modules, std::vector<uint8_t>& is_func, int size, int r0, int c0) {
    for (int dr = -1; dr <= 7; ++dr) {
        for (int dc = -1; dc <= 7; ++dc) {
            int r = r0 + dr, c = c0 + dc;
            if (r < 0 || c < 0 || r >= size || c >= size) continue;
            bool dark = (dr >= 0 && dr <= 6 && dc >= 0 && dc <= 6) &&
                        (dr == 0 || dr == 6 || dc == 0 || dc == 6 || (dr >= 2 && dr <= 4 && dc >= 2 && dc <= 4));
            SetFunctionModule(modules, is_func, size, r, c, dark);
        }
    }
}

inline void DrawAlignmentPattern(std::vector<uint8_t>& modules, std::vector<uint8_t>& is_func, int size, int r0, int c0) {
    for (int dr = -2; dr <= 2; ++dr) {
        for (int dc = -2; dc <= 2; ++dc) {
            bool dark = ((std::max)(std::abs(dr), std::abs(dc)) != 1);
            SetFunctionModule(modules, is_func, size, r0 + dr, c0 + dc, dark);
        }
    }
}

// ISO/IEC 18004 Figure 25 format information placement (row, col):
// EC Level Q format indicator = 0b11 (3).
// Bit 14 (MSB) at (r=8, c=0) and (r=size-1, c=8); Bit 0 (LSB) at (r=0, c=8) and (r=8, c=size-1).
inline void DrawFormatBits(std::vector<uint8_t>& modules, std::vector<uint8_t>& is_func, int size, int mask) {
    int data = (3 << 3) | mask; // EC Level Q = 0b11
    int rem = data;
    for (int i = 0; i < 10; ++i) rem = (rem << 1) ^ ((rem >> 9) * 0x537);
    int bits = ((data << 10) | rem) ^ 0x5412;

    // First copy (around top-left finder)
    for (int i = 0; i <= 5; ++i) SetFunctionModule(modules, is_func, size, i, 8, ((bits >> i) & 1) != 0);
    SetFunctionModule(modules, is_func, size, 7, 8, ((bits >> 6) & 1) != 0);
    SetFunctionModule(modules, is_func, size, 8, 8, ((bits >> 7) & 1) != 0);
    SetFunctionModule(modules, is_func, size, 8, 7, ((bits >> 8) & 1) != 0);
    for (int i = 9; i < 15; ++i) SetFunctionModule(modules, is_func, size, 8, 14 - i, ((bits >> i) & 1) != 0);

    // Second copy (top-right horizontal bits 0..7, bottom-left vertical bits 8..14 + dark module)
    for (int i = 0; i < 8; ++i) SetFunctionModule(modules, is_func, size, 8, size - 1 - i, ((bits >> i) & 1) != 0);
    for (int i = 8; i < 15; ++i) SetFunctionModule(modules, is_func, size, size - 15 + i, 8, ((bits >> i) & 1) != 0);
    SetFunctionModule(modules, is_func, size, size - 8, 8, true); // Always-dark module
}

inline void DrawVersionBits(std::vector<uint8_t>& modules, std::vector<uint8_t>& is_func, int size, int version) {
    if (version < 7) return;
    int rem = version;
    for (int i = 0; i < 12; ++i) rem = (rem << 1) ^ ((rem >> 11) * 0x1F25);
    int bits = (version << 12) | rem;
    for (int i = 0; i < 18; ++i) {
        bool dark = ((bits >> i) & 1) != 0;
        int a = size - 11 + (i % 3);
        int b = i / 3;
        SetFunctionModule(modules, is_func, size, a, b, dark);
        SetFunctionModule(modules, is_func, size, b, a, dark);
    }
}

inline bool MaskBit(int mask, int r, int c) {
    switch (mask) {
        case 0: return ((r + c) % 2) == 0;
        case 1: return (r % 2) == 0;
        case 2: return (c % 3) == 0;
        case 3: return ((r + c) % 3) == 0;
        case 4: return ((r / 2 + c / 3) % 2) == 0;
        case 5: return ((r * c) % 2 + (r * c) % 3) == 0;
        case 6: return (((r * c) % 2 + (r * c) % 3) % 2) == 0;
        case 7: return (((r + c) % 2 + (r * c) % 3) % 2) == 0;
        default: return false;
    }
}

inline int ComputePenalty(const std::vector<uint8_t>& m, int size) {
    int penalty = 0;
    for (int r = 0; r < size; ++r) {
        int run = 1;
        for (int c = 1; c < size; ++c) {
            if (m[static_cast<size_t>(r) * size + c] == m[static_cast<size_t>(r) * size + c - 1]) {
                ++run;
            } else {
                if (run >= 5) penalty += 3 + (run - 5);
                run = 1;
            }
        }
        if (run >= 5) penalty += 3 + (run - 5);
    }
    for (int c = 0; c < size; ++c) {
        int run = 1;
        for (int r = 1; r < size; ++r) {
            if (m[static_cast<size_t>(r) * size + c] == m[static_cast<size_t>(r - 1) * size + c]) {
                ++run;
            } else {
                if (run >= 5) penalty += 3 + (run - 5);
                run = 1;
            }
        }
        if (run >= 5) penalty += 3 + (run - 5);
    }
    for (int r = 0; r < size - 1; ++r) {
        for (int c = 0; c < size - 1; ++c) {
            uint8_t v = m[static_cast<size_t>(r) * size + c];
            if (v == m[static_cast<size_t>(r) * size + c + 1] &&
                v == m[static_cast<size_t>(r + 1) * size + c] &&
                v == m[static_cast<size_t>(r + 1) * size + c + 1]) {
                penalty += 3;
            }
        }
    }
    return penalty;
}

} // namespace detail

inline QrMatrix EncodeQrCode(const std::string& text) {
    QrMatrix out;
    if (text.empty()) return out;

    int version = -1;
    for (int v = 1; v <= 10; ++v) {
        const auto& info = detail::kQrQTable[static_cast<size_t>(v - 1)];
        int data_cw = info.num_blocks_g1 * info.data_codewords_g1 + info.num_blocks_g2 * info.data_codewords_g2;
        int header_bits = 4 + (v <= 9 ? 8 : 16);
        int needed_bits = header_bits + static_cast<int>(text.size()) * 8;
        if (needed_bits <= data_cw * 8) {
            version = v;
            break;
        }
    }
    if (version < 0) return out;

    const auto& info = detail::kQrQTable[static_cast<size_t>(version - 1)];
    int total_data_cw = info.num_blocks_g1 * info.data_codewords_g1 + info.num_blocks_g2 * info.data_codewords_g2;

    // Byte mode (0100)
    std::vector<uint8_t> bits;
    auto push_bits = [&](uint32_t val, int n) {
        for (int i = n - 1; i >= 0; --i) bits.push_back(static_cast<uint8_t>((val >> i) & 1));
    };
    push_bits(0b0100, 4);
    push_bits(static_cast<uint32_t>(text.size()), version <= 9 ? 8 : 16);
    for (unsigned char ch : text) push_bits(ch, 8);

    int max_bits = total_data_cw * 8;
    int term = (std::min)(4, max_bits - static_cast<int>(bits.size()));
    for (int i = 0; i < term; ++i) bits.push_back(0);
    while (bits.size() % 8 != 0) bits.push_back(0);

    std::vector<uint8_t> data_cw;
    data_cw.reserve(static_cast<size_t>(total_data_cw));
    for (size_t i = 0; i < bits.size(); i += 8) {
        uint8_t b = 0;
        for (int j = 0; j < 8; ++j) b = static_cast<uint8_t>((b << 1) | bits[i + j]);
        data_cw.push_back(b);
    }
    const uint8_t pad_bytes[2] = {0xEC, 0x11};
    int pad_idx = 0;
    while (static_cast<int>(data_cw.size()) < total_data_cw) {
        data_cw.push_back(pad_bytes[pad_idx & 1]);
        ++pad_idx;
    }

    int total_blocks = info.num_blocks_g1 + info.num_blocks_g2;
    std::vector<std::vector<uint8_t>> data_blocks(static_cast<size_t>(total_blocks));
    std::vector<std::vector<uint8_t>> ec_blocks(static_cast<size_t>(total_blocks));
    size_t offset = 0;
    for (int b = 0; b < total_blocks; ++b) {
        int len = (b < info.num_blocks_g1) ? info.data_codewords_g1 : info.data_codewords_g2;
        data_blocks[b].assign(data_cw.begin() + static_cast<ptrdiff_t>(offset),
                              data_cw.begin() + static_cast<ptrdiff_t>(offset + len));
        offset += static_cast<size_t>(len);
        ec_blocks[b] = detail::RsComputeRemainder(data_blocks[b], info.ec_codewords_per_block);
    }

    std::vector<uint8_t> final_cw;
    final_cw.reserve(static_cast<size_t>(info.total_codewords));
    int max_data_len = (std::max)(info.data_codewords_g1, info.data_codewords_g2);
    for (int i = 0; i < max_data_len; ++i) {
        for (int b = 0; b < total_blocks; ++b) {
            if (i < static_cast<int>(data_blocks[b].size())) final_cw.push_back(data_blocks[b][i]);
        }
    }
    for (int i = 0; i < info.ec_codewords_per_block; ++i) {
        for (int b = 0; b < total_blocks; ++b) {
            final_cw.push_back(ec_blocks[b][i]);
        }
    }

    int size = version * 4 + 17;
    std::vector<uint8_t> modules(static_cast<size_t>(size) * size, 0);
    std::vector<uint8_t> is_func(static_cast<size_t>(size) * size, 0);

    // Timing patterns
    for (int i = 0; i < size; ++i) {
        detail::SetFunctionModule(modules, is_func, size, 6, i, (i % 2) == 0);
        detail::SetFunctionModule(modules, is_func, size, i, 6, (i % 2) == 0);
    }
    // Finder patterns
    detail::DrawFinderPattern(modules, is_func, size, 0, 0);
    detail::DrawFinderPattern(modules, is_func, size, 0, size - 7);
    detail::DrawFinderPattern(modules, is_func, size, size - 7, 0);
    // Alignment patterns
    auto align_pos = detail::GetAlignmentPositions(version);
    for (size_t i = 0; i < align_pos.size(); ++i) {
        for (size_t j = 0; j < align_pos.size(); ++j) {
            if ((i == 0 && j == 0) || (i == 0 && j == align_pos.size() - 1) || (i == align_pos.size() - 1 && j == 0)) {
                continue;
            }
            detail::DrawAlignmentPattern(modules, is_func, size, align_pos[i], align_pos[j]);
        }
    }
    // Reserve format & version bits
    detail::DrawFormatBits(modules, is_func, size, 0);
    detail::DrawVersionBits(modules, is_func, size, version);

    // Place data bits in zig-zag
    size_t bit_idx = 0;
    size_t total_bits = final_cw.size() * 8;
    for (int right = size - 1; right >= 1; right -= 2) {
        if (right == 6) right = 5;
        for (int vert = 0; vert < size; ++vert) {
            for (int j = 0; j < 2; ++j) {
                int c = right - j;
                bool upward = ((right + 1) & 2) == 0;
                int r = upward ? (size - 1 - vert) : vert;
                if (!is_func[static_cast<size_t>(r) * size + c] && bit_idx < total_bits) {
                    bool dark = ((final_cw[bit_idx >> 3] >> (7 - (bit_idx & 7))) & 1) != 0;
                    modules[static_cast<size_t>(r) * size + c] = dark ? 1 : 0;
                    ++bit_idx;
                }
            }
        }
    }

    int best_penalty = 1'000'000'000;
    std::vector<uint8_t> best_modules;
    for (int mask = 0; mask < 8; ++mask) {
        std::vector<uint8_t> trial = modules;
        for (int r = 0; r < size; ++r) {
            for (int c = 0; c < size; ++c) {
                if (!is_func[static_cast<size_t>(r) * size + c] && detail::MaskBit(mask, r, c)) {
                    trial[static_cast<size_t>(r) * size + c] ^= 1;
                }
            }
        }
        std::vector<uint8_t> dummy_func = is_func;
        detail::DrawFormatBits(trial, dummy_func, size, mask);
        int pen = detail::ComputePenalty(trial, size);
        if (pen < best_penalty) {
            best_penalty = pen;
            best_modules = std::move(trial);
        }
    }

    out.size = size;
    out.modules = std::move(best_modules);
    return out;
}

} // namespace discord
