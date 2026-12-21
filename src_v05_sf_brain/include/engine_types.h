#pragma once
#include <cstdint>
#include <string>

using U64 = uint64_t;

inline uint32_t encode_move_v05(int from, int to, int piece, int promo, int cap, int dbl, int ep, int cas) {
    return static_cast<uint32_t>((from & 0x3f) | ((to & 0x3f) << 6) | ((piece & 0x7) << 12) |
                                  ((promo & 0x7) << 15) | ((cap & 0x1) << 18) |
                                  ((dbl & 0x1) << 19) | ((ep & 0x1) << 20) | ((cas & 0x1) << 21));
}

inline int m_from_v05(uint32_t m)  { return static_cast<int>(m & 0x3f); }
inline int m_to_v05(uint32_t m)    { return static_cast<int>((m >> 6) & 0x3f); }
inline int m_promo_v05(uint32_t m) { return static_cast<int>((m >> 15) & 0x7); }

inline char promo_code_to_uci(int pr) {
    switch (pr) {
        case 4: return 'q';
        case 3: return 'r';
        case 2: return 'b';
        case 1: return 'n';
        default: return '\0';
    }
}
