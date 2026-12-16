#pragma once
#include <string>
#include "position.h"

// Fully legal moves (pins, checks, en passant discovered checks, castling through check).
void generate_legal(const Position& pos, MoveList& list);

// Legal captures, en passant and queen promotions only (for quiescence search).
void generate_captures(const Position& pos, MoveList& list);

// Returns NO_MOVE if the string is not a legal move in this position.
Move parse_uci_move(const Position& pos, const std::string& s);
