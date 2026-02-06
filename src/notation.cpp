#include "notation.h"
#include "movegen.h"
#include "bitboard.h"

std::string move_to_san(const Position& pos, Move m) {
    if (m == MOVE_NONE) return "(none)";

    Square from = move_from(m);
    Square to   = move_to(m);
    MoveType mt = move_type(m);
    Piece pc = pos.piece_on(from);
    PieceType pt = piece_type(pc);

    std::string san;

    // Castling
    if (mt == MT_CASTLING) {
        san = (to > from) ? "O-O" : "O-O-O";
    } else {
        // Piece letter (not for pawns)
        if (pt != PAWN) {
            const char piece_chars[] = "xNBRQK";
            san += piece_chars[pt];

            // Disambiguation: check if another piece of the same type can go to the same square
            MoveList legal;
            generate_legal_moves(pos, legal);
            bool need_file = false, need_rank = false;
            for (int i = 0; i < legal.count; i++) {
                Move other = legal.moves[i];
                if (other == m) continue;
                if (move_to(other) != to) continue;
                Piece other_pc = pos.piece_on(move_from(other));
                if (piece_type(other_pc) != pt) continue;
                // Same piece type going to same square — need disambiguation
                Square other_from = move_from(other);
                if (square_file(other_from) != square_file(from))
                    need_file = true;
                else if (square_rank(other_from) != square_rank(from))
                    need_rank = true;
                else {
                    need_file = true;
                    need_rank = true;
                }
            }
            if (need_file) san += char('a' + square_file(from));
            if (need_rank) san += char('1' + square_rank(from));
        }

        // Capture
        bool is_capture = (pos.piece_on(to) != NO_PIECE) || (mt == MT_ENPASSANT);
        if (is_capture) {
            if (pt == PAWN)
                san += char('a' + square_file(from));
            san += 'x';
        }

        // Destination square
        san += square_to_str(to);

        // Promotion
        if (mt == MT_PROMOTION) {
            const char promo_chars[] = "NBRQ";
            san += '=';
            san += promo_chars[(m >> 12) & 3];
        }
    }

    // Check or checkmate suffix: need to make the move and test
    // We need a mutable copy to test, but the caller passes const.
    // Instead, we can cast away const since make/unmake is reversible.
    Position& mut_pos = const_cast<Position&>(pos);
    mut_pos.make_move(m);

    MoveList responses;
    generate_legal_moves(mut_pos, responses);
    if (mut_pos.in_check()) {
        san += (responses.count == 0) ? '#' : '+';
    }

    mut_pos.unmake_move(m);

    return san;
}
