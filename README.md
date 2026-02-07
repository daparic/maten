# maten — Chess Mate-in-N Puzzle Solver

A C++17 command-line tool that takes a chess position in FEN notation and finds a forced checkmate sequence in 1 to 6 moves.

```
$ maten "r1nk3r/2b2ppp/p3b3/3NN3/Q2P3q/B2B4/P4PPP/4R1K1 w - - 0 1"
Mate in 2 found!
1. Qd7+ Bxd7  2. Nxf7#
```

## Building

Requires CMake 3.16+ and a C++17 compiler (GCC, Clang, or MSVC).

```bash
mkdir build && cd build
cmake -G "MinGW Makefiles" ..   # or just: cmake ..
cmake --build .
```

## Usage

```
maten [options] <FEN>
  -n <depth>   Maximum mate depth to search (1-6, default: 6)
  -t <mb>      Transposition table size in MB (default: 64)
  -v           Verbose output (search statistics)
  -db <file>   Output solution variations to SQLite database
  --perft <d>  Run perft test at depth d (move generation validation)
  --help       Show usage
```

Both White-to-mate and Black-to-mate positions are supported — the solver determines who delivers mate based on the side to move in the FEN.

### Examples

```bash
# Mate in 1
maten "6k1/5ppp/8/8/8/8/8/4R1K1 w - - 0 1"

# Mate in 3 (Black to move)
maten -n 3 "k5rr/Ppp5/8/4Q3/1P1P4/3q3P/5PP1/R3R1K1 b Qk - 0 1"

# Mate in 6 with verbose output
maten -v -n 6 "4rr2/1p4bk/2p3pn/B3n2b/P4N1q/1P5P/6PK/1BQ1RR2 b - - 1 31"

# Validate move generation with perft
maten --perft 5 "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"
```

### Database Output

When the `-db <file>` option is provided, the solver extracts the solution and all its variations (defender's best moves and all attacking responses) and saves them to the specified SQLite database.

**Schema:**

- **`puzzles` table**:
  - `id`: Puzzle ID
  - `fen`: FEN string
  - `mate_in`: Mate depth found

- **`variations` table**:
  - `id`: Variation ID
  - `puzzle_id`: Foreign key to `puzzles.id`
  - `line_san`: Solution line in SAN (e.g., "1. e4 e5 2. Nf3...")

You can inspect the results using `sqlite3`:
```bash
sqlite3 solutions.db "SELECT * FROM variations JOIN puzzles ON variations.puzzle_id = puzzles.id"
```

## Architecture

```
src/
  types.h           Enums (Color, PieceType, Square), 16-bit Move encoding
  bitboard.h/.cpp   Pre-computed attack tables, runtime magic bitboard generation
  position.h/.cpp   Board state, FEN parsing, make/unmake move, Zobrist hashing
  movegen.h/.cpp    Direct legal move generation with check/pin awareness
  search.h/.cpp     Alpha-beta solver, transposition table, triangular PV table
  notation.h/.cpp   Standard Algebraic Notation (SAN) output
  database.h/.cpp   SQLite database integration for storing solutions
  main.cpp          CLI entry point, perft testing
```

## Design Thinking

### Why bitboards?

Bitboards (one `uint64_t` per piece type/color) enable parallel computation of attacks, pins, and checks via bitwise operations. For a mate solver where move generation speed directly determines solve time, this pays off immediately. Combined with a mailbox array (`Piece board[64]`) for O(1) piece-on-square lookups, it's the standard dual-representation approach used by top engines.

### Why alpha-beta search (not proof-number search)?

For mate-in-N with N up to 6 (maximum 11 plies), alpha-beta with good move ordering is the right choice. Proof-number search excels at very deep mates (mate-in-30+) where the tree is highly irregular, but for shallow depths like 11 plies, alpha-beta with a binary evaluation is simpler, easier to debug, and more than fast enough.

### Why binary evaluation?

Since we only care about checkmate (not positional advantage), the evaluation is trivially simple: positions are either **checkmate** (`MATE_SCORE - ply`), **stalemate** (0), or **undecided** (0 at leaf). No evaluation function, no quiescence search, no piece-square tables. This eliminates an entire class of bugs and keeps the search focused.

### Why iterative deepening?

Even though we could jump directly to the maximum search depth, iterative deepening provides three benefits:
1. Earlier iterations populate the transposition table, providing move ordering hints for deeper searches
2. If the position has a mate-in-2 but we searched for mate-in-6, we find it immediately
3. Natural progress reporting

### Why direct legal move generation?

Instead of generating pseudo-legal moves and filtering out illegal ones, the move generator directly produces only legal moves using check masks and pin restrictions. This avoids generating and testing illegal moves — significant savings in positions with many pieces. The approach: compute checkers, if double check only king moves, if single check restrict to blocking/capturing the checker, and always respect pin rays.

### What was deliberately left out

- **Null-move pruning**: Unsound for mate search — the defender must not be allowed to skip moves
- **Late move reductions**: We need exact results, not heuristic depth reduction
- **Multi-threading**: 11 plies with good move ordering solves in seconds; not worth the complexity
- **Opening book / endgame tablebases**: Irrelevant for a puzzle solver

## Problems Encountered and Resolutions

### Bug 1: Hardcoded magic numbers produced wrong sliding attacks

**Symptom**: Perft(3) from the starting position returned 8,788 instead of the expected 8,902. Investigating per-move counts revealed that after 1.e4, the f1-bishop was generating `Be2` and `Bh3` (wrong — blocked by g2 pawn) but not `Bd3`, `Bc4`, or `Bb5`.

**Root cause**: The initial implementation used hardcoded magic numbers copied from an external source. These magic numbers were not verified against our specific blocker mask computation. A magic number must produce a collision-free hash for *every* occupancy subset of *its specific mask* — magics from one engine's mask layout don't necessarily work with a different mask layout.

**Resolution**: Replaced all hardcoded magic numbers with a runtime magic finder using a xorshift64 PRNG. At startup, for each of the 128 squares (64 bishop + 64 rook), the code generates random sparse candidates (`rand() & rand() & rand()`) and tests them against all occupancy subsets until a collision-free magic is found. This adds only a few milliseconds to startup but guarantees correctness. After this fix, perft(3) = 8,902, perft(5) = 4,865,609 — exact matches.

### Bug 2: Segfault when the rook could "capture" the enemy king

**Symptom**: The position `k7/8/1K6/8/8/8/8/R7 w - - 0 1` caused a segfault during perft or mate solving. Positions with rooks on the a-file and the enemy king on a8 were particularly affected.

**Root cause**: The move generator allowed capturing the enemy king. In this position, the rook on a1 has a clear path to a8, so `Ra8` was generated as a legal capture. When `move_to_san()` made this move to check for check/checkmate, the resulting position had no black king. The subsequent call to `king_square(BLACK)` computed `lsb(0)` — undefined behavior on most architectures, manifesting as a segfault.

In legal chess, you can never capture the king (the previous position would have been illegal). But the solver accepts arbitrary FEN input, so it must handle such positions gracefully.

**Resolution**: Added `enemy_king_bb = pos.pieces(KING, them)` and excluded it from both the king move targets (`KingAttacks[ksq] & ~our_pieces & ~enemy_king_bb`) and the general target mask for non-king pieces (`target = ~our_pieces & ~enemy_king_bb`). This prevents any piece from targeting the enemy king square, eliminating the crash while maintaining correct perft values.

### Bug 3: Principal variation truncated on deeper mates

**Symptom**: Mate-in-5 was correctly found (score = 29991) but only the first 2 moves of the solution were printed: `24. Rxf8+ Neg8` instead of the full 5-move sequence.

**Root cause**: The initial PV extraction walked the transposition table from the root, following `best_move` entries at each position. But during iterative deepening, the TT is shared across all depth iterations. Deeper searches overwrite entries from shallower searches, so by the time mate-in-5 is found, many intermediate TT entries from that search have been replaced by entries from the mate-in-5 search at different positions. The PV chain breaks after just 2-3 moves.

**Resolution**: Replaced TT-based PV extraction with a **triangular PV table** maintained during the search itself. At each node where alpha is improved (a new best move is found), the current move is prepended to the child's PV. This builds the complete PV incrementally during the search and is immune to TT overwrites. After the fix, the full line is displayed:

```
24. Rxf8+ Neg8  25. dxc5+ Re5  26. Bxe5+ Qg7  27. Rxg8+ Nxg8  28. Nf7#
```

## Verified Results

### Move Generation (Perft)

| Position | Depth | Expected | Result | Time |
|----------|-------|----------|--------|------|
| Starting position | 5 | 4,865,609 | 4,865,609 | 11 ms |
| Kiwipete | 4 | 4,085,603 | 4,085,603 | 9 ms |

### Mate Solving

| Depth | Position | Solution | Time |
|-------|----------|----------|------|
| M1 | `6k1/5ppp/8/8/8/8/8/4R1K1 w` | `1. Re8#` | <1 ms |
| M2 | Blackburne vs Smith 1882 | `1. Qd7+ Bxd7 2. Nxf7#` | <1 ms |
| M2 | Sagalchik vs Nakamura 2003 (Black) | `1... Qxa3+ 2. Kxa3 Ra1#` | <1 ms |
| M3 | Lichess study puzzle | `1. Be5+ Kc5 2. Rc1+ Bc4 3. b4#` | 3 ms |
| M3 | Lichess study (Black) | `1... Rxg2+ 2. Kxg2 Qxh3+ 3. Kg1 Qh1#` | <1 ms |
| M4 | Lichess study puzzle | `1. Ng5+ Kf6 2. Bd4+ e5 3. Qf5+ Ke7 4. Qf7#` | 37 ms |
| M5 | Lichess collection | `24. Rxf8+ Neg8 25. dxc5+ Re5 26. Bxe5+ Qg7 27. Rxg8+ Nxg8 28. Nf7#` | 2.3 s |
| M6 | Lichess collection | `31... Neg4+ 32. Kg1 Qg3 33. Bxg6+ Bxg6 34. hxg4 Nxg4 35. Rf2 Qh2+ 36. Kf1 Qh1#` | 2.0 s |
| M6 | Lichess collection (#2) | `21. exf6 Kh7 22. Ng5+ Kg6 23. Ndf3 h5 24. Ne4 dxe4 25. Qg5+ Kh7 26. Qg7#` | 10.8 s |

Performance: ~8-9 million nodes per second on a single thread.

## Sample Puzzle Sources

These are the online resources used to find and verify test positions:

### Mate in 2
- [Mate in 2 Puzzles (real games)](https://www.apronus.com/chess/puzzles/mate-in-2/) — Positions from Blackburne, Kjartansson, Mason, Shamkovich, Sagalchik, McShane and others, with FEN strings

### Mate in 3
- [Lichess: Mate in 3 puzzles](https://lichess.org/study/JrwLZArS/j8tRCe9Y) — 4 positions from Stockfish-simulated games

### Mate in 3 or 4
- [Lichess: Mate in 3 or 4 puzzles](https://lichess.org/study/FfDCg0XR/hChsuTPx) — 8 positions mixing M3 and M4

### Mate in 5
- [Lichess: Mate in 5 collection](https://lichess.org/study/Vvcgj8pb/AH8Y4XYv) — 34 verified positions
- [W.T. Harvey: Rated mate in 5](https://wtharvey.com/ap5.html) — Large collection rated by Lichess

### Mate in 6
- [Lichess: Mate in 6 collection](https://lichess.org/study/0uBy1QsD/SkzabNIN) — 53 verified positions
- [W.T. Harvey: Rated mate in 6](https://wtharvey.com/ap6.html) — Large collection rated by Lichess

### General
- [432K+ chess puzzles in FEN format (GitHub)](https://github.com/rebeccaloran/432k-chess-puzzles) — Massive FEN puzzle database
- [Lichess Tactics Trainer](https://lichess.org/training/mateIn5) — Interactive mate-in-N practice
