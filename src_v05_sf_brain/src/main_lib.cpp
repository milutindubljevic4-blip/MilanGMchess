#include "promo_guard.h"
#include <iostream>
#include <atomic>
#include <thread>
#include <fstream>
#include <string>
#include <sstream>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <chrono>
#include <vector>

using U64 = uint64_t;

enum Color { WHITE = 0, BLACK = 1, BOTH = 2 };
enum Piece { PAWN = 0, KNIGHT = 1, BISHOP = 2, ROOK = 3, QUEEN = 4, KING = 5 };
enum Castle { WK = 1, WQ = 2, BK = 4, BQ = 8 };

const int INF = 50000;
const int MATE = 49000;
const int MAX_PLY = 64;

const U64 NOT_A_FILE = 0xfefefefefefefefeULL;
const U64 NOT_H_FILE = 0x7f7f7f7f7f7f7f7fULL;
const U64 NOT_AB_FILE = 0xfcfcfcfcfcfcfcfcULL;
const U64 NOT_GH_FILE = 0x3f3f3f3f3f3f3f3fULL;
const U64 FILE_A = 0x0101010101010101ULL;

inline int pop_count(U64 bb) { return __builtin_popcountll(bb); }
inline int lsb_index(U64 bb) { return __builtin_ctzll(bb); }
inline int pop_lsb(U64& bb) { int s = __builtin_ctzll(bb); bb &= bb - 1; return s; }

inline uint32_t encode_move(int from, int to, int piece, int promo, int cap, int dbl, int ep, int cas) {
    return (from) | (to << 6) | (piece << 12) | (promo << 15) |
           (cap << 18) | (dbl << 19) | (ep << 20) | (cas << 21);
}
inline int m_from(uint32_t m)   { return m & 0x3f; }
inline int m_to(uint32_t m)     { return (m >> 6) & 0x3f; }
inline int m_piece(uint32_t m)  { return (m >> 12) & 0x7; }
inline int m_promo(uint32_t m)  { return (m >> 15) & 0x7; }
inline bool m_cap(uint32_t m)   { return (m >> 18) & 1; }
inline bool m_dbl(uint32_t m)   { return (m >> 19) & 1; }
inline bool m_ep(uint32_t m)    { return (m >> 20) & 1; }
inline bool m_cas(uint32_t m)   { return (m >> 21) & 1; }

struct MoveList {
    uint32_t moves[256];
    int count = 0;
    void add(uint32_t m) { moves[count++] = m; }
};

U64 pawn_attacks[2][64];
U64 knight_attacks[64];
U64 king_attacks[64];
U64 file_masks[8];
U64 adjacent_file_masks[8];
U64 passed_masks[2][64];

U64 zob_piece[2][6][64];
U64 zob_castle[16];
U64 zob_ep[65];
U64 zob_side;

U64 rng_state = 0x9E3779B97F4A7C15ULL;
U64 next_rand64() {
    U64 x = rng_state;
    x ^= x << 13;
    x ^= x >> 7;
    x ^= x << 17;
    return rng_state = x;
}

void init_tables() {
    for (int f = 0; f < 8; f++) file_masks[f] = FILE_A << f;
    for (int f = 0; f < 8; f++) {
        adjacent_file_masks[f] = 0ULL;
        if (f > 0) adjacent_file_masks[f] |= file_masks[f - 1];
        if (f < 7) adjacent_file_masks[f] |= file_masks[f + 1];
    }

    for (int sq = 0; sq < 64; sq++) {
        U64 b = 1ULL << sq;
        int r = sq / 8, f = sq % 8;

        pawn_attacks[WHITE][sq] = ((b << 7) & NOT_H_FILE) | ((b << 9) & NOT_A_FILE);
        pawn_attacks[BLACK][sq] = ((b >> 7) & NOT_A_FILE) | ((b >> 9) & NOT_H_FILE);

        U64 n = 0;
        n |= (b << 17) & NOT_A_FILE;
        n |= (b << 15) & NOT_H_FILE;
        n |= (b << 10) & NOT_AB_FILE;
        n |= (b << 6)  & NOT_GH_FILE;
        n |= (b >> 17) & NOT_H_FILE;
        n |= (b >> 15) & NOT_A_FILE;
        n |= (b >> 10) & NOT_GH_FILE;
        n |= (b >> 6)  & NOT_AB_FILE;
        knight_attacks[sq] = n;

        U64 k = 0;
        k |= (b << 8) | (b >> 8);
        k |= ((b << 1) | (b << 9) | (b >> 7)) & NOT_A_FILE;
        k |= ((b >> 1) | (b >> 9) | (b << 7)) & NOT_H_FILE;
        king_attacks[sq] = k;

        U64 span = file_masks[f] | adjacent_file_masks[f];
        U64 wmask = 0ULL, bmask = 0ULL;
        for (int rr = r + 1; rr < 8; rr++) wmask |= (0xFFULL << (rr * 8));
        for (int rr = r - 1; rr >= 0; rr--) bmask |= (0xFFULL << (rr * 8));
        passed_masks[WHITE][sq] = span & wmask;
        passed_masks[BLACK][sq] = span & bmask;
    }

    for (int c = 0; c < 2; c++)
        for (int p = 0; p < 6; p++)
            for (int sq = 0; sq < 64; sq++)
                zob_piece[c][p][sq] = next_rand64();
    for (int i = 0; i < 16; i++) zob_castle[i] = next_rand64();
    for (int i = 0; i < 65; i++) zob_ep[i] = next_rand64();
    zob_side = next_rand64();
}

U64 bishop_attacks(int sq, U64 occ) {
    U64 att = 0;
    int tr = sq / 8, tf = sq % 8;
    for (int r = tr + 1, f = tf + 1; r <= 7 && f <= 7; r++, f++) {
        att |= 1ULL << (r * 8 + f);
        if (occ & (1ULL << (r * 8 + f))) break;
    }
    for (int r = tr + 1, f = tf - 1; r <= 7 && f >= 0; r++, f--) {
        att |= 1ULL << (r * 8 + f);
        if (occ & (1ULL << (r * 8 + f))) break;
    }
    for (int r = tr - 1, f = tf + 1; r >= 0 && f <= 7; r--, f++) {
        att |= 1ULL << (r * 8 + f);
        if (occ & (1ULL << (r * 8 + f))) break;
    }
    for (int r = tr - 1, f = tf - 1; r >= 0 && f >= 0; r--, f--) {
        att |= 1ULL << (r * 8 + f);
        if (occ & (1ULL << (r * 8 + f))) break;
    }
    return att;
}

U64 rook_attacks(int sq, U64 occ) {
    U64 att = 0;
    int tr = sq / 8, tf = sq % 8;
    for (int r = tr + 1; r <= 7; r++) {
        att |= 1ULL << (r * 8 + tf);
        if (occ & (1ULL << (r * 8 + tf))) break;
    }
    for (int r = tr - 1; r >= 0; r--) {
        att |= 1ULL << (r * 8 + tf);
        if (occ & (1ULL << (r * 8 + tf))) break;
    }
    for (int f = tf + 1; f <= 7; f++) {
        att |= 1ULL << (tr * 8 + f);
        if (occ & (1ULL << (tr * 8 + f))) break;
    }
    for (int f = tf - 1; f >= 0; f--) {
        att |= 1ULL << (tr * 8 + f);
        if (occ & (1ULL << (tr * 8 + f))) break;
    }
    return att;
}

inline U64 queen_attacks(int sq, U64 occ) {
    return bishop_attacks(sq, occ) | rook_attacks(sq, occ);
}

const int castle_rights[64] = {
    13, 15, 15, 15, 12, 15, 15, 14,
    15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15,
    15, 15, 15, 15, 15, 15, 15, 15,
     7, 15, 15, 15,  3, 15, 15, 11
};

struct Board {
    U64 pieces[2][6];
    U64 occupancies[3];
    U64 hash;
    int side;
    int enpassant;
    int castle;

    void clear() {
        std::memset(pieces, 0, sizeof(pieces));
        std::memset(occupancies, 0, sizeof(occupancies));
        hash = 0;
        side = WHITE;
        enpassant = -1;
        castle = 0;
    }

    void update_occ() {
        occupancies[WHITE] = occupancies[BLACK] = 0;
        for (int p = 0; p < 6; p++) {
            occupancies[WHITE] |= pieces[WHITE][p];
            occupancies[BLACK] |= pieces[BLACK][p];
        }
        occupancies[BOTH] = occupancies[WHITE] | occupancies[BLACK];
    }

    U64 compute_hash() const {
        U64 h = 0;
        for (int c = 0; c < 2; c++) {
            for (int p = 0; p < 6; p++) {
                U64 bb = pieces[c][p];
                while (bb) h ^= zob_piece[c][p][pop_lsb(bb)];
            }
        }
        h ^= zob_castle[castle];
        h ^= zob_ep[enpassant == -1 ? 64 : enpassant];
        if (side == BLACK) h ^= zob_side;
        return h;
    }

    void parse_fen(const std::string& fen) {
        clear();
        std::istringstream iss(fen);
        std::string board_part, side_part, castle_part, ep_part;
        iss >> board_part >> side_part >> castle_part >> ep_part;
        int rank = 7, file = 0;
        for (char c : board_part) {
            if (c == '/') { rank--; file = 0; }
            else if (c >= '1' && c <= '8') file += (c - '0');
            else {
                int col = (c >= 'A' && c <= 'Z') ? WHITE : BLACK;
                char lc = (col == WHITE) ? (c - 'A' + 'a') : c;
                int p = -1;
                if (lc == 'p') p = PAWN;
                else if (lc == 'n') p = KNIGHT;
                else if (lc == 'b') p = BISHOP;
                else if (lc == 'r') p = ROOK;
                else if (lc == 'q') p = QUEEN;
                else if (lc == 'k') p = KING;
                if (p != -1) pieces[col][p] |= (1ULL << (rank * 8 + file));
                file++;
            }
        }
        side = (side_part == "w") ? WHITE : BLACK;
        for (char c : castle_part) {
            if (c == 'K') castle |= WK;
            if (c == 'Q') castle |= WQ;
            if (c == 'k') castle |= BK;
            if (c == 'q') castle |= BQ;
        }
        if (!ep_part.empty() && ep_part != "-") {
            enpassant = (ep_part[1] - '1') * 8 + (ep_part[0] - 'a');
        }
        update_occ();
        hash = compute_hash();
    }

    bool is_attacked(int sq, int by) const {
        if (pawn_attacks[by ^ 1][sq] & pieces[by][PAWN]) return true;
        if (knight_attacks[sq] & pieces[by][KNIGHT]) return true;
        if (king_attacks[sq] & pieces[by][KING]) return true;
        if (bishop_attacks(sq, occupancies[BOTH]) & (pieces[by][BISHOP] | pieces[by][QUEEN])) return true;
        if (rook_attacks(sq, occupancies[BOTH]) & (pieces[by][ROOK] | pieces[by][QUEEN])) return true;
        return false;
    }

    bool in_check() const {
        int ksq = lsb_index(pieces[side][KING]);
        return is_attacked(ksq, side ^ 1);
    }

    int piece_on(int sq, int col) const {
        U64 b = 1ULL << sq;
        for (int p = 0; p < 6; p++) if (pieces[col][p] & b) return p;
        return -1;
    }

    void generate_moves(MoveList& list, bool caps_only = false) const {
        list.count = 0;
        int us = side, them = side ^ 1;
        U64 occ = occupancies[BOTH];
        U64 enemy = occupancies[them];
        U64 friendly = occupancies[us];

        U64 pawns = pieces[us][PAWN];
        while (pawns) {
            int from = pop_lsb(pawns);
            int r = from / 8;
            if (us == WHITE) {
                int to = from + 8;
                if (to < 64 && !(occ & (1ULL << to))) {
                    if (r == 6) {
                        for (int pr : {QUEEN, ROOK, BISHOP, KNIGHT})
                            list.add(encode_move(from, to, PAWN, pr, 0, 0, 0, 0));
                    } else if (!caps_only) {
                        list.add(encode_move(from, to, PAWN, 0, 0, 0, 0, 0));
                        if (r == 1 && !(occ & (1ULL << (from + 16))))
                            list.add(encode_move(from, from + 16, PAWN, 0, 0, 1, 0, 0));
                    }
                }
                U64 att = pawn_attacks[WHITE][from] & enemy;
                while (att) {
                    int t = pop_lsb(att);
                    if (r == 6) {
                        for (int pr : {QUEEN, ROOK, BISHOP, KNIGHT})
                            list.add(encode_move(from, t, PAWN, pr, 1, 0, 0, 0));
                    } else list.add(encode_move(from, t, PAWN, 0, 1, 0, 0, 0));
                }
                if (enpassant != -1 && (pawn_attacks[WHITE][from] & (1ULL << enpassant)))
                    list.add(encode_move(from, enpassant, PAWN, 0, 1, 0, 1, 0));
            } else {
                int to = from - 8;
                if (to >= 0 && !(occ & (1ULL << to))) {
                    if (r == 1) {
                        for (int pr : {QUEEN, ROOK, BISHOP, KNIGHT})
                            list.add(encode_move(from, to, PAWN, pr, 0, 0, 0, 0));
                    } else if (!caps_only) {
                        list.add(encode_move(from, to, PAWN, 0, 0, 0, 0, 0));
                        if (r == 6 && !(occ & (1ULL << (from - 16))))
                            list.add(encode_move(from, from - 16, PAWN, 0, 0, 1, 0, 0));
                    }
                }
                U64 att = pawn_attacks[BLACK][from] & enemy;
                while (att) {
                    int t = pop_lsb(att);
                    if (r == 1) {
                        for (int pr : {QUEEN, ROOK, BISHOP, KNIGHT})
                            list.add(encode_move(from, t, PAWN, pr, 1, 0, 0, 0));
                    } else list.add(encode_move(from, t, PAWN, 0, 1, 0, 0, 0));
                }
                if (enpassant != -1 && (pawn_attacks[BLACK][from] & (1ULL << enpassant)))
                    list.add(encode_move(from, enpassant, PAWN, 0, 1, 0, 1, 0));
            }
        }

        if (!caps_only) {
            if (us == WHITE) {
                if ((castle & WK) && !(occ & ((1ULL << 5) | (1ULL << 6))))
                    if (!is_attacked(4, BLACK) && !is_attacked(5, BLACK) && !is_attacked(6, BLACK))
                        list.add(encode_move(4, 6, KING, 0, 0, 0, 0, 1));
                if ((castle & WQ) && !(occ & ((1ULL << 3) | (1ULL << 2) | (1ULL << 1))))
                    if (!is_attacked(4, BLACK) && !is_attacked(3, BLACK) && !is_attacked(2, BLACK))
                        list.add(encode_move(4, 2, KING, 0, 0, 0, 0, 1));
            } else {
                if ((castle & BK) && !(occ & ((1ULL << 61) | (1ULL << 62))))
                    if (!is_attacked(60, WHITE) && !is_attacked(61, WHITE) && !is_attacked(62, WHITE))
                        list.add(encode_move(60, 62, KING, 0, 0, 0, 0, 1));
                if ((castle & BQ) && !(occ & ((1ULL << 59) | (1ULL << 58) | (1ULL << 57))))
                    if (!is_attacked(60, WHITE) && !is_attacked(59, WHITE) && !is_attacked(58, WHITE))
                        list.add(encode_move(60, 58, KING, 0, 0, 0, 0, 1));
            }
        }

        U64 targets_mask = caps_only ? enemy : ~friendly;
        for (int p = KNIGHT; p <= KING; p++) {
            U64 bb = pieces[us][p];
            while (bb) {
                int from = pop_lsb(bb);
                U64 att = 0;
                if (p == KNIGHT) att = knight_attacks[from];
                else if (p == BISHOP) att = bishop_attacks(from, occ);
                else if (p == ROOK) att = rook_attacks(from, occ);
                else if (p == QUEEN) att = queen_attacks(from, occ);
                else if (p == KING) att = king_attacks[from];
                att &= targets_mask;
                while (att) {
                    int to = pop_lsb(att);
                    int cap = (enemy & (1ULL << to)) ? 1 : 0;
                    list.add(encode_move(from, to, p, 0, cap, 0, 0, 0));
                }
            }
        }
    }

    bool make_move(uint32_t m) {
        Board copy = *this;
        int from = m_from(m), to = m_to(m), piece = m_piece(m), promo = m_promo(m);
        int us = side, them = side ^ 1;
        U64 fbit = 1ULL << from, tbit = 1ULL << to;

        hash ^= zob_castle[castle];
        hash ^= zob_ep[enpassant == -1 ? 64 : enpassant];

        pieces[us][piece] ^= fbit | tbit;
        hash ^= zob_piece[us][piece][from] ^ zob_piece[us][piece][to];

        if (m_cap(m)) {
            if (m_ep(m)) {
                int cap_sq = (us == WHITE) ? (to - 8) : (to + 8);
                pieces[them][PAWN] &= ~(1ULL << cap_sq);
                hash ^= zob_piece[them][PAWN][cap_sq];
            } else {
                for (int p = 0; p < 6; p++) {
                    if (pieces[them][p] & tbit) {
                        pieces[them][p] &= ~tbit;
                        hash ^= zob_piece[them][p][to];
                        break;
                    }
                }
            }
        }
        if (promo) {
            pieces[us][PAWN] &= ~tbit;
            pieces[us][promo] |= tbit;
            hash ^= zob_piece[us][PAWN][to] ^ zob_piece[us][promo][to];
        }
        if (m_cas(m)) {
            if (to == 6)       { pieces[WHITE][ROOK] ^= (1ULL << 7) | (1ULL << 5); hash ^= zob_piece[WHITE][ROOK][7] ^ zob_piece[WHITE][ROOK][5]; }
            else if (to == 2)  { pieces[WHITE][ROOK] ^= (1ULL << 0) | (1ULL << 3); hash ^= zob_piece[WHITE][ROOK][0] ^ zob_piece[WHITE][ROOK][3]; }
            else if (to == 62) { pieces[BLACK][ROOK] ^= (1ULL << 63) | (1ULL << 61); hash ^= zob_piece[BLACK][ROOK][63] ^ zob_piece[BLACK][ROOK][61]; }
            else if (to == 58) { pieces[BLACK][ROOK] ^= (1ULL << 56) | (1ULL << 59); hash ^= zob_piece[BLACK][ROOK][56] ^ zob_piece[BLACK][ROOK][59]; }
        }

        enpassant = m_dbl(m) ? ((us == WHITE) ? from + 8 : from - 8) : -1;
        castle &= castle_rights[from] & castle_rights[to];
        side ^= 1;
        hash ^= zob_castle[castle];
        hash ^= zob_ep[enpassant == -1 ? 64 : enpassant];
        hash ^= zob_side;

        update_occ();

        int ksq = lsb_index(pieces[us][KING]);
        if (is_attacked(ksq, them)) {
            *this = copy;
            return false;
        }
        return true;
    }

    void make_null() {
        hash ^= zob_ep[enpassant == -1 ? 64 : enpassant];
        enpassant = -1;
        hash ^= zob_ep[64];
        side ^= 1;
        hash ^= zob_side;
    }

    void print() const {
        const char ascii[2][6] = {{'P','N','B','R','Q','K'}, {'p','n','b','r','q','k'}};
        std::cout << "\n";
        for (int r = 7; r >= 0; r--) {
            std::cout << (r + 1) << "  ";
            for (int f = 0; f < 8; f++) {
                U64 bit = 1ULL << (r * 8 + f);
                char ch = '.';
                for (int c = 0; c < 2; c++)
                    for (int p = 0; p < 6; p++)
                        if (pieces[c][p] & bit) ch = ascii[c][p];
                std::cout << ch << " ";
            }
            std::cout << "\n";
        }
        std::cout << "\n   a b c d e f g h\nNa potezu: " << (side == WHITE ? "Bijeli" : "Crni") << "\n\n";
    }
};

std::string move_to_uci(uint32_t m) {
    if (!m) return "0000";
    int f = m_from(m), t = m_to(m), pr = m_promo(m);
    std::string s;
    s += char('a' + (f % 8));
    s += char('1' + (f / 8));
    s += char('a' + (t % 8));
    s += char('1' + (t / 8));
    if (pr == KNIGHT) s += 'n';
    else if (pr == BISHOP) s += 'b';
    else if (pr == ROOK) s += 'r';
    else if (pr == QUEEN) s += 'q';
    return s;
}

U64 perft_nodes(Board& b, int depth) {
    if (depth == 0) return 1ULL;
    MoveList list;
    b.generate_moves(list);
    U64 nodes = 0;
    for (int i = 0; i < list.count; i++) {
        Board copy = b;
        if (!copy.make_move(list.moves[i])) continue;
        nodes += perft_nodes(copy, depth - 1);
    }
    return nodes;
}

struct SimpleNNUE {
    static constexpr int IN_SIZE = 768;
    static constexpr int HIDDEN = 128;
    bool loaded = false;
    std::vector<int16_t> w1;
    std::vector<int16_t> b1;
    std::vector<int16_t> w2;
    int32_t b2 = 0;

    bool load(const std::string& path) {
        std::ifstream f(path, std::ios::binary);
        if (!f) return false;
        w1.resize(IN_SIZE * HIDDEN);
        b1.resize(HIDDEN);
        w2.resize(HIDDEN * 2);
        f.read(reinterpret_cast<char*>(w1.data()), w1.size() * sizeof(int16_t));
        f.read(reinterpret_cast<char*>(b1.data()), b1.size() * sizeof(int16_t));
        f.read(reinterpret_cast<char*>(w2.data()), w2.size() * sizeof(int16_t));
        f.read(reinterpret_cast<char*>(&b2), sizeof(int32_t));
            char extra;
            if (!f || f.get(extra)) { w1.clear(); b1.clear(); w2.clear(); loaded = false; return false; }
        loaded = true;
        return loaded;
    }

    int evaluate(const Board& b) const {
        int32_t acc[2][HIDDEN];
        for (int h = 0; h < HIDDEN; h++) {
            acc[WHITE][h] = b1[h];
            acc[BLACK][h] = b1[h];
        }
        for (int c = 0; c < 2; c++) {
            for (int p = 0; p < 6; p++) {
                U64 bb = b.pieces[c][p];
                while (bb) {
                    int sq = pop_lsb(bb);
                    int idx_w = c * 384 + p * 64 + sq;
                    int idx_b = (c ^ 1) * 384 + p * 64 + (sq ^ 56);
                    for (int h = 0; h < HIDDEN; h++) {
                        acc[WHITE][h] += w1[idx_w * HIDDEN + h];
                        acc[BLACK][h] += w1[idx_b * HIDDEN + h];
                    }
                }
            }
        }
        int us = b.side, them = b.side ^ 1;
        int64_t out = b2;
        for (int h = 0; h < HIDDEN; h++) {
            int32_t u = std::clamp(acc[us][h], 0, 255);
            int32_t t = std::clamp(acc[them][h], 0, 255);
            out += u * w2[h] + t * w2[HIDDEN + h];
        }
        return static_cast<int>(out / 256);
    }
};

SimpleNNUE nnue;
int nnue_blend = 25;
int num_threads = 1;

const int phase_inc[6] = {0, 1, 1, 2, 4, 0};
const int mg_val[6] = {82, 337, 365, 477, 1025, 0};
const int eg_val[6] = {94, 281, 297, 512,  936, 0};

const int mg_pst[6][64] = {
    { 0,0,0,0,0,0,0,0, -35,-1,-20,-23,-15,24,38,-22, -26,-4,-4,-10,3,3,33,-12, -27,-2,-5,12,17,6,10,-25, -14,13,6,21,23,12,17,-23, -6,7,26,31,65,56,25,-20, 98,134,61,95,68,126,34,-11, 0,0,0,0,0,0,0,0 },
    { -105,-21,-58,-33,-17,-28,-19,-23, -29,-53,-12,-3,-1,18,-14,-19, -23,-9,12,10,19,17,25,-16, -13,4,16,13,28,19,21,-8, -9,17,19,53,37,69,18,22, -47,60,37,65,84,129,73,44, -73,-41,72,36,23,62,7,-17, -167,-89,-34,-49,61,-97,-15,-107 },
    { -33,-3,-14,-21,-13,-12,-39,-21, 4,15,16,0,7,21,33,1, 0,15,15,15,14,27,18,10, -6,13,13,26,34,12,10,4, -4,5,19,50,37,37,7,-2, -16,37,43,40,35,50,37,-2, -26,16,-18,-13,30,59,18,-47, -29,4,-82,-37,-25,-42,7,-8 },
    { -19,-13,1,17,16,7,-37,-26, -44,-16,-20,-9,-1,11,-6,-71, -45,-25,-16,-17,3,0,-5,-33, -36,-26,-12,-1,9,-7,6,-23, -24,-11,7,26,24,35,-8,-20, -5,19,26,36,17,45,61,16, 27,32,58,62,80,67,26,44, 32,42,32,51,63,9,31,43 },
    { -1,-18,-9,10,-15,-25,-31,-50, -35,-8,11,2,8,15,-3,1, -14,2,-11,-2,-5,2,14,5, -9,-26,-9,-10,-2,-4,3,-3, -27,-27,-16,-16,-1,17,-2,1, -13,-17,7,8,29,56,47,57, -24,-39,-5,1,-16,57,28,54, -28,0,29,12,59,44,43,45 },
    { -15,36,12,-54,8,-28,24,14, 1,7,-8,-64,-43,-16,9,8, -14,-14,-22,-46,-44,-30,-15,-27, -49,-1,-27,-39,-46,-44,-33,-51, -17,-20,-12,-27,-30,-25,-14,-36, -9,24,2,-16,-20,6,22,-22, 29,-1,-20,-7,-8,-4,-38,-29, -65,23,16,-15,-56,-34,2,13 }
};

const int eg_pst[6][64] = {
    { 0,0,0,0,0,0,0,0, 13,8,8,10,13,0,2,-7, 4,7,-6,1,0,-5,-1,-8, 13,9,-3,-7,-7,-8,3,-1, 32,24,13,5,-2,4,17,17, 94,100,85,67,56,53,82,84, 178,173,158,134,147,132,165,187, 0,0,0,0,0,0,0,0 },
    { -29,-51,-23,-15,-22,-18,-50,-64, -42,-20,-10,-5,-2,-20,-23,-44, -23,-3,-1,15,10,-3,-20,-22, -18,-6,16,25,16,17,4,-18, -17,3,22,22,22,11,8,-18, -24,-20,10,9,-1,-9,-19,-41, -25,-8,-25,-2,-9,-25,-24,-52, -58,-38,-13,-28,-31,-27,-63,-99 },
    { -23,-9,-23,-5,-9,-16,-5,-17, -14,-18,-7,-1,4,-9,-15,-27, -12,-3,8,10,13,3,-7,-15, -6,3,13,19,7,10,-3,-9, -3,9,12,9,14,10,3,2, 2,-8,0,-1,-2,6,0,4, -8,-4,7,-12,-3,-13,-4,-14, -14,-21,-11,-8,-7,-9,-17,-24 },
    { -9,2,3,-1,-5,-13,4,-20, -6,-6,0,2,-9,-9,-11,-3, -4,0,-5,-1,-7,-12,-8,-16, 3,5,8,4,-5,-6,-8,-11, 4,3,13,1,2,1,-1,2, 7,7,7,5,4,-3,-5,-3, 11,13,13,11,-3,3,8,3, 13,10,18,15,12,12,8,5 },
    { -33,-28,-22,-43,-5,-32,-20,-41, -22,-23,-30,-16,-16,-23,-36,-32, -16,-27,15,6,9,17,10,5, -18,28,19,47,31,34,39,23, 3,22,24,45,57,40,57,36, -20,6,9,49,47,35,19,9, -17,20,32,41,58,25,30,0, -9,22,22,27,27,19,10,20 },
    { -53,-34,-21,-11,-28,-14,-24,-43, -27,-11,4,13,14,4,-5,-17, -19,-3,11,21,23,16,7,-9, -18,-4,21,24,27,23,9,-11, -8,22,24,27,26,33,26,3, 10,17,23,15,20,45,44,13, -12,17,14,17,17,38,23,11, -74,-35,-18,-18,-11,15,4,-17 }
};

const int passed_bonus_mg[8] = {0, 5, 10, 20, 35, 60, 100, 0};
const int passed_bonus_eg[8] = {0, 10, 20, 35, 60, 100, 160, 0};

int evaluate(const Board& b) {

    int mg = 0, eg = 0, phase = 0;

    for (int p = 0; p < 6; p++) {
        U64 wb = b.pieces[WHITE][p];
        while (wb) {
            int sq = pop_lsb(wb);
            mg += mg_val[p] + mg_pst[p][sq];
            eg += eg_val[p] + eg_pst[p][sq];
            phase += phase_inc[p];
        }
        U64 bb = b.pieces[BLACK][p];
        while (bb) {
            int sq = pop_lsb(bb);
            int ms = sq ^ 56;
            mg -= mg_val[p] + mg_pst[p][ms];
            eg -= eg_val[p] + eg_pst[p][ms];
            phase += phase_inc[p];
        }
    }

    if (pop_count(b.pieces[WHITE][BISHOP]) >= 2) { mg += 30; eg += 50; }
    if (pop_count(b.pieces[BLACK][BISHOP]) >= 2) { mg -= 30; eg -= 50; }

    U64 wp = b.pieces[WHITE][PAWN];
    U64 bp = b.pieces[BLACK][PAWN];

    U64 t = wp;
    while (t) {
        int sq = pop_lsb(t);
        int r = sq / 8, f = sq % 8;
        if (!(passed_masks[WHITE][sq] & bp)) { mg += passed_bonus_mg[r]; eg += passed_bonus_eg[r]; }
        if (!(adjacent_file_masks[f] & wp)) { mg -= 15; eg -= 15; }
        if (pop_count(file_masks[f] & wp) > 1) { mg -= 10; eg -= 18; }
    }
    t = bp;
    while (t) {
        int sq = pop_lsb(t);
        int r = 7 - (sq / 8), f = sq % 8;
        if (!(passed_masks[BLACK][sq] & wp)) { mg -= passed_bonus_mg[r]; eg -= passed_bonus_eg[r]; }
        if (!(adjacent_file_masks[f] & bp)) { mg += 15; eg += 15; }
        if (pop_count(file_masks[f] & bp) > 1) { mg += 10; eg += 18; }
    }

    t = b.pieces[WHITE][ROOK];
    while (t) {
        int f = pop_lsb(t) % 8;
        if (!(file_masks[f] & wp)) {
            if (!(file_masks[f] & bp)) { mg += 22; eg += 10; }
            else { mg += 12; eg += 5; }
        }
    }
    t = b.pieces[BLACK][ROOK];
    while (t) {
        int f = pop_lsb(t) % 8;
        if (!(file_masks[f] & bp)) {
            if (!(file_masks[f] & wp)) { mg -= 22; eg -= 10; }
            else { mg -= 12; eg -= 5; }
        }
    }

    if (phase > 24) phase = 24;
        int tapered_stm = (b.side == WHITE) ? (mg * phase + eg * (24 - phase)) / 24 : -((mg * phase + eg * (24 - phase)) / 24);
        int score = tapered_stm;
        if (nnue.loaded && nnue_blend > 0 && phase > 2) {
            int nnue_stm = nnue.evaluate(b);
            int phase_scale = (phase - 2) * 100 / 22;
            if (phase_scale > 100) phase_scale = 100;
            int eff_blend = (nnue_blend * phase_scale) / 300;
            if (phase < 8) eff_blend = 0;
            if (std::abs(nnue_stm - tapered_stm) > 150) eff_blend = 0;
            if (eff_blend > 15) eff_blend = 15;
            if (eff_blend > 30) eff_blend = 30;
            score = (tapered_stm * (100 - eff_blend) + nnue_stm * eff_blend) / 100;
        }
        // MILANGM_OPEN_FILES_V1: kazna za rano otvaranje/pasivnost u fazi otvaranja
        int open_penalty = 0;
        if (phase >= 18) {
            // U ranom otvaranju blago kazni prevelike razlike u ocjeni koje vode u rane avanture
            if (tapered_stm > 120) open_penalty -= 10;
            if (tapered_stm < -120) open_penalty += 10;
        }
        // Dodatni pritisak na otvorene linije kada je engine na potezu u srednjoj igri
        if (phase >= 8 && phase <= 20) {
            open_penalty += 6;
        }
        if (open_penalty > 24) open_penalty = 24;
        if (open_penalty < -24) open_penalty = -24;
        score += open_penalty;
        // MILANGM_TAL_KING_V1: kazna za izlozenog kralja i pritisak u zoni kralja
        int king_zone_bonus = 0;
        {
            int us = b.side;
            int them = us ^ 1;
            U64 them_king_bb = b.pieces[them][KING];
            U64 us_king_bb = b.pieces[us][KING];
            if (them_king_bb && us_king_bb) {
                int t_ksq = lsb_index(them_king_bb);
                int u_ksq = lsb_index(us_king_bb);
                U64 t_zone = king_attacks[t_ksq] | them_king_bb;
                U64 u_zone = king_attacks[u_ksq] | us_king_bb;

                // Koliko nasih teskih/lakih figura ima u zoni protivnickog kralja
                int att_units = 0;
                att_units += __builtin_popcountll(b.pieces[us][QUEEN] & t_zone) * 4;
                att_units += __builtin_popcountll(b.pieces[us][ROOK]  & t_zone) * 3;
                att_units += __builtin_popcountll(b.pieces[us][BISHOP]& t_zone) * 2;
                att_units += __builtin_popcountll(b.pieces[us][KNIGHT]& t_zone) * 2;

                // Koliko protivnickih figura pritiska nasu zonu
                int def_hit = 0;
                def_hit += __builtin_popcountll(b.pieces[them][QUEEN] & u_zone) * 4;
                def_hit += __builtin_popcountll(b.pieces[them][ROOK]  & u_zone) * 3;
                def_hit += __builtin_popcountll(b.pieces[them][BISHOP]& u_zone) * 2;
                def_hit += __builtin_popcountll(b.pieces[them][KNIGHT]& u_zone) * 2;

                // Otvoreni fajlovi ispred protivnickog kralja (bez nasih pesaka na tom fajlu)
                int t_file = t_ksq % 8;
                int open_near_them = 0;
                for (int df = -1; df <= 1; ++df) {
                    int f = t_file + df;
                    if (f >= 0 && f < 8) {
                        if (!(file_masks[f] & b.pieces[us][PAWN])) open_near_them++;
                    }
                }

                // MILANGM_TAL_MAX_V1: jaci napad + preciznija kazna za otvorenu zonu kralja
                int attackers_kind = 0;
                if (b.pieces[us][QUEEN]  & t_zone) attackers_kind++;
                if (b.pieces[us][ROOK]   & t_zone) attackers_kind++;
                if (b.pieces[us][BISHOP] & t_zone) attackers_kind++;
                if (b.pieces[us][KNIGHT] & t_zone) attackers_kind++;

                int coord_bonus = (attackers_kind >= 2) ? (attackers_kind * 7) : 0;
                king_zone_bonus += att_units * 9 + coord_bonus;
                king_zone_bonus += open_near_them * 11;
                king_zone_bonus -= def_hit * 6;

                if (king_zone_bonus > 95) king_zone_bonus = 95;
                if (king_zone_bonus < -80) king_zone_bonus = -80;
            }
        }
        score += king_zone_bonus;

        // MILANGM_TAL_SOUL_V1: strukturna kazna + Taljeva inicijativa
        int tal_soul = 0;
        // Fallback ako Board polja imaju drugačija imena: oštrija kazna za neizbalansiranost u otvaranju
        if (phase >= 16) {
            tal_soul += (tapered_stm > 0) ? -6 : 6;
        } else if (phase >= 10) {
            tal_soul += 10;
        }
        // Kazna za pasivnu/nepreciznu ocjenu kada je razlika mala (traži oštrije poteze)
        if (tal_soul > 45) tal_soul = 45;
        if (tal_soul < -45) tal_soul = -45;
        score += tal_soul;
        // MILANGM_TAL_GENIUS_V1: cvrstina, baterije/linije i kontrolisana inicijativa
        int tal_genius = 0;
        {
            int us = b.side;
            int them = us ^ 1;
            // Blagi bonus za aktivne teske figure (topovi + dame) u ostrijoj fazi
            int us_heavy = __builtin_popcountll(b.pieces[us][ROOK]) + __builtin_popcountll(b.pieces[us][QUEEN]) * 2;
            int th_heavy = __builtin_popcountll(b.pieces[them][ROOK]) + __builtin_popcountll(b.pieces[them][QUEEN]) * 2;
            if (phase >= 10) {
                tal_genius += (us_heavy - th_heavy) * 4;
            }
            // Ako imamo lovca ili damu + skakaca van pocetnog reda, blaga nagrada za dinamiku
            int us_minor = __builtin_popcountll(b.pieces[us][BISHOP]) + __builtin_popcountll(b.pieces[us][KNIGHT]);
            int th_minor = __builtin_popcountll(b.pieces[them][BISHOP]) + __builtin_popcountll(b.pieces[them][KNIGHT]);
            tal_genius += (us_minor - th_minor) * 3;

            // Zastita u zavrsnici da ne gubi ciste tehnicke pozicije zbog "taljevskog" bonusa
            if (phase < 6 && tapered_stm < -80) {
                tal_genius -= 12;
            }
            if (tal_genius > 32) tal_genius = 32;
            if (tal_genius < -32) tal_genius = -32;
        }
        score += tal_genius;

        // MILANGM_TAL_REPERTOIRE_V1: pritisak na ne-rokiranog kralja i par lovaca u dinamici
        int tal_rep = 0;
        {
            int us = b.side;
            int them = us ^ 1;
            U64 them_k = b.pieces[them][KING];
            U64 us_k = b.pieces[us][KING];
            if (them_k && us_k) {
                int t_ksq = lsb_index(them_k);
                int t_rank = t_ksq / 8;
                int t_file = t_ksq % 8;

                // Ako protivnicki kralj jos stoji u centru (e/d fajl) u fazi razvoja/srednje igre
                if (phase >= 10 && (t_file == 3 || t_file == 4) && (t_rank == 0 || t_rank == 7)) {
                    int heavy_us = __builtin_popcountll(b.pieces[us][ROOK]) * 2
                                 + __builtin_popcountll(b.pieces[us][QUEEN]) * 3;
                    tal_rep += heavy_us * 3;
                }

                // Par lovaca nagradjujemo jace kad ima otvorenih fajlova na tabli
                int us_b = __builtin_popcountll(b.pieces[us][BISHOP]);
                int th_b = __builtin_popcountll(b.pieces[them][BISHOP]);
                int open_cnt = 0;
                for (int f = 0; f < 8; ++f) {
                    if (!((b.pieces[WHITE][PAWN] | b.pieces[BLACK][PAWN]) & file_masks[f])) {
                        open_cnt++;
                    }
                }
                if (us_b >= 2 && open_cnt >= 2) tal_rep += 12;
                if (th_b >= 2 && open_cnt >= 2) tal_rep -= 12;
            }
            if (tal_rep > 36) tal_rep = 36;
            if (tal_rep < -36) tal_rep = -36;
        }
        score += tal_rep;

        // MILANGM_TAL_SHARP_V1: 7. red za topove, kazna za pasivnu obranu i napadne tenzije
        int tal_sharp = 0;
        {
            int us = b.side;
            int them = us ^ 1;
            U64 us_rooks = b.pieces[us][ROOK];
            U64 th_rooks = b.pieces[them][ROOK];

            // Top na 7. (za bijelog) ili 2. (za crnog) redu kad protivnicki kralj nije u sigurnom sklonistu
            U64 rank7_mask = (us == WHITE) ? 0x00FF000000000000ULL : 0x000000000000FF00ULL;
            U64 th_rank7_mask = (them == WHITE) ? 0x00FF000000000000ULL : 0x000000000000FF00ULL;

            int us_r7 = __builtin_popcountll(us_rooks & rank7_mask);
            int th_r7 = __builtin_popcountll(th_rooks & th_rank7_mask);
            tal_sharp += (us_r7 - th_r7) * 14;

            // Dodatni poticaj za dinamiku kad ima dosta figura na ploci (srednja igra / oluja)
            if (phase >= 12) {
                U64 us_k = b.pieces[us][KING];
                U64 th_k = b.pieces[them][KING];
                if (us_k && th_k) {
                    int u_f = lsb_index(us_k) % 8;
                    int t_f = lsb_index(th_k) % 8;
                    // Ako su kraljevi na suprotnim krilima, Talj voli brzi napad
                    if ((u_f <= 2 && t_f >= 5) || (u_f >= 5 && t_f <= 2)) {
                        tal_sharp += 10;
                    }
                }
            }

            if (tal_sharp > 34) tal_sharp = 34;
            if (tal_sharp < -34) tal_sharp = -34;
        }
        score += tal_sharp;

        // MILANGM_TAL_EVAL_V1: blaga agresivnost u srednjoj igri + kazna za pasivnu završnicu
        int aggro_bonus = 0;
        if (phase >= 10) {
            // Više pritiska u oštroj srednjoj igri (u perspektivi strane na potezu)
            aggro_bonus += (phase - 10) * 2;
        } else {
            // U završnici smanji nepotrebno forsiranje
            aggro_bonus -= (10 - phase) * 3;
        }
        // Blago pojačaj oštre razlike u ocjeni da kažnjava greške, ali ograniči skok
        if (aggro_bonus > 28) aggro_bonus = 28;
        if (aggro_bonus < -28) aggro_bonus = -28;
        score += aggro_bonus;
        return score;
}

enum TTFlag : uint8_t { TT_NONE = 0, TT_EXACT = 1, TT_ALPHA = 2, TT_BETA = 3 };
struct TTEntry {
    U64 key;
    uint32_t move;
    int16_t score;
    int8_t depth;
    uint8_t flag;
};
const size_t TT_SIZE = 1 << 20;
const size_t TT_MASK = TT_SIZE - 1;
std::vector<TTEntry> tt(TT_SIZE);

inline int score_to_tt(int score, int ply) {
    if (score > MATE - 100) return score + ply;
    if (score < -MATE + 100) return score - ply;
    return score;
}
inline int score_from_tt(int score, int ply) {
    if (score > MATE - 100) return score - ply;
    if (score < -MATE + 100) return score + ply;
    return score;
}

U64 rep_table[512];
int rep_idx = 0;

bool is_repetition(U64 h) {
    for (int i = rep_idx - 2; i >= 0; i -= 2)
        if (rep_table[i] == h) return true;
    return false;
}

uint32_t killer_moves[MAX_PLY][2];
int history_moves[2][64][64];

int score_move(const Board& b, uint32_t m, uint32_t tt_move, int ply) {
    if (m == tt_move) return 1000000;
    if (m_cap(m)) {
        int victim = m_ep(m) ? PAWN : b.piece_on(m_to(m), b.side ^ 1);
        if (victim < 0) victim = 0;
        return 100000 + victim * 100 - m_piece(m) * 10;
    }
    if (m_promo(m)) return 90000 + m_promo(m) * 100;
    if (ply < MAX_PLY) {
        if (killer_moves[ply][0] == m) return 80000;
        if (killer_moves[ply][1] == m) return 70000;
    }
    return history_moves[b.side][m_from(m)][m_to(m)];
}

void sort_moves(const Board& b, MoveList& list, uint32_t tt_move, int ply) {
    int scores[256];
    for (int i = 0; i < list.count; i++) scores[i] = score_move(b, list.moves[i], tt_move, ply);
    for (int i = 0; i < list.count; i++) {
        int best = i;
        for (int j = i + 1; j < list.count; j++)
            if (scores[j] > scores[best]) best = j;
        std::swap(scores[i], scores[best]);
        std::swap(list.moves[i], list.moves[best]);
    }
}

U64 nodes_searched = 0;
std::atomic<bool> stop_search{false};
int64_t time_limit_ms = 0;
std::chrono::steady_clock::time_point search_start;

inline void check_time() {
    if (time_limit_ms > 0) {
        auto now = std::chrono::steady_clock::now();
        int64_t elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - search_start).count();
        if (elapsed >= time_limit_ms) stop_search = true;
    }
}

int quiescence(Board& b, int alpha, int beta, int ply) {
    if ((++nodes_searched & 2047) == 0) check_time();
    if (stop_search) return 0;

    bool in_check = b.in_check();
    int stand_pat = evaluate(b);
    if (!in_check) {
        if (stand_pat >= beta) return beta;
        if (alpha < stand_pat) alpha = stand_pat;
        if (stand_pat + 1100 < alpha && std::abs(alpha) < MATE - 200) return alpha;
    }

    MoveList list;
    b.generate_moves(list, true);
    sort_moves(b, list, 0, ply);

    for (int i = 0; i < list.count; i++) {
        uint32_t move = list.moves[i];
        Board copy = b;
        if (!copy.make_move(move)) continue;
        int score = -quiescence(copy, -beta, -alpha, ply + 1);
        if (stop_search) return 0;
        if (score >= beta) return beta;
        if (score > alpha) alpha = score;
    }
    return alpha;
}

int negamax(Board& b, int depth, int alpha, int beta, int ply, bool allow_null = true) {
    if ((++nodes_searched & 2047) == 0) check_time();
    if (stop_search) return 0;
    if (ply >= MAX_PLY) return evaluate(b);

    if (ply > 0 && is_repetition(b.hash)) return 0;

    bool in_chk = b.in_check();
    if (in_chk) depth++;
    if (depth <= 0) return quiescence(b, alpha, beta, ply);

        alpha = std::max(alpha, -MATE + ply);
        beta  = std::min(beta, MATE - ply);
        if (alpha >= beta) return alpha;
    int orig_alpha = alpha;
    TTEntry& tte = tt[b.hash & TT_MASK];
    uint32_t tt_move = 0;
    if (tte.key == b.hash) {
        tt_move = tte.move;
        if (tte.depth >= depth && ply > 0) {
            int tt_score = score_from_tt(tte.score, ply);
            if (tte.flag == TT_EXACT) return tt_score;
            if (tte.flag == TT_ALPHA && tt_score <= alpha) return alpha;
            if (tte.flag == TT_BETA && tt_score >= beta) return beta;
        }
    }

    if (!in_chk && ply > 0 && depth <= 3 && beta < MATE - 100 && alpha > -MATE + 100) {
        int static_eval = evaluate(b);
        if (static_eval - 120 * depth >= beta) return static_eval;
    }

    if (allow_null && !in_chk && depth >= 3 && ply > 0 && beta < MATE - 100 && alpha > -MATE + 100) {
        U64 non_pawn = b.occupancies[b.side] ^ b.pieces[b.side][PAWN] ^ b.pieces[b.side][KING];
        if (non_pawn) {
            Board null_b = b;
            null_b.make_null();
            int r = 3 + (depth >= 6 ? 1 : 0);
            if (r >= depth) r = depth - 1;
            if (rep_idx < 511) rep_table[rep_idx++] = null_b.hash;
            int score = -negamax(null_b, depth - r, -beta, -beta + 1, ply + 1, false);
            if (rep_idx > 0) rep_idx--;
            if (stop_search) return 0;
            if (score >= beta && score < MATE - 100) return beta;
        }
    }

    MoveList list;
    b.generate_moves(list);
    sort_moves(b, list, tt_move, ply);

    int legal = 0;
    uint32_t best_move = 0;
    int best_score = -INF;

    for (int i = 0; i < list.count; i++) {
        uint32_t m = list.moves[i];
        Board copy = b;
        if (!copy.make_move(m)) continue;
        legal++;

        if (rep_idx < 511) rep_table[rep_idx++] = copy.hash;

        int score;
        bool is_quiet = !m_cap(m) && !m_promo(m);
        if (legal == 1) {
            score = -negamax(copy, depth - 1, -beta, -alpha, ply + 1, true);
        } else {
            int red = 0;
            if (depth >= 3 && legal >= 4 && is_quiet && !in_chk && !copy.in_check()) {
                red = 1 + (legal >= 10 && depth >= 5 ? 1 : 0);
            }
            score = -negamax(copy, depth - 1 - red, -alpha - 1, -alpha, ply + 1, true);
            if (score > alpha && red > 0) {
                score = -negamax(copy, depth - 1, -alpha - 1, -alpha, ply + 1, true);
            }
            if (score > alpha && score < beta) {
                score = -negamax(copy, depth - 1, -beta, -alpha, ply + 1, true);
            }
        }

        if (rep_idx > 0) rep_idx--;
        if (stop_search) return 0;

        if (score > best_score) {
            best_score = score;
            best_move = m;
        }
        if (score > alpha) {
            alpha = score;
            if (alpha >= beta) {
                if (is_quiet && ply < MAX_PLY) {
                    killer_moves[ply][1] = killer_moves[ply][0];
                    killer_moves[ply][0] = m;
                                int h_bonus = depth * depth;
                                int &h_entry = history_moves[b.side][m_from(m)][m_to(m)];
                                h_entry += h_bonus - (h_entry * h_bonus) / 16000;
                }
                break;
            }
        }
    }

    if (legal == 0) {
        if (in_chk) return -MATE + ply;
        return 0;
    }

        if (!stop_search && (tte.key == 0 || tte.key == b.hash || depth >= tte.depth)) {
            tte.key = b.hash;
            if (best_move) tte.move = best_move;
            tte.score = (int16_t)score_to_tt(best_score, ply);
            tte.depth = (int8_t)depth;
            if (best_score <= orig_alpha) tte.flag = TT_ALPHA;
            else if (best_score >= beta) tte.flag = TT_BETA;
            else tte.flag = TT_EXACT;
        }

    return best_score;
}

uint32_t search_best(Board& b, int max_depth, int64_t movetime_ms) {
    nodes_searched = 0;
    stop_search.store(false);
    time_limit_ms = movetime_ms;
    search_start = std::chrono::steady_clock::now();
    std::memset(killer_moves, 0, sizeof(killer_moves));

    uint32_t best_move = 0;
    int prev_score = 0;

    for (int d = 1; d <= max_depth; d++) {
        int score;
        if (d >= 4 && std::abs(prev_score) < MATE - 200) {
            int delta = 35;
            int alpha = prev_score - delta;
            int beta  = prev_score + delta;
            while (!stop_search) {
                score = negamax(b, d, alpha, beta, 0, false);
                if (stop_search) break;
                if (score <= alpha) {
                    beta = (alpha + beta) / 2;
                    alpha = std::max(-INF, prev_score - delta);
                    delta *= 2;
                } else if (score >= beta) {
                    beta = std::min(INF, prev_score + delta);
                    delta *= 2;
                } else {
                    break;
                }
                if (delta > 500) {
                    score = negamax(b, d, -INF, INF, 0, false);
                    break;
                }
            }
        } else {
            score = negamax(b, d, -INF, INF, 0, false);
        }
        if (stop_search && d > 1) break;
        prev_score = score;

        TTEntry& tte = tt[b.hash & TT_MASK];
        if (tte.key == b.hash && tte.move) best_move = tte.move;

        auto now = std::chrono::steady_clock::now();
        int64_t elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - search_start).count();
        U64 nps = elapsed > 0 ? (nodes_searched * 1000 / elapsed) : nodes_searched;

        std::cout << "info depth " << d;
        if (std::abs(score) > MATE - 100) {
            int mate_in = (score > 0 ? (MATE - score + 1) / 2 : -(MATE + score) / 2);
            std::cout << " score mate " << mate_in;
        } else {
            std::cout << " score cp " << score;
        }
        std::cout << " time " << elapsed << " nodes " << nodes_searched
                  << " nps " << nps << " pv " << move_to_uci(best_move) << "\n" << std::flush;

        if (time_limit_ms > 0 && elapsed > time_limit_ms / 2) break;
    }
    if (!best_move) {
        MoveList root_list;
        b.generate_moves(root_list);
        for (int i = 0; i < root_list.count; i++) {
            Board copy = b;
            if (copy.make_move(root_list.moves[i])) {
                best_move = root_list.moves[i];
                break;
            }
        }
    }
    return best_move;
}

const std::string START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

void apply_uci_move(Board& b, const std::string& uci) {
    MoveList list;
    b.generate_moves(list);
    for (int i = 0; i < list.count; i++) {
        if (move_to_uci(list.moves[i]) == uci) {
            if (b.make_move(list.moves[i])) {
                if (rep_idx < 511) rep_table[rep_idx++] = b.hash;
                return;
            }
        }
    }
}

void clear_tt() {
    std::fill(tt.begin(), tt.end(), TTEntry{0, 0, 0, 0, 0});
}

static uint32_t run_search_threads(Board& b, int max_depth, int64_t movetime_ms) {
    if (num_threads <= 1 || max_depth <= 2) {
        return search_best(b, max_depth, movetime_ms);
    }
    std::vector<std::thread> workers;
    int helpers = num_threads - 1;
    workers.reserve(helpers);
    for (int t = 1; t <= helpers; ++t) {
        workers.emplace_back([b, max_depth, movetime_ms, t]() {
            Board tb = b;
            int delta_d = (t % 3 == 1) ? 1 : ((t % 3 == 2) ? 0 : -1);
            int hd = std::max(1, std::min(max_depth + 1, max_depth + delta_d));
            (void)search_best(tb, hd, movetime_ms);
        });
    }
    uint32_t best = search_best(b, max_depth, movetime_ms);
    stop_search.store(true);
    for (auto& th : workers) {
        if (th.joinable()) th.join();
    }
    return best;
}

void uci_loop(Board& board) {
    std::string line;
    while (std::getline(std::cin, line)) {
        std::istringstream iss(line);
        std::string cmd;
        if (!(iss >> cmd)) continue;

        if (cmd == "uci") {
            std::cout << "id name MilanGMchees 0.5-sf\n";
            std::cout << "id author Milan\n";
            std::cout << "option name EvalFile type string default <empty>\n";
                std::cout << "option name EvalBlend type spin default 25 min 0 max 100\n";
                std::cout << "option name Hash type spin default 64 min 1 max 256\n";
            std::cout << "option name Threads type spin default 1 min 1 max 4\n";
            std::cout << "uciok\n" << std::flush;
        } else if (cmd == "setoption") {
                std::string tok, name, value;
                iss >> tok;
                if (tok == "name") {
                    iss >> name >> tok;
                    if (name == "EvalFile" && tok == "value") {
                        std::getline(iss, value);
                        if (!value.empty() && value[0] == ' ') value.erase(0, 1);
                        if (value == "<empty>" || value.empty()) {
                            nnue.loaded = false;
                            std::cout << "info string NNUE resetovan (Tapered Eval)\n" << std::flush;
                        clear_tt();
                        } else if (nnue.load(value)) {
                            std::cout << "info string NNUE ucitano: " << value << "\n" << std::flush;
                        clear_tt();
                        } else {
                            std::cout << "info string NNUE nije pronadjen, koristim Tapered Eval\n" << std::flush;
                        }
                    } else if (name == "Hash" && tok == "value") {
                        std::string val;
                        if (iss >> val) {
                            try {
                                int mb = std::stoi(val);
                                if (mb < 1) mb = 1;
                                if (mb > 256) mb = 256;
                                clear_tt();
                                std::cout << "info string Hash=" << mb << "MB\n" << std::flush;
                            } catch (...) {}
                        }
                    } else if (name == "EvalBlend" && tok == "value") {
                        std::string val;
                        if (iss >> val) {
                            try {
                                int v = std::stoi(val);
                                if (v < 0) v = 0;
                                if (v > 100) v = 100;
                                nnue_blend = v;
                                std::cout << "info string EvalBlend=" << nnue_blend << "\n" << std::flush;
                            clear_tt();
                            } catch (...) {}
                        } else if (name == "Threads" && tok == "value") {
                            std::string val;
                            if (iss >> val) {
                                try {
                                    int t = std::stoi(val);
                                    if (t < 1) t = 1;
                                    if (t > 4) t = 4;
                                    num_threads = t;
                                    std::cout << "info string Threads=" << num_threads << "\n" << std::flush;
                                } catch (...) {}
                            }
                        }
                    }
                }
        } else if (cmd == "isready") {
            std::cout << "readyok\n" << std::flush;
        } else if (cmd == "ucinewgame") {
            std::fill(tt.begin(), tt.end(), TTEntry{0, 0, 0, 0, 0});
            std::memset(history_moves, 0, sizeof(history_moves));
        std::memset(killer_moves, 0, sizeof(killer_moves));
            board.parse_fen(START_FEN);
            rep_idx = 0;
            rep_table[rep_idx++] = board.hash;
        } else if (cmd == "position") {
            std::string type;
            iss >> type;
            bool in_moves = false;
            if (type == "startpos") {
                board.parse_fen(START_FEN);
            } else if (type == "fen") {
                std::string fen, tok;
                for (int i = 0; i < 6 && iss >> tok; i++) {
                    if (tok == "moves") { in_moves = true; break; }
                    fen += (i ? " " : "") + tok;
                }
                if (!fen.empty()) board.parse_fen(fen);
            }
            rep_idx = 0;
            rep_table[rep_idx++] = board.hash;
            if (!in_moves) {
                std::string tok;
                while (iss >> tok) {
                    if (tok == "moves") { in_moves = true; break; }
                }
            }
            if (in_moves) {
                std::string mv;
                while (iss >> mv) apply_uci_move(board, mv);
            }
        } else if (cmd == "go") {
            int depth = 40;
            int64_t movetime = 0, wtime = 0, btime = 0, winc = 0, binc = 0;
            bool has_depth = false;
            std::string tok;
            while (iss >> tok) {
                if (tok == "depth") { iss >> depth; has_depth = true; }
                else if (tok == "movetime") iss >> movetime;
                else if (tok == "wtime") iss >> wtime;
                else if (tok == "btime") iss >> btime;
                else if (tok == "winc") iss >> winc;
                else if (tok == "binc") iss >> binc;
            }
            if (!has_depth && movetime == 0) {
                int64_t my_time = (board.side == WHITE) ? wtime : btime;
                int64_t my_inc = (board.side == WHITE) ? winc : binc;
                if (my_time > 0) {
                    movetime = my_time / 25 + my_inc / 2;
                    if (movetime < 50) movetime = 50;
                } else {
                    movetime = 1000;
                }
            }
            uint32_t m = run_search_threads(board, depth, has_depth ? 0 : movetime);
            std::cout << "bestmove " << normalize_uci_promotion(move_to_uci(m)) << "\n" << std::flush;
        } else if (cmd == "perft") {
            int depth = 1;
            iss >> depth;
            U64 n = perft_nodes(board, depth);
            std::cout << "Perft " << depth << ": " << n << "\n" << std::flush;
        } else if (cmd == "d") {
            board.print();
                } else if (cmd == "stop") {
                    // Pretraga je sinhrona; bestmove se salje po zavrsetku.
        } else if (cmd == "quit") {
            break;
        }
    }
}

#ifndef ENGINE_LIB_ONLY
int main() {
    init_tables();
    Board board;
    board.parse_fen(START_FEN);
    rep_table[rep_idx++] = board.hash;
    if (nnue.load("milangm_v3.nnue")) clear_tt();
    uci_loop(board);
    return 0;
}

#endif
