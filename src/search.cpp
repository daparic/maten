#include "search.h"
#include "movegen.h"
#include "notation.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// ============================================================
// Transposition Table
// ============================================================

TranspositionTable::TranspositionTable(size_t size_mb) {
  size_t entry_count = (size_mb * 1024 * 1024) / sizeof(TTEntry);
  // Round down to power of 2
  size_t n = 1;
  while (n * 2 <= entry_count)
    n *= 2;
  mask = n - 1;
  table = new TTEntry[n];
  clear();
}

TranspositionTable::~TranspositionTable() { delete[] table; }

void TranspositionTable::clear() {
  std::memset(table, 0, (mask + 1) * sizeof(TTEntry));
}

TTEntry *TranspositionTable::probe(uint64_t key) {
  TTEntry *entry = &table[key & mask];
  if (entry->key == key)
    return entry;
  return nullptr;
}

void TranspositionTable::store(uint64_t key, int depth, int score,
                               Move best_move, TTFlag flag) {
  TTEntry *entry = &table[key & mask];
  // Replace if: empty, or new entry has >= depth, or different position
  if (entry->key == 0 || entry->key != key || depth >= entry->depth) {
    entry->key = key;
    entry->score = (int16_t)score;
    entry->best_move = best_move;
    entry->depth = (int8_t)depth;
    entry->flag = flag;
  }
}

// ============================================================
// Mate score adjustment for TT storage
// ============================================================

static int score_to_tt(int score, int ply) {
  if (score > MATE_SCORE - 100)
    return score + ply;
  if (score < -MATE_SCORE + 100)
    return score - ply;
  return score;
}

static int score_from_tt(int score, int ply) {
  if (score > MATE_SCORE - 100)
    return score - ply;
  if (score < -MATE_SCORE + 100)
    return score + ply;
  return score;
}

// ============================================================
// Triangular PV Table
// ============================================================

constexpr int MAX_PLY = 32;

struct PVTable {
  Move pv[MAX_PLY][MAX_PLY];
  int pv_len[MAX_PLY];

  void init(int ply) { pv_len[ply] = 0; }

  void update(int ply, Move m) {
    pv[ply][0] = m;
    // Copy child PV
    int child_len = (ply + 1 < MAX_PLY) ? pv_len[ply + 1] : 0;
    for (int i = 0; i < child_len && i + 1 < MAX_PLY; i++)
      pv[ply][i + 1] = pv[ply + 1][i];
    pv_len[ply] = child_len + 1;
  }

  std::vector<Move> get_pv() const {
    std::vector<Move> result;
    for (int i = 0; i < pv_len[0]; i++)
      result.push_back(pv[0][i]);
    return result;
  }
};

// ============================================================
// Alpha-Beta Search
// ============================================================

static int alpha_beta(Position &pos, int depth, int alpha, int beta, int ply,
                      TranspositionTable &tt, SearchStats &stats,
                      PVTable &pvt) {
  stats.nodes++;
  if (stats.nodes >= stats.next_dot) {
    std::fputc('.', stderr);
    stats.dot_count++;
    if (stats.dot_count % 64 == 0)
      std::fputc('\n', stderr);
    std::fflush(stderr);
    stats.next_dot += 100000;
    stats.dots_printed = true;
  }
  pvt.init(ply);

  // Generate legal moves to check for checkmate/stalemate
  MoveList moves;
  generate_legal_moves(pos, moves);

  if (moves.count == 0) {
    if (pos.in_check())
      return -MATE_SCORE + ply; // Checkmate: side to move is mated
    return NO_MATE;             // Stalemate
  }

  if (depth <= 0)
    return NO_MATE; // Depth exhausted, no mate found

  // Transposition table probe
  uint64_t key = pos.key();
  TTEntry *entry = tt.probe(key);
  Move tt_move = MOVE_NONE;
  if (entry && entry->depth >= depth) {
    stats.tt_hits++;
    int tt_score = score_from_tt(entry->score, ply);
    tt_move = entry->best_move;

    if (entry->flag == TT_EXACT)
      return tt_score;
    if (entry->flag == TT_LOWER && tt_score >= beta)
      return tt_score;
    if (entry->flag == TT_UPPER && tt_score <= alpha)
      return tt_score;
  } else if (entry) {
    tt_move = entry->best_move;
  }

  // Move ordering: TT move first, then checks, captures, quiet
  MoveList ordered;
  generate_moves_ordered(pos, ordered);

  // Put TT move first if it exists
  if (tt_move != MOVE_NONE) {
    for (int i = 0; i < ordered.count; i++) {
      if (ordered.moves[i] == tt_move && i > 0) {
        Move tmp = ordered.moves[0];
        ordered.moves[0] = ordered.moves[i];
        ordered.moves[i] = tmp;
        break;
      }
    }
  }

  int best_score = -MATE_SCORE - 1;
  Move best_move = MOVE_NONE;
  TTFlag flag = TT_UPPER;

  for (int i = 0; i < ordered.count; i++) {
    Move m = ordered.moves[i];
    pos.make_move(m);
    int score =
        -alpha_beta(pos, depth - 1, -beta, -alpha, ply + 1, tt, stats, pvt);
    pos.unmake_move(m);

    if (score > best_score) {
      best_score = score;
      best_move = m;
      if (score > alpha) {
        alpha = score;
        flag = TT_EXACT;
        pvt.update(ply, m);
        if (alpha >= beta) {
          flag = TT_LOWER;
          break;
        }
      }
    }
  }

  tt.store(key, depth, score_to_tt(best_score, ply), best_move, flag);
  return best_score;
}

// ============================================================
// Solver: iterative deepening
// ============================================================

SolveResult solve(Position &pos, int max_mate_depth, TranspositionTable &tt,
                  SearchStats &stats, bool verbose) {
  stats.reset();

  for (int n = 1; n <= max_mate_depth; n++) {
    int search_depth = 2 * n - 1; // plies

    if (verbose)
      std::fprintf(stderr, "Searching mate in %d (%d plies)...\n", n,
                   search_depth);

    PVTable pvt;
    std::memset(&pvt, 0, sizeof(pvt));

    int score = alpha_beta(pos, search_depth, -MATE_SCORE - 1, MATE_SCORE + 1,
                           0, tt, stats, pvt);

    if (verbose)
      std::fprintf(stderr, "  nodes: %llu, tt_hits: %llu, score: %d\n",
                   (unsigned long long)stats.nodes,
                   (unsigned long long)stats.tt_hits, score);

    // Check if we found a forced mate
    if (score >= MATE_SCORE - 2 * n) {
      int mate_plies = MATE_SCORE - score;
      int mate_moves = (mate_plies + 1) / 2;

      SolveResult result;
      result.found = true;
      result.mate_in = mate_moves;
      result.pv = pvt.get_pv();
      return result;
    }
  }

  return SolveResult::no_mate();
}

// ============================================================
// Variation Collector
// ============================================================

std::vector<std::string> collect_variations(Position &pos, int max_depth,
                                            TranspositionTable &tt,
                                            Color attacker) {
  std::vector<std::string> result;

  MoveList moves;
  generate_legal_moves(pos, moves);

  if (moves.count == 0) {
    if (pos.in_check()) {
      return {"#"}; // Checkmate
    } else {
      return {}; // Stalemate (no solution line here)
    }
  }

  if (max_depth <= 0)
    return {};

  if (pos.side_to_move == attacker) {
    // Attacker's turn: Follow the best move from TT
    Move best_move = MOVE_NONE;
    uint64_t key = pos.key();
    TTEntry *entry = tt.probe(key);

    if (entry && entry->best_move != MOVE_NONE) {
      best_move = entry->best_move;
    }

    // If TT doesn't have it, we might be in trouble or it's a leaf.
    // For now, assume TT is populated by solve().

    if (best_move != MOVE_NONE) {
      // Verify legality just in case
      bool legal = false;
      for (int i = 0; i < moves.count; i++) {
        if (moves.moves[i] == best_move) {
          legal = true;
          break;
        }
      }

      if (legal) {
        std::string move_str = move_to_san(pos, best_move);
        pos.make_move(best_move);
        std::vector<std::string> child_lines =
            collect_variations(pos, max_depth - 1, tt, attacker);
        pos.unmake_move(best_move);

        if (child_lines.empty()) {
          // If we moved and got no lines, maybe we just mated?
          // But we check mate at start.
          // If child_lines empty, it means no mate found deeper or
          // stalemate. But if we are attacker, we expect to mate.
          // If child_lines is empty, it means this move itself is the mate.
          result.push_back(move_str);
        } else {
          for (const auto &line : child_lines) {
            if (line == "#") {
              result.push_back(move_str);
            } else {
              result.push_back(move_str + " " + line);
            }
          }
        }
      }
    }
  } else {
    // Defender's turn: Try ALL moves
    for (int i = 0; i < moves.count; i++) {
      Move m = moves.moves[i];
      std::string move_str = move_to_san(pos, m);

      pos.make_move(m);
      std::vector<std::string> child_lines =
          collect_variations(pos, max_depth - 1, tt, attacker);
      pos.unmake_move(m);

      // Filter out empty lines (stalemates or non-mating lines) if we want
      // strictly mating lines. But if it's a solution, ALL variations
      // should lead to mate. If one doesn't, technically the puzzle is
      // flawed or depth exceeded. We'll include whatever we find.

      for (const auto &line : child_lines) {
        if (line == "#") {
          result.push_back(move_str);
        } else {
          result.push_back(move_str + " " + line);
        }
      }
    }
  }

  return result;
}
