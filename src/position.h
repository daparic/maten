#pragma once

#include "types.h"
#include "bitboard.h"
#include <string>

// ============================================================
// Position: board state, make/unmake move, Zobrist hashing
// ============================================================

// Zobrist random numbers
namespace Zobrist {
    extern uint64_t psq[16][64];      // piece-square
    extern uint64_t ep_file[8];       // en passant file
    extern uint64_t castling[16];     // castling rights
    extern uint64_t side;             // side to move
    void init();
}

struct StateInfo {
    uint64_t       key;
    Piece          captured;
    Square         ep_square;
    CastlingRight  castling;
    int            halfmove_clock;
    Bitboard       checkers;
    Bitboard       pinned[2];        // pinned pieces for each color
    Bitboard       blockers[2];      // pieces blocking slider attacks on king
    StateInfo*     previous;
};

class Position {
public:
    // Board state
    Bitboard piece_bb[PIECE_TYPE_NB]; // bitboard per piece type
    Bitboard color_bb[COLOR_NB];      // bitboard per color
    Piece    board[SQUARE_NB];        // mailbox

    Color    side_to_move;
    int      fullmove_number;
    StateInfo* st;

    // State stack for make/unmake (max depth for mate-in-6 = 11 plies + some margin)
    StateInfo state_stack[64];
    int       state_ply;

    // Setup
    void set_fen(const std::string& fen);
    std::string to_fen() const;

    // Queries
    Bitboard pieces() const { return color_bb[WHITE] | color_bb[BLACK]; }
    Bitboard pieces(Color c) const { return color_bb[c]; }
    Bitboard pieces(PieceType pt) const { return piece_bb[pt]; }
    Bitboard pieces(PieceType pt, Color c) const { return piece_bb[pt] & color_bb[c]; }
    Bitboard pieces(PieceType pt1, PieceType pt2) const { return piece_bb[pt1] | piece_bb[pt2]; }
    Bitboard pieces(PieceType pt1, PieceType pt2, Color c) const { return (piece_bb[pt1] | piece_bb[pt2]) & color_bb[c]; }
    Piece    piece_on(Square s) const { return board[s]; }
    Square   king_square(Color c) const { return Square(lsb(pieces(KING, c))); }

    Bitboard attackers_to(Square s, Bitboard occ) const;
    Bitboard attackers_to(Square s) const { return attackers_to(s, pieces()); }
    bool     in_check() const { return st->checkers != 0; }
    bool     gives_check(Move m) const;

    // Make/unmake
    void make_move(Move m);
    void unmake_move(Move m);

    // Key
    uint64_t key() const { return st->key; }

private:
    void put_piece(Piece p, Square s);
    void remove_piece(Square s);
    void move_piece(Square from, Square to);
    void compute_check_info();
};
