#pragma once

#include "types.h"
#include "position.h"

// Generate all legal moves for the position
void generate_legal_moves(const Position& pos, MoveList& list);

// Generate legal moves with checks first (for move ordering in search)
void generate_moves_ordered(Position& pos, MoveList& list);
