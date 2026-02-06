#include "position.h"
#include <sstream>
#include <cstring>
#include <random>

// ============================================================
// Zobrist hashing
// ============================================================

namespace Zobrist {
    uint64_t psq[16][64];
    uint64_t ep_file[8];
    uint64_t castling[16];
    uint64_t side;

    void init() {
        std::mt19937_64 rng(0xBEEF1234CAFE5678ULL);
        for (int p = 0; p < 16; p++)
            for (int s = 0; s < 64; s++)
                psq[p][s] = rng();
        for (int f = 0; f < 8; f++)
            ep_file[f] = rng();
        for (int c = 0; c < 16; c++)
            castling[c] = rng();
        side = rng();
    }
}

// ============================================================
// Position implementation
// ============================================================

void Position::put_piece(Piece p, Square s) {
    board[s] = p;
    Bitboard bb = square_bb(s);
    piece_bb[piece_type(p)] |= bb;
    color_bb[piece_color(p)] |= bb;
}

void Position::remove_piece(Square s) {
    Piece p = board[s];
    Bitboard bb = square_bb(s);
    piece_bb[piece_type(p)] ^= bb;
    color_bb[piece_color(p)] ^= bb;
    board[s] = NO_PIECE;
}

void Position::move_piece(Square from, Square to) {
    Piece p = board[from];
    Bitboard from_to = square_bb(from) | square_bb(to);
    piece_bb[piece_type(p)] ^= from_to;
    color_bb[piece_color(p)] ^= from_to;
    board[from] = NO_PIECE;
    board[to] = p;
}

void Position::set_fen(const std::string& fen) {
    std::memset(piece_bb, 0, sizeof(piece_bb));
    std::memset(color_bb, 0, sizeof(color_bb));
    std::memset(board, NO_PIECE, sizeof(board));
    state_ply = 0;
    st = &state_stack[0];
    std::memset(st, 0, sizeof(StateInfo));
    st->previous = nullptr;
    st->ep_square = NO_SQUARE;
    st->castling = NO_CASTLING;

    std::istringstream ss(fen);
    std::string token;

    // 1. Piece placement
    ss >> token;
    int sq = 56; // start at a8
    for (char c : token) {
        if (c == '/') {
            sq -= 16; // go down one rank (we were at end of rank, go to start of next lower)
        } else if (c >= '1' && c <= '8') {
            sq += (c - '0');
        } else {
            Piece p = NO_PIECE;
            switch (c) {
                case 'P': p = W_PAWN;   break; case 'N': p = W_KNIGHT; break;
                case 'B': p = W_BISHOP; break; case 'R': p = W_ROOK;   break;
                case 'Q': p = W_QUEEN;  break; case 'K': p = W_KING;   break;
                case 'p': p = B_PAWN;   break; case 'n': p = B_KNIGHT; break;
                case 'b': p = B_BISHOP; break; case 'r': p = B_ROOK;   break;
                case 'q': p = B_QUEEN;  break; case 'k': p = B_KING;   break;
                default: break;
            }
            if (p != NO_PIECE) {
                put_piece(p, Square(sq));
                sq++;
            }
        }
    }

    // 2. Active color
    ss >> token;
    side_to_move = (token == "b") ? BLACK : WHITE;

    // 3. Castling
    ss >> token;
    st->castling = NO_CASTLING;
    for (char c : token) {
        switch (c) {
            case 'K': st->castling = CastlingRight(st->castling | WHITE_OO);  break;
            case 'Q': st->castling = CastlingRight(st->castling | WHITE_OOO); break;
            case 'k': st->castling = CastlingRight(st->castling | BLACK_OO);  break;
            case 'q': st->castling = CastlingRight(st->castling | BLACK_OOO); break;
            default: break;
        }
    }

    // 4. En passant
    ss >> token;
    if (token != "-" && token.size() >= 2) {
        st->ep_square = str_to_square(token);
    } else {
        st->ep_square = NO_SQUARE;
    }

    // 5. Halfmove clock
    if (ss >> token) {
        st->halfmove_clock = std::stoi(token);
    }

    // 6. Fullmove number
    if (ss >> token) {
        fullmove_number = std::stoi(token);
    } else {
        fullmove_number = 1;
    }

    // Compute Zobrist key
    st->key = 0;
    for (int s = 0; s < 64; s++) {
        if (board[s] != NO_PIECE)
            st->key ^= Zobrist::psq[board[s]][s];
    }
    if (side_to_move == BLACK)
        st->key ^= Zobrist::side;
    st->key ^= Zobrist::castling[st->castling];
    if (st->ep_square != NO_SQUARE)
        st->key ^= Zobrist::ep_file[square_file(st->ep_square)];

    // Compute check info
    compute_check_info();
}

std::string Position::to_fen() const {
    std::string fen;
    for (int r = 7; r >= 0; r--) {
        int empty = 0;
        for (int f = 0; f < 8; f++) {
            Piece p = board[r * 8 + f];
            if (p == NO_PIECE) {
                empty++;
            } else {
                if (empty) { fen += std::to_string(empty); empty = 0; }
                const char* chars = "PNBRQKxxpnbrqk";
                fen += chars[p < 8 ? p : p - 8 + 8];
            }
        }
        if (empty) fen += std::to_string(empty);
        if (r > 0) fen += '/';
    }
    fen += (side_to_move == WHITE) ? " w " : " b ";
    std::string castling_str;
    if (st->castling & WHITE_OO)  castling_str += 'K';
    if (st->castling & WHITE_OOO) castling_str += 'Q';
    if (st->castling & BLACK_OO)  castling_str += 'k';
    if (st->castling & BLACK_OOO) castling_str += 'q';
    fen += castling_str.empty() ? "-" : castling_str;
    fen += ' ';
    fen += (st->ep_square != NO_SQUARE) ? square_to_str(st->ep_square) : "-";
    fen += ' ' + std::to_string(st->halfmove_clock);
    fen += ' ' + std::to_string(fullmove_number);
    return fen;
}

Bitboard Position::attackers_to(Square s, Bitboard occ) const {
    return (PawnAttacks[BLACK][s] & pieces(PAWN, WHITE))
         | (PawnAttacks[WHITE][s] & pieces(PAWN, BLACK))
         | (KnightAttacks[s]     & pieces(KNIGHT))
         | (bishop_attacks(s, occ) & pieces(BISHOP, QUEEN))
         | (rook_attacks(s, occ)   & pieces(ROOK, QUEEN))
         | (KingAttacks[s]       & pieces(KING));
}

void Position::compute_check_info() {
    Color us = side_to_move;
    Color them = ~us;
    Square ksq = king_square(us);

    st->checkers = attackers_to(ksq) & pieces(them);

    // Compute pinned pieces and blockers for both kings
    for (int c = 0; c < 2; c++) {
        Square their_king = king_square(Color(c));
        Bitboard snipers = ((pieces(BISHOP, QUEEN) & bishop_attacks(their_king, 0))
                          | (pieces(ROOK, QUEEN) & rook_attacks(their_king, 0)))
                          & pieces(Color(c ^ 1));
        st->pinned[c] = 0;
        st->blockers[c] = 0;

        while (snipers) {
            Square sniper_sq = pop_lsb(snipers);
            Bitboard between = BetweenBB[their_king][sniper_sq] & pieces();
            if (!more_than_one(between)) {
                st->blockers[c] |= between;
                if (between & pieces(Color(c)))
                    st->pinned[c] |= between;
            }
        }
    }
}

// Table to update castling rights when a piece moves from/to a square
static CastlingRight castling_rights_mask[64];
static bool castling_mask_initialized = false;

static void init_castling_mask() {
    if (castling_mask_initialized) return;
    for (int i = 0; i < 64; i++)
        castling_rights_mask[i] = ALL_CASTLING;
    castling_rights_mask[A1] = CastlingRight(ALL_CASTLING & ~WHITE_OOO);
    castling_rights_mask[E1] = CastlingRight(ALL_CASTLING & ~(WHITE_OO | WHITE_OOO));
    castling_rights_mask[H1] = CastlingRight(ALL_CASTLING & ~WHITE_OO);
    castling_rights_mask[A8] = CastlingRight(ALL_CASTLING & ~BLACK_OOO);
    castling_rights_mask[E8] = CastlingRight(ALL_CASTLING & ~(BLACK_OO | BLACK_OOO));
    castling_rights_mask[H8] = CastlingRight(ALL_CASTLING & ~BLACK_OO);
    castling_mask_initialized = true;
}

bool Position::gives_check(Move m) const {
    Square from = move_from(m);
    Square to = move_to(m);
    Color them = ~side_to_move;
    Square their_king = king_square(them);

    PieceType pt = piece_type(board[from]);

    // Direct check: does the moved piece attack the enemy king from its new square?
    if (move_type(m) == MT_PROMOTION) {
        pt = promo_piece_type(m);
    }

    Bitboard occ = (pieces() ^ square_bb(from)) | square_bb(to);

    switch (pt) {
        case PAWN:   if (PawnAttacks[side_to_move][to] & square_bb(their_king)) return true; break;
        case KNIGHT: if (KnightAttacks[to] & square_bb(their_king)) return true; break;
        case BISHOP: if (bishop_attacks(to, occ) & square_bb(their_king)) return true; break;
        case ROOK:   if (rook_attacks(to, occ) & square_bb(their_king)) return true; break;
        case QUEEN:  if (queen_attacks(to, occ) & square_bb(their_king)) return true; break;
        default: break;
    }

    // Discovered check: moving the piece reveals an attack on the king
    if (st->blockers[them] & square_bb(from)) {
        // The from-square piece was blocking an attack on the enemy king
        // If from, to, and the king are not on the same line, it's a discovered check
        if (!LineBB[from][their_king] || !(LineBB[from][their_king] & square_bb(to)))
            return true;
    }

    // Special moves
    if (move_type(m) == MT_ENPASSANT) {
        // The captured pawn is removed, potentially revealing an attack
        Square cap_sq = make_square(square_file(to), square_rank(from));
        Bitboard ep_occ = (pieces() ^ square_bb(from) ^ square_bb(cap_sq)) | square_bb(to);
        return (bishop_attacks(their_king, ep_occ) & pieces(BISHOP, QUEEN, side_to_move))
             | (rook_attacks(their_king, ep_occ) & pieces(ROOK, QUEEN, side_to_move));
    }

    if (move_type(m) == MT_CASTLING) {
        // The rook moves, check if it attacks the king from its new square
        Square rook_to;
        if (to > from) rook_to = Square(to - 1); // kingside: rook goes to f1/f8
        else           rook_to = Square(to + 1);  // queenside: rook goes to d1/d8
        Bitboard castle_occ = (pieces() ^ square_bb(from)) | square_bb(to) | square_bb(rook_to);
        // Remove old rook position
        Square rook_from = (to > from) ? Square(to + 1) : Square(to - 2);
        castle_occ ^= square_bb(rook_from);
        return rook_attacks(rook_to, castle_occ) & square_bb(their_king);
    }

    return false;
}


void Position::make_move(Move m) {
    init_castling_mask();

    // Push state
    StateInfo* prev = st;
    st = &state_stack[++state_ply];
    st->previous = prev;
    st->key = prev->key;
    st->castling = prev->castling;
    st->halfmove_clock = prev->halfmove_clock + 1;
    st->ep_square = NO_SQUARE;
    st->captured = NO_PIECE;

    Color us = side_to_move;
    Color them = ~us;
    Square from = move_from(m);
    Square to = move_to(m);
    Piece pc = board[from];
    PieceType pt = piece_type(pc);
    MoveType mt = move_type(m);

    // Handle en passant capture
    if (mt == MT_ENPASSANT) {
        Square cap_sq = make_square(square_file(to), square_rank(from));
        st->captured = board[cap_sq];
        st->key ^= Zobrist::psq[st->captured][cap_sq];
        remove_piece(cap_sq);
    }
    // Handle castling
    else if (mt == MT_CASTLING) {
        // Determine rook from/to
        Square rook_from, rook_to;
        if (to > from) { // kingside
            rook_from = Square(to + 1); // h1 or h8 -- wait, the 'to' for castling
            // Actually in our encoding: from=king, to=king destination (g1/g8 or c1/c8)
            // Kingside: king e1->g1, rook h1->f1
            // Queenside: king e1->c1, rook a1->d1
            rook_from = (us == WHITE) ? H1 : H8;
            rook_to   = Square(to - 1); // f1 or f8
        } else { // queenside
            rook_from = (us == WHITE) ? A1 : A8;
            rook_to   = Square(to + 1); // d1 or d8
        }
        // Move rook
        st->key ^= Zobrist::psq[board[rook_from]][rook_from];
        st->key ^= Zobrist::psq[board[rook_from]][rook_to];
        move_piece(rook_from, rook_to);
    }
    // Handle normal capture
    else if (board[to] != NO_PIECE) {
        st->captured = board[to];
        st->key ^= Zobrist::psq[st->captured][to];
        remove_piece(to);
        st->halfmove_clock = 0;
    }

    // Move the piece
    st->key ^= Zobrist::psq[pc][from];
    if (mt == MT_PROMOTION) {
        // Remove pawn, place promoted piece
        remove_piece(from);
        Piece promo = make_piece(us, promo_piece_type(m));
        put_piece(promo, to);
        st->key ^= Zobrist::psq[promo][to];
        st->halfmove_clock = 0;
    } else {
        move_piece(from, to);
        st->key ^= Zobrist::psq[pc][to];
    }

    // Reset halfmove clock for pawn moves
    if (pt == PAWN) st->halfmove_clock = 0;

    // Update en passant
    if (prev->ep_square != NO_SQUARE)
        st->key ^= Zobrist::ep_file[square_file(prev->ep_square)];

    if (pt == PAWN && std::abs(int(to) - int(from)) == 16) {
        st->ep_square = Square((int(from) + int(to)) / 2);
        st->key ^= Zobrist::ep_file[square_file(st->ep_square)];
    }

    // Update castling rights
    CastlingRight new_castling = CastlingRight(st->castling & castling_rights_mask[from] & castling_rights_mask[to]);
    if (new_castling != st->castling) {
        st->key ^= Zobrist::castling[st->castling];
        st->castling = new_castling;
        st->key ^= Zobrist::castling[st->castling];
    }

    // Switch side
    side_to_move = them;
    st->key ^= Zobrist::side;

    if (us == BLACK) fullmove_number++;

    // Compute check info for the new position
    compute_check_info();
}

void Position::unmake_move(Move m) {
    Color them = side_to_move; // after make, side was flipped
    Color us = ~them;
    side_to_move = us;

    Square from = move_from(m);
    Square to = move_to(m);
    MoveType mt = move_type(m);

    if (us == BLACK) fullmove_number--;

    if (mt == MT_PROMOTION) {
        // Remove promoted piece, restore pawn
        remove_piece(to);
        put_piece(make_piece(us, PAWN), from);
    } else {
        move_piece(to, from);
    }

    // Restore captured piece
    if (mt == MT_ENPASSANT) {
        Square cap_sq = make_square(square_file(to), square_rank(from));
        put_piece(make_piece(them, PAWN), cap_sq);
    } else if (mt == MT_CASTLING) {
        // Undo rook move
        Square rook_from, rook_to;
        if (to > from) { // kingside
            rook_from = (us == WHITE) ? H1 : H8;
            rook_to   = Square(to - 1);
        } else { // queenside
            rook_from = (us == WHITE) ? A1 : A8;
            rook_to   = Square(to + 1);
        }
        move_piece(rook_to, rook_from);
    } else if (st->captured != NO_PIECE) {
        put_piece(st->captured, to);
    }

    // Pop state
    st = st->previous;
    state_ply--;
}
