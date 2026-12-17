#pragma once
#include "position.h"

// UCI options for Hema's style.
extern bool g_personality;   // pick the spiciest move among near-best moves
extern int g_spice_level;    // 25 (tested, nearly free in Elo) .. 100 (wild: for weaker opponents)
extern int g_opponent_elo;   // 0 = unknown; otherwise sets the spice level (2600+ -> 25, 1000 -> 100)
extern int g_contempt;       // cp: draws count as this much worse for Hema

// The level in use: from OpponentElo when given, else SpiceLevel.
int spice_level();
// cp: how much worse than the best move a spicy move may score (30 at level 25 .. 150 at 100).
int spice_margin();
// A move needs this much spice, and this much more than the best move, to replace it
// (80 at level 25 .. 40 at 100). At level 25, mild "toward the king" moves don't qualify:
// they cost -92 Elo in testing when allowed.
int spice_min();
// The lowest score (cp, Hema's view) a spicy move may have: never below -100 by choice.
int spice_threshold(int best_score);

// Static exchange evaluation: material won (cp) by the capture sequence started by m.
int see(const Position& pos, Move m);

// How spicy m is, before any search (sacrifice, check, king attack, pawn storm, no trades).
int spice_static(Position& pos, Move m);

// Bonus for a move that leaves the opponent exactly one good reply (added by the search).
constexpr int SPICE_TRAP = 100;
