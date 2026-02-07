#include "bitboard.h"
#include "database.h"
#include "movegen.h"
#include "notation.h"
#include "position.h"
#include "search.h"
#include "types.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <string>

static void print_usage(const char *prog) {
  std::fprintf(stderr, "Usage: %s [options] <FEN>\n", prog);
  std::fprintf(
      stderr,
      "  -n <depth>   Maximum mate depth to search (1-6, default: 6)\n");
  std::fprintf(stderr,
               "  -t <mb>      Transposition table size in MB (default: 64)\n");
  std::fprintf(stderr, "  -v           Verbose output (search statistics)\n");
  std::fprintf(stderr,
               "  --perft <d>  Run perft test at depth d (for debugging)\n");
  std::fprintf(stderr, "  --help       Show this help\n");
}

// ============================================================
// Perft (for move generation validation)
// ============================================================

static uint64_t perft(Position &pos, int depth) {
  if (depth == 0)
    return 1;

  MoveList moves;
  generate_legal_moves(pos, moves);

  if (depth == 1)
    return moves.count;

  uint64_t nodes = 0;
  for (int i = 0; i < moves.count; i++) {
    pos.make_move(moves.moves[i]);
    nodes += perft(pos, depth - 1);
    pos.unmake_move(moves.moves[i]);
  }
  return nodes;
}

static void run_perft(Position &pos, int depth) {
  std::printf("Perft results for: %s\n", pos.to_fen().c_str());

  auto start = std::chrono::high_resolution_clock::now();

  MoveList moves;
  generate_legal_moves(pos, moves);

  uint64_t total = 0;
  for (int i = 0; i < moves.count; i++) {
    Move m = moves.moves[i];
    pos.make_move(m);
    uint64_t count = perft(pos, depth - 1);
    pos.unmake_move(m);
    total += count;

    std::string san = move_to_san(pos, m);
    std::printf("  %-7s %llu\n", san.c_str(), (unsigned long long)count);
  }

  auto end = std::chrono::high_resolution_clock::now();
  double ms = std::chrono::duration<double, std::milli>(end - start).count();

  std::printf("Total: %llu nodes in %.1f ms\n", (unsigned long long)total, ms);
}

// ============================================================
// Main
// ============================================================

int main(int argc, char *argv[]) {
  // Initialize lookup tables
  bitboard_init();
  Zobrist::init();

  int max_depth = 6;
  int tt_size = 64;
  bool verbose = false;
  int perft_depth = 0;
  std::string fen;
  std::string db_path;

  // Parse arguments
  for (int i = 1; i < argc; i++) {
    if (std::strcmp(argv[i], "--help") == 0 ||
        std::strcmp(argv[i], "-h") == 0) {
      print_usage(argv[0]);
      std::fprintf(
          stderr,
          "  -db <file>   Output solution variations to SQLite database\n");
      return 0;
    } else if (std::strcmp(argv[i], "-n") == 0 && i + 1 < argc) {
      max_depth = std::atoi(argv[++i]);
      if (max_depth < 1)
        max_depth = 1;
      if (max_depth > 6)
        max_depth = 6;
    } else if (std::strcmp(argv[i], "-t") == 0 && i + 1 < argc) {
      tt_size = std::atoi(argv[++i]);
      if (tt_size < 1)
        tt_size = 1;
    } else if (std::strcmp(argv[i], "-v") == 0) {
      verbose = true;
    } else if (std::strcmp(argv[i], "--perft") == 0 && i + 1 < argc) {
      perft_depth = std::atoi(argv[++i]);
    } else if (std::strcmp(argv[i], "-db") == 0 && i + 1 < argc) {
      db_path = argv[++i];
    } else {
      // Remaining args form the FEN string
      if (!fen.empty())
        fen += ' ';
      fen += argv[i];
    }
  }

  if (fen.empty()) {
    // Default: starting position
    fen = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";
  }

  Position pos;
  pos.set_fen(fen);

  if (verbose) {
    std::fprintf(stderr, "Position: %s\n", pos.to_fen().c_str());
  }

  // Perft mode
  if (perft_depth > 0) {
    run_perft(pos, perft_depth);
    return 0;
  }

  // Solve mode
  TranspositionTable tt(tt_size);
  SearchStats stats;

  auto start = std::chrono::high_resolution_clock::now();
  SolveResult result = solve(pos, max_depth, tt, stats, verbose);
  auto end = std::chrono::high_resolution_clock::now();
  double ms = std::chrono::duration<double, std::milli>(end - start).count();

  // End the progress dots line if it didn't end with a newline already
  if (stats.dots_printed && stats.dot_count % 64 != 0)
    std::fputc('\n', stderr);

  if (result.found) {
    std::printf("Mate in %d found!\n", result.mate_in);

    // Print the solution line
    int move_num = pos.fullmove_number;
    Color side = pos.side_to_move;

    for (size_t i = 0; i < result.pv.size(); i++) {
      if (side == WHITE) {
        std::printf("%d. ", move_num);
      } else if (i == 0) {
        std::printf("%d... ", move_num);
      }

      std::string san = move_to_san(pos, result.pv[i]);
      std::printf("%s", san.c_str());

      pos.make_move(result.pv[i]);
      side = ~side;
      if (side == WHITE)
        move_num++;

      if (i + 1 < result.pv.size()) {
        std::printf(side == WHITE ? "  " : " ");
      }
    }
    std::printf("\n");

    // Unmake all moves to restore position for variation collection
    for (int i = (int)result.pv.size() - 1; i >= 0; i--)
      pos.unmake_move(result.pv[i]);

    // Save to database if requested
    if (!db_path.empty()) {
      Database db;
      if (db.init(db_path)) {
        int64_t puzzle_id = db.insert_puzzle(pos.to_fen(), result.mate_in);
        if (puzzle_id != -1) {
          std::vector<std::string> variations =
              collect_variations(pos, max_depth * 2, tt, pos.side_to_move);
          int count = 0;
          for (const auto &line : variations) {
            db.insert_variation(puzzle_id, line);
            count++;
          }
          std::printf("Saved %d variations to database.\n", count);
        } else {
          std::fprintf(stderr, "Failed to insert puzzle into database.\n");
        }
      } else {
        std::fprintf(stderr, "Failed to open database: %s\n", db_path.c_str());
      }
    }

  } else {
    std::printf("No mate in %d found.\n", max_depth);
  }

  // Always print total positions examined
  std::printf("Positions examined: %llu\n", (unsigned long long)stats.nodes);

  if (verbose) {
    std::fprintf(stderr, "Time: %.1f ms\n", ms);
    std::fprintf(stderr, "Nodes: %llu\n", (unsigned long long)stats.nodes);
    std::fprintf(stderr, "TT hits: %llu\n", (unsigned long long)stats.tt_hits);
    if (ms > 0)
      std::fprintf(stderr, "NPS: %.0f\n", stats.nodes / (ms / 1000.0));
  }

  return 0;
}
