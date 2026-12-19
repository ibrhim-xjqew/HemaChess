#pragma once
#include <atomic>
#include <cstdint>
#include "position.h"

struct SearchLimits {
    int64_t time[2] = {-1, -1};  // ms left (wtime, btime), -1 = not given
    int64_t inc[2] = {0, 0};
    int movestogo = 0;
    int64_t movetime = -1;
    int depth = 0;       // 0 = no limit
    uint64_t nodes = 0;  // 0 = no limit
    bool infinite = false;
};

struct SearchResult {
    Move best = NO_MOVE;
    int score = 0;
    int depth = 0;
    uint64_t nodes = 0;
};

constexpr int MATE = 31000;
constexpr int MAX_PLY = 128;

extern std::atomic<bool> g_stop;
extern int g_move_overhead;  // ms

// Strength limit (UCI_LimitStrength / UCI_Elo): shallower search, and the move is drawn at random
// from the root moves, weighted by score, so weaker settings make human-like mistakes.
extern bool g_limit_strength;
extern int g_strength_elo;   // 600..3000 on the Stockfish UCI_Elo scale (calibrated at 1400-2600; far too weak below 1000)
extern int g_human_elo;      // 200..3000 chess.com blitz rating, used instead of g_strength_elo; 0 = off

// Clears the transposition table and move-ordering history (new game).
void clear_search_state();

// Runs iterative deepening on a copy of pos. Prints UCI info lines (and bestmove if print_best).
SearchResult search(Position pos, const SearchLimits& limits, bool verbose, bool print_best);
