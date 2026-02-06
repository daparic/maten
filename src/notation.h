#pragma once

#include "types.h"
#include "position.h"
#include <string>

// Convert a move to Standard Algebraic Notation (e.g. "Nf3", "Qxf7+", "O-O", "e8=Q#")
std::string move_to_san(const Position& pos, Move m);
