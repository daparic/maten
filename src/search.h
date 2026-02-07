#pragma once

#include "position.h"
#include "types.h"
#include <string>
#include <vector>

// ============================================================
// Transposition Table and Search
// ============================================================

enum TTFlag : uint8_t {
  TT_EXACT = 0,
  TT_LOWER = 1, // score is a lower bound (beta cutoff)
  TT_UPPER = 2  // score is an upper bound (failed low)
};

struct TTEntry {
  uint64_t key;
  int16_t score;
  Move best_move;
  int8_t depth;
  TTFlag flag;
};

class TranspositionTable {
public:
  TranspositionTable(size_t size_mb = 64);
  ~TranspositionTable();

  TTEntry *probe(uint64_t key);
  void store(uint64_t key, int depth, int score, Move best_move, TTFlag flag);
  void clear();
  size_t size() const { return mask + 1; }

private:
  TTEntry *table;
  size_t mask;
};

// Search result: the forced mate line
struct SolveResult {
  bool found;
  int mate_in;          // number of moves (not plies)
  std::vector<Move> pv; // principal variation

  static SolveResult no_mate() { return {false, 0, {}}; }
};

// Search statistics
struct SearchStats {
  uint64_t nodes;
  uint64_t tt_hits;
  uint64_t next_dot; // node count threshold for next progress dot
  int dot_count;     // dots printed on current line
  bool dots_printed; // whether any dots were printed

  void reset() {
    nodes = 0;
    tt_hits = 0;
    next_dot = 100000;
    dot_count = 0;
    dots_printed = false;
  }
};

// Main solver interface
SolveResult solve(Position &pos, int max_mate_depth, TranspositionTable &tt,
                  SearchStats &stats, bool verbose);

// Collect all variations for the solution
std::vector<std::string> collect_variations(Position &pos, int max_depth,
                                            TranspositionTable &tt,
                                            Color attacker);
