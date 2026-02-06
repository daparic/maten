#include "movegen.h"
#include "bitboard.h"

// ============================================================
// Legal move generation
// ============================================================

// Add pawn promotion moves
static void add_promotions(MoveList& list, Square from, Square to) {
    list.add(make_promo_move(from, to, PROMO_QUEEN));
    list.add(make_promo_move(from, to, PROMO_ROOK));
    list.add(make_promo_move(from, to, PROMO_BISHOP));
    list.add(make_promo_move(from, to, PROMO_KNIGHT));
}

void generate_legal_moves(const Position& pos, MoveList& list) {
    list.count = 0;

    Color us = pos.side_to_move;
    Color them = ~us;
    Square ksq = pos.king_square(us);
    Bitboard occ = pos.pieces();
    Bitboard our_pieces = pos.pieces(us);
    Bitboard their_pieces = pos.pieces(them);
    Bitboard enemy_king_bb = pos.pieces(KING, them);
    Bitboard checkers = pos.st->checkers;
    Bitboard pinned = pos.st->pinned[us];

    // ---- King moves (always generated) ----
    Bitboard king_moves = KingAttacks[ksq] & ~our_pieces & ~enemy_king_bb;
    Bitboard king_targets = king_moves;
    while (king_targets) {
        Square to = pop_lsb(king_targets);
        // Check that the king doesn't move into attack
        // Remove king from occupancy to handle sliding piece x-rays
        Bitboard occ_without_king = occ ^ square_bb(ksq);
        if (!(pos.attackers_to(to, occ_without_king) & their_pieces))
            list.add(make_move(ksq, to));
    }

    // If double check, only king moves are legal
    if (more_than_one(checkers))
        return;

    // Target mask: if in check, non-king pieces must block or capture the checker
    Bitboard target;
    if (checkers) {
        Square checker_sq = Square(lsb(checkers));
        target = BetweenBB[ksq][checker_sq] | checkers; // block or capture
    } else {
        target = ~our_pieces & ~enemy_king_bb; // any square not occupied by us or enemy king
    }

    // ---- Pawn moves ----
    {
        Bitboard pawns = pos.pieces(PAWN, us);
        Bitboard rank7 = (us == WHITE) ? Rank7_BB : Rank2_BB; // promotion rank
        Bitboard rank3 = (us == WHITE) ? Rank3_BB : Rank6_BB; // double push intermediate
        int up = (us == WHITE) ? NORTH : SOUTH;

        Bitboard promoting_pawns = pawns & rank7;
        Bitboard non_promoting = pawns & ~rank7;

        // Single pushes (non-promoting)
        Bitboard push1 = (us == WHITE) ? (non_promoting << 8) : (non_promoting >> 8);
        push1 &= ~occ;
        Bitboard push1_targets = push1 & target;
        while (push1_targets) {
            Square to = pop_lsb(push1_targets);
            Square from = Square(to - up);
            if (!(pinned & square_bb(from)) || (LineBB[from][ksq] & square_bb(to)))
                list.add(make_move(from, to));
        }

        // Double pushes
        Bitboard push2 = (us == WHITE) ? ((push1 & rank3) << 8) : ((push1 & rank3) >> 8);
        push2 &= ~occ & target;
        while (push2) {
            Square to = pop_lsb(push2);
            Square from = Square(to - up - up);
            if (!(pinned & square_bb(from)) || (LineBB[from][ksq] & square_bb(to)))
                list.add(make_move(from, to));
        }

        // Pawn captures (non-promoting)
        Bitboard cap_targets = their_pieces & target;
        // Left captures
        Bitboard left_cap = (us == WHITE) ? shift<NORTH_WEST>(non_promoting) : shift<SOUTH_WEST>(non_promoting);
        Bitboard left_targets = left_cap & cap_targets;
        while (left_targets) {
            Square to = pop_lsb(left_targets);
            int left_dir = (us == WHITE) ? NORTH_WEST : SOUTH_WEST;
            Square from = Square(to - left_dir);
            if (!(pinned & square_bb(from)) || (LineBB[from][ksq] & square_bb(to)))
                list.add(make_move(from, to));
        }
        // Right captures
        Bitboard right_cap = (us == WHITE) ? shift<NORTH_EAST>(non_promoting) : shift<SOUTH_EAST>(non_promoting);
        Bitboard right_targets = right_cap & cap_targets;
        while (right_targets) {
            Square to = pop_lsb(right_targets);
            int right_dir = (us == WHITE) ? NORTH_EAST : SOUTH_EAST;
            Square from = Square(to - right_dir);
            if (!(pinned & square_bb(from)) || (LineBB[from][ksq] & square_bb(to)))
                list.add(make_move(from, to));
        }

        // Promoting pawn pushes
        Bitboard promo_push = (us == WHITE) ? (promoting_pawns << 8) : (promoting_pawns >> 8);
        promo_push &= ~occ & target;
        while (promo_push) {
            Square to = pop_lsb(promo_push);
            Square from = Square(to - up);
            if (!(pinned & square_bb(from)) || (LineBB[from][ksq] & square_bb(to)))
                add_promotions(list, from, to);
        }

        // Promoting captures
        Bitboard promo_left = (us == WHITE) ? shift<NORTH_WEST>(promoting_pawns) : shift<SOUTH_WEST>(promoting_pawns);
        Bitboard promo_left_targets = promo_left & cap_targets;
        while (promo_left_targets) {
            Square to = pop_lsb(promo_left_targets);
            int left_dir = (us == WHITE) ? NORTH_WEST : SOUTH_WEST;
            Square from = Square(to - left_dir);
            if (!(pinned & square_bb(from)) || (LineBB[from][ksq] & square_bb(to)))
                add_promotions(list, from, to);
        }
        Bitboard promo_right = (us == WHITE) ? shift<NORTH_EAST>(promoting_pawns) : shift<SOUTH_EAST>(promoting_pawns);
        Bitboard promo_right_targets = promo_right & cap_targets;
        while (promo_right_targets) {
            Square to = pop_lsb(promo_right_targets);
            int right_dir = (us == WHITE) ? NORTH_EAST : SOUTH_EAST;
            Square from = Square(to - right_dir);
            if (!(pinned & square_bb(from)) || (LineBB[from][ksq] & square_bb(to)))
                add_promotions(list, from, to);
        }

        // En passant
        if (pos.st->ep_square != NO_SQUARE) {
            Square ep_sq = pos.st->ep_square;
            Bitboard ep_pawns = PawnAttacks[them][ep_sq] & pawns;
            while (ep_pawns) {
                Square from = pop_lsb(ep_pawns);
                // The captured pawn square
                Square cap_sq = make_square(square_file(ep_sq), square_rank(from));

                // Check if this en passant is legal:
                // 1. If in check, the captured pawn must be the checker OR
                //    the ep square must be in the target mask
                if (checkers) {
                    Square checker_sq = Square(lsb(checkers));
                    if (checker_sq != cap_sq && !(target & square_bb(ep_sq)))
                        continue;
                }

                // 2. Check for the horizontal pin edge case
                Bitboard ep_occ = (occ ^ square_bb(from) ^ square_bb(cap_sq)) | square_bb(ep_sq);
                if (rook_attacks(ksq, ep_occ) & pos.pieces(ROOK, QUEEN, them) & RankBB[square_rank(ksq)])
                    continue;

                // 3. Normal pin check
                if ((pinned & square_bb(from)) && !(LineBB[from][ksq] & square_bb(ep_sq)))
                    continue;

                list.add(make_move(from, ep_sq, MT_ENPASSANT));
            }
        }
    }

    // ---- Knight moves ----
    {
        Bitboard knights = pos.pieces(KNIGHT, us) & ~pinned; // pinned knights can never move
        while (knights) {
            Square from = pop_lsb(knights);
            Bitboard moves = KnightAttacks[from] & target;
            while (moves) {
                Square to = pop_lsb(moves);
                list.add(make_move(from, to));
            }
        }
    }

    // ---- Bishop moves ----
    {
        Bitboard bishops = pos.pieces(BISHOP, us);
        while (bishops) {
            Square from = pop_lsb(bishops);
            Bitboard moves = bishop_attacks(from, occ) & target;
            if (pinned & square_bb(from))
                moves &= LineBB[from][ksq];
            while (moves) {
                Square to = pop_lsb(moves);
                list.add(make_move(from, to));
            }
        }
    }

    // ---- Rook moves ----
    {
        Bitboard rooks = pos.pieces(ROOK, us);
        while (rooks) {
            Square from = pop_lsb(rooks);
            Bitboard moves = rook_attacks(from, occ) & target;
            if (pinned & square_bb(from))
                moves &= LineBB[from][ksq];
            while (moves) {
                Square to = pop_lsb(moves);
                list.add(make_move(from, to));
            }
        }
    }

    // ---- Queen moves ----
    {
        Bitboard queens = pos.pieces(QUEEN, us);
        while (queens) {
            Square from = pop_lsb(queens);
            Bitboard moves = queen_attacks(from, occ) & target;
            if (pinned & square_bb(from))
                moves &= LineBB[from][ksq];
            while (moves) {
                Square to = pop_lsb(moves);
                list.add(make_move(from, to));
            }
        }
    }

    // ---- Castling (only when not in check) ----
    if (!checkers) {
        if (us == WHITE) {
            if ((pos.st->castling & WHITE_OO) &&
                !(occ & (square_bb(F1) | square_bb(G1))) &&
                !(pos.attackers_to(F1) & their_pieces) &&
                !(pos.attackers_to(G1) & their_pieces)) {
                list.add(make_move(E1, G1, MT_CASTLING));
            }
            if ((pos.st->castling & WHITE_OOO) &&
                !(occ & (square_bb(D1) | square_bb(C1) | square_bb(B1))) &&
                !(pos.attackers_to(D1) & their_pieces) &&
                !(pos.attackers_to(C1) & their_pieces)) {
                list.add(make_move(E1, C1, MT_CASTLING));
            }
        } else {
            if ((pos.st->castling & BLACK_OO) &&
                !(occ & (square_bb(F8) | square_bb(G8))) &&
                !(pos.attackers_to(F8) & their_pieces) &&
                !(pos.attackers_to(G8) & their_pieces)) {
                list.add(make_move(E8, G8, MT_CASTLING));
            }
            if ((pos.st->castling & BLACK_OOO) &&
                !(occ & (square_bb(D8) | square_bb(C8) | square_bb(B8))) &&
                !(pos.attackers_to(D8) & their_pieces) &&
                !(pos.attackers_to(C8) & their_pieces)) {
                list.add(make_move(E8, C8, MT_CASTLING));
            }
        }
    }
}

// Generate moves with basic ordering: checks first, captures, then quiet
void generate_moves_ordered(Position& pos, MoveList& list) {
    MoveList all;
    generate_legal_moves(pos, all);

    // Separate into checks, captures, and quiet moves
    MoveList checks, captures, quiet;

    for (int i = 0; i < all.count; i++) {
        Move m = all.moves[i];
        bool is_capture = (pos.piece_on(move_to(m)) != NO_PIECE)
                       || (move_type(m) == MT_ENPASSANT);
        bool is_check = pos.gives_check(m);

        if (is_check)
            checks.add(m);
        else if (is_capture)
            captures.add(m);
        else
            quiet.add(m);
    }

    // Merge: checks first, then captures (MVV-LVA order), then quiet
    list.count = 0;
    for (int i = 0; i < checks.count; i++) list.add(checks.moves[i]);
    for (int i = 0; i < captures.count; i++) list.add(captures.moves[i]);
    for (int i = 0; i < quiet.count; i++) list.add(quiet.moves[i]);
}
