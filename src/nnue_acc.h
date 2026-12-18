#pragma once
#include <cstdint>
#include "types.h"

// NNUE hidden-layer accumulators, one per perspective. Position keeps a stack of them and
// updates the top one in make_move (only the 2-4 changed pieces), so evaluation no longer
// rebuilds them from scratch.
constexpr int NNUE_HIDDEN = 128;

struct Accumulator {
    alignas(64) int16_t v[2][NNUE_HIDDEN];
};

extern bool g_nnue_track;  // false = skip accumulator updates (perft)

struct PieceSq { Piece p; int sq; };

// Build from scratch: biases + every piece on the board.
void nnue_refresh(Accumulator& acc, const Piece board[64]);

// dst = src + added features - removed features (both perspectives).
void nnue_update(const Accumulator& src, Accumulator& dst,
                 const PieceSq* add, int n_add, const PieceSq* sub, int n_sub);
