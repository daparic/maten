#pragma once

#include <cstdint>
#include <string>

// ============================================================
// Fundamental types for the chess mate-in-N solver
// ============================================================

using Bitboard = uint64_t;

enum Color : uint8_t { WHITE = 0, BLACK = 1, COLOR_NB = 2 };

constexpr Color operator~(Color c) { return Color(c ^ 1); }

enum PieceType : uint8_t {
    PAWN = 0, KNIGHT = 1, BISHOP = 2, ROOK = 3, QUEEN = 4, KING = 5,
    PIECE_TYPE_NB = 6, NO_PIECE_TYPE = 7
};

enum Piece : uint8_t {
    W_PAWN = 0, W_KNIGHT = 1, W_BISHOP = 2, W_ROOK = 3, W_QUEEN = 4, W_KING = 5,
    B_PAWN = 8, B_KNIGHT = 9, B_BISHOP = 10, B_ROOK = 11, B_QUEEN = 12, B_KING = 13,
    NO_PIECE = 15
};

constexpr Piece make_piece(Color c, PieceType pt) {
    return Piece((c << 3) | pt);
}

constexpr Color piece_color(Piece p) {
    return Color(p >> 3);
}

constexpr PieceType piece_type(Piece p) {
    return PieceType(p & 7);
}

// Square: a1=0, b1=1, ..., h1=7, a2=8, ..., h8=63
enum Square : uint8_t {
    A1, B1, C1, D1, E1, F1, G1, H1,
    A2, B2, C2, D2, E2, F2, G2, H2,
    A3, B3, C3, D3, E3, F3, G3, H3,
    A4, B4, C4, D4, E4, F4, G4, H4,
    A5, B5, C5, D5, E5, F5, G5, H5,
    A6, B6, C6, D6, E6, F6, G6, H6,
    A7, B7, C7, D7, E7, F7, G7, H7,
    A8, B8, C8, D8, E8, F8, G8, H8,
    NO_SQUARE = 64, SQUARE_NB = 64
};

constexpr int square_file(Square s) { return s & 7; }
constexpr int square_rank(Square s) { return s >> 3; }
constexpr Square make_square(int file, int rank) { return Square(rank * 8 + file); }

constexpr Square operator+(Square s, int d) { return Square(int(s) + d); }
constexpr Square operator-(Square s, int d) { return Square(int(s) - d); }

// Directions
constexpr int NORTH = 8;
constexpr int SOUTH = -8;
constexpr int EAST  = 1;
constexpr int WEST  = -1;
constexpr int NORTH_EAST = 9;
constexpr int NORTH_WEST = 7;
constexpr int SOUTH_EAST = -7;
constexpr int SOUTH_WEST = -9;

// Move encoding: 16 bits
// bits 0-5:   from square
// bits 6-11:  to square
// bits 12-13: promotion piece type (0=knight,1=bishop,2=rook,3=queen)
// bits 14-15: move type (0=normal, 1=promotion, 2=en passant, 3=castling)
using Move = uint16_t;

constexpr Move MOVE_NONE = 0;

enum MoveType : uint16_t {
    MT_NORMAL    = 0 << 14,
    MT_PROMOTION = 1 << 14,
    MT_ENPASSANT = 2 << 14,
    MT_CASTLING  = 3 << 14
};

enum PromoPiece : uint16_t {
    PROMO_KNIGHT = 0 << 12,
    PROMO_BISHOP = 1 << 12,
    PROMO_ROOK   = 2 << 12,
    PROMO_QUEEN  = 3 << 12
};

constexpr Move make_move(Square from, Square to) {
    return Move(from | (to << 6));
}

constexpr Move make_move(Square from, Square to, MoveType mt) {
    return Move(from | (to << 6) | mt);
}

constexpr Move make_promo_move(Square from, Square to, PromoPiece pp) {
    return Move(from | (to << 6) | MT_PROMOTION | pp);
}

constexpr Square move_from(Move m) { return Square(m & 0x3F); }
constexpr Square move_to(Move m)   { return Square((m >> 6) & 0x3F); }
constexpr MoveType move_type(Move m) { return MoveType(m & (3 << 14)); }

constexpr PieceType promo_piece_type(Move m) {
    return PieceType(((m >> 12) & 3) + KNIGHT);
}

// Castling rights bitmask
enum CastlingRight : uint8_t {
    NO_CASTLING  = 0,
    WHITE_OO     = 1,
    WHITE_OOO    = 2,
    BLACK_OO     = 4,
    BLACK_OOO    = 8,
    ALL_CASTLING = 15
};

constexpr CastlingRight operator|(CastlingRight a, CastlingRight b) {
    return CastlingRight(uint8_t(a) | uint8_t(b));
}
constexpr CastlingRight operator&(CastlingRight a, CastlingRight b) {
    return CastlingRight(uint8_t(a) & uint8_t(b));
}
constexpr CastlingRight operator~(CastlingRight a) {
    return CastlingRight(~uint8_t(a) & 0xF);
}

// Mate score constants
constexpr int MATE_SCORE = 30000;
constexpr int NO_MATE = 0;

// Move list
struct MoveList {
    Move moves[256];
    int count = 0;
    void add(Move m) { moves[count++] = m; }
};

// Utility: square to string
inline std::string square_to_str(Square s) {
    return std::string(1, 'a' + square_file(s)) + std::string(1, '1' + square_rank(s));
}

inline Square str_to_square(const std::string& s) {
    if (s.size() < 2) return NO_SQUARE;
    int f = s[0] - 'a';
    int r = s[1] - '1';
    if (f < 0 || f > 7 || r < 0 || r > 7) return NO_SQUARE;
    return make_square(f, r);
}
