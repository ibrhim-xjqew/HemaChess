#pragma once
#include <cstdint>
#include "position.h"

uint64_t perft(Position& pos, int depth);
void perft_divide(Position& pos, int depth);  // Stockfish-style "move: count" output
bool run_perft_suite(bool quick);             // known positions; true if all pass
