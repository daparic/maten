#include "bitboard.h"
#include <cstring>
#include <cstdlib>
#include <random>

// ============================================================
// Pre-computed attack tables and magic bitboard initialization
// ============================================================

Bitboard KnightAttacks[64];
Bitboard KingAttacks[64];
Bitboard PawnAttacks[2][64];
Bitboard BetweenBB[64][64];
Bitboard LineBB[64][64];

MagicEntry BishopMagics[64];
MagicEntry RookMagics[64];

// Large attack table storage — shared between all squares
// Bishop needs ~5248 entries, rook needs ~102400 entries
static Bitboard BishopTable[0x1480];
static Bitboard RookTable[0x19000];

// ============================================================
// Slow (naive) ray-based attack generation — used during init only
// ============================================================

static Bitboard bishop_attack_slow(Square sq, Bitboard occ) {
    Bitboard attacks = 0;
    int f = square_file(sq), r = square_rank(sq);
    int dirs[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
    for (auto& d : dirs) {
        int cf = f + d[0], cr = r + d[1];
        while (cf >= 0 && cf < 8 && cr >= 0 && cr < 8) {
            Bitboard b = 1ULL << (cr * 8 + cf);
            attacks |= b;
            if (occ & b) break;
            cf += d[0];
            cr += d[1];
        }
    }
    return attacks;
}

static Bitboard rook_attack_slow(Square sq, Bitboard occ) {
    Bitboard attacks = 0;
    int f = square_file(sq), r = square_rank(sq);
    int dirs[4][2] = {{0,1},{0,-1},{1,0},{-1,0}};
    for (auto& d : dirs) {
        int cf = f + d[0], cr = r + d[1];
        while (cf >= 0 && cf < 8 && cr >= 0 && cr < 8) {
            Bitboard b = 1ULL << (cr * 8 + cf);
            attacks |= b;
            if (occ & b) break;
            cf += d[0];
            cr += d[1];
        }
    }
    return attacks;
}

// ============================================================
// Mask generation (relevant blocker bits for each square)
// ============================================================

static Bitboard bishop_mask(Square sq) {
    Bitboard attacks = 0;
    int f = square_file(sq), r = square_rank(sq);
    int dirs[4][2] = {{1,1},{1,-1},{-1,1},{-1,-1}};
    for (auto& d : dirs) {
        int cf = f + d[0], cr = r + d[1];
        while (cf > 0 && cf < 7 && cr > 0 && cr < 7) {
            attacks |= 1ULL << (cr * 8 + cf);
            cf += d[0];
            cr += d[1];
        }
    }
    return attacks;
}

static Bitboard rook_mask(Square sq) {
    Bitboard mask = 0;
    int f = square_file(sq), r = square_rank(sq);
    for (int i = r + 1; i < 7; i++) mask |= 1ULL << (i * 8 + f);
    for (int i = r - 1; i > 0; i--) mask |= 1ULL << (i * 8 + f);
    for (int i = f + 1; i < 7; i++) mask |= 1ULL << (r * 8 + i);
    for (int i = f - 1; i > 0; i--) mask |= 1ULL << (r * 8 + i);
    return mask;
}

// ============================================================
// Magic number finder
// ============================================================

// Enumerate all subsets of a bitboard using Carry-Rippler
static void enumerate_subsets(Bitboard mask, Bitboard* subsets, int& count) {
    count = 0;
    Bitboard subset = 0;
    do {
        subsets[count++] = subset;
        subset = (subset - mask) & mask;
    } while (subset);
}

// PRNG for magic finding
static uint64_t magic_rand_state = 0x12345678DEADBEEFULL;

static uint64_t magic_rand64() {
    // xorshift64
    magic_rand_state ^= magic_rand_state << 13;
    magic_rand_state ^= magic_rand_state >> 7;
    magic_rand_state ^= magic_rand_state << 17;
    return magic_rand_state;
}

static uint64_t sparse_rand64() {
    return magic_rand64() & magic_rand64() & magic_rand64();
}

static void init_magics_for_piece(MagicEntry magics[], Bitboard table[], bool is_bishop) {
    Bitboard* current = table;

    for (int sq = 0; sq < 64; sq++) {
        MagicEntry& m = magics[sq];
        m.mask = is_bishop ? bishop_mask(Square(sq)) : rook_mask(Square(sq));
        int bits = popcount(m.mask);
        int table_size = 1 << bits;
        m.shift = 64 - bits;
        m.attacks = current;

        // Generate all occupancy subsets and their corresponding attacks
        Bitboard occupancies[4096];
        Bitboard attacks[4096];
        int num_subsets;
        enumerate_subsets(m.mask, occupancies, num_subsets);

        for (int i = 0; i < num_subsets; i++) {
            attacks[i] = is_bishop ? bishop_attack_slow(Square(sq), occupancies[i])
                                   : rook_attack_slow(Square(sq), occupancies[i]);
        }

        // Find a magic number
        Bitboard used[4096];
        while (true) {
            Bitboard magic = sparse_rand64();

            // Quick rejection: the magic should map the mask to enough high bits
            if (popcount((m.mask * magic) & 0xFF00000000000000ULL) < 6)
                continue;

            std::memset(used, 0, table_size * sizeof(Bitboard));
            bool fail = false;

            for (int i = 0; i < num_subsets; i++) {
                int idx = (int)((occupancies[i] * magic) >> m.shift);
                if (used[idx] == 0) {
                    used[idx] = attacks[i];
                } else if (used[idx] != attacks[i]) {
                    fail = true;
                    break;
                }
            }

            if (!fail) {
                m.magic = magic;
                // Fill the actual attack table
                for (int i = 0; i < num_subsets; i++) {
                    int idx = (int)((occupancies[i] * magic) >> m.shift);
                    current[idx] = attacks[i];
                }
                break;
            }
        }

        current += table_size;
    }
}

// ============================================================
// Non-magic attack table initialization
// ============================================================

static void init_knight_attacks() {
    for (int sq = 0; sq < 64; sq++) {
        Bitboard b = 0;
        int f = sq & 7, r = sq >> 3;
        int offsets[][2] = {{-2,-1},{-2,1},{-1,-2},{-1,2},{1,-2},{1,2},{2,-1},{2,1}};
        for (auto& o : offsets) {
            int nf = f + o[0], nr = r + o[1];
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8)
                b |= 1ULL << (nr * 8 + nf);
        }
        KnightAttacks[sq] = b;
    }
}

static void init_king_attacks() {
    for (int sq = 0; sq < 64; sq++) {
        Bitboard b = 0;
        int f = sq & 7, r = sq >> 3;
        int offsets[][2] = {{-1,-1},{-1,0},{-1,1},{0,-1},{0,1},{1,-1},{1,0},{1,1}};
        for (auto& o : offsets) {
            int nf = f + o[0], nr = r + o[1];
            if (nf >= 0 && nf < 8 && nr >= 0 && nr < 8)
                b |= 1ULL << (nr * 8 + nf);
        }
        KingAttacks[sq] = b;
    }
}

static void init_pawn_attacks() {
    for (int sq = 0; sq < 64; sq++) {
        int f = sq & 7, r = sq >> 3;
        Bitboard w = 0, bl = 0;
        if (r < 7) {
            if (f > 0) w |= 1ULL << (sq + 7);
            if (f < 7) w |= 1ULL << (sq + 9);
        }
        if (r > 0) {
            if (f > 0) bl |= 1ULL << (sq - 9);
            if (f < 7) bl |= 1ULL << (sq - 7);
        }
        PawnAttacks[WHITE][sq] = w;
        PawnAttacks[BLACK][sq] = bl;
    }
}

static void init_between_line() {
    std::memset(BetweenBB, 0, sizeof(BetweenBB));
    std::memset(LineBB, 0, sizeof(LineBB));

    for (int s1 = 0; s1 < 64; s1++) {
        for (int s2 = 0; s2 < 64; s2++) {
            if (s1 == s2) continue;

            Bitboard sqs = square_bb(Square(s1)) | square_bb(Square(s2));

            if (bishop_attack_slow(Square(s1), 0) & square_bb(Square(s2))) {
                LineBB[s1][s2] = (bishop_attack_slow(Square(s1), 0) & bishop_attack_slow(Square(s2), 0)) | sqs;
                BetweenBB[s1][s2] = bishop_attack_slow(Square(s1), square_bb(Square(s2)))
                                  & bishop_attack_slow(Square(s2), square_bb(Square(s1)));
            }
            if (rook_attack_slow(Square(s1), 0) & square_bb(Square(s2))) {
                LineBB[s1][s2] = (rook_attack_slow(Square(s1), 0) & rook_attack_slow(Square(s2), 0)) | sqs;
                BetweenBB[s1][s2] = rook_attack_slow(Square(s1), square_bb(Square(s2)))
                                  & rook_attack_slow(Square(s2), square_bb(Square(s1)));
            }
        }
    }
}

void bitboard_init() {
    init_knight_attacks();
    init_king_attacks();
    init_pawn_attacks();
    init_magics_for_piece(BishopMagics, BishopTable, true);
    init_magics_for_piece(RookMagics, RookTable, false);
    init_between_line();
}
