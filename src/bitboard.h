#pragma once

#include "types.h"

// ============================================================
// Bitboard utilities and pre-computed attack tables
// ============================================================

// File and rank masks
constexpr Bitboard FileA_BB = 0x0101010101010101ULL;
constexpr Bitboard FileB_BB = 0x0202020202020202ULL;
constexpr Bitboard FileG_BB = 0x4040404040404040ULL;
constexpr Bitboard FileH_BB = 0x8080808080808080ULL;
constexpr Bitboard Rank1_BB = 0x00000000000000FFULL;
constexpr Bitboard Rank2_BB = 0x000000000000FF00ULL;
constexpr Bitboard Rank3_BB = 0x0000000000FF0000ULL;
constexpr Bitboard Rank4_BB = 0x00000000FF000000ULL;
constexpr Bitboard Rank5_BB = 0x000000FF00000000ULL;
constexpr Bitboard Rank6_BB = 0x0000FF0000000000ULL;
constexpr Bitboard Rank7_BB = 0x00FF000000000000ULL;
constexpr Bitboard Rank8_BB = 0xFF00000000000000ULL;

constexpr Bitboard FileBB[8] = {
    FileA_BB, FileB_BB, FileA_BB << 2, FileA_BB << 3,
    FileA_BB << 4, FileA_BB << 5, FileG_BB, FileH_BB
};
constexpr Bitboard RankBB[8] = {
    Rank1_BB, Rank2_BB, Rank3_BB, Rank4_BB,
    Rank5_BB, Rank6_BB, Rank7_BB, Rank8_BB
};

// Bit manipulation
constexpr Bitboard square_bb(Square s) { return 1ULL << s; }

#ifdef _MSC_VER
#include <intrin.h>
inline int lsb(Bitboard b) {
    unsigned long idx;
    _BitScanForward64(&idx, b);
    return (int)idx;
}
inline int popcount(Bitboard b) { return (int)__popcnt64(b); }
#else
inline int lsb(Bitboard b) { return __builtin_ctzll(b); }
inline int popcount(Bitboard b) { return __builtin_popcountll(b); }
#endif

inline Square pop_lsb(Bitboard& b) {
    Square s = Square(lsb(b));
    b &= b - 1;
    return s;
}

inline bool more_than_one(Bitboard b) { return b & (b - 1); }

// Pre-computed attack tables
extern Bitboard KnightAttacks[64];
extern Bitboard KingAttacks[64];
extern Bitboard PawnAttacks[2][64];
extern Bitboard BetweenBB[64][64];
extern Bitboard LineBB[64][64];

// Magic bitboard structures
struct MagicEntry {
    Bitboard  mask;
    Bitboard  magic;
    Bitboard* attacks;
    int       shift;
};

extern MagicEntry BishopMagics[64];
extern MagicEntry RookMagics[64];

inline Bitboard bishop_attacks(Square sq, Bitboard occ) {
    const MagicEntry& m = BishopMagics[sq];
    return m.attacks[((occ & m.mask) * m.magic) >> m.shift];
}

inline Bitboard rook_attacks(Square sq, Bitboard occ) {
    const MagicEntry& m = RookMagics[sq];
    return m.attacks[((occ & m.mask) * m.magic) >> m.shift];
}

inline Bitboard queen_attacks(Square sq, Bitboard occ) {
    return bishop_attacks(sq, occ) | rook_attacks(sq, occ);
}

// Shift helpers for pawns
template<int D>
constexpr Bitboard shift(Bitboard b) {
    if constexpr (D == NORTH)      return b << 8;
    if constexpr (D == SOUTH)      return b >> 8;
    if constexpr (D == NORTH_EAST) return (b & ~FileH_BB) << 9;
    if constexpr (D == NORTH_WEST) return (b & ~FileA_BB) << 7;
    if constexpr (D == SOUTH_EAST) return (b & ~FileH_BB) >> 7;
    if constexpr (D == SOUTH_WEST) return (b & ~FileA_BB) >> 9;
    if constexpr (D == EAST)       return (b & ~FileH_BB) << 1;
    if constexpr (D == WEST)       return (b & ~FileA_BB) >> 1;
    return 0;
}

// Initialize all tables (call once at startup)
void bitboard_init();
