// NNUE inference (integer). The accumulators are rebuilt from scratch at each evaluation:
// with 128 hidden units that is a few hundred vector adds.
#include "nnue.h"
#include <algorithm>
#include <cstdint>

#if __has_include("nnue_weights.h")
#include "nnue_weights.h"
#endif

#ifdef HAVE_NNUE
bool g_use_nnue = true;
bool nnue_available() { return true; }

int nnue_evaluate(const Position& pos) {
    alignas(64) int16_t acc[2][NNUE_HIDDEN];
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < NNUE_HIDDEN; ++i) acc[c][i] = NNUE_L1B[i];

    for (int pc = 0; pc < 12; ++pc) {
        Bitboard b = pos.pieces(Color(pc / 6), PieceType(pc % 6));
        while (b) {
            const int sq = pop_lsb(b);
            const int16_t* w = NNUE_L1W + nnue_feature(WHITE, Piece(pc), sq) * NNUE_HIDDEN;
            const int16_t* k = NNUE_L1W + nnue_feature(BLACK, Piece(pc), sq) * NNUE_HIDDEN;
            for (int i = 0; i < NNUE_HIDDEN; ++i) acc[WHITE][i] += w[i];
            for (int i = 0; i < NNUE_HIDDEN; ++i) acc[BLACK][i] += k[i];
        }
    }

    const Color us = pos.side_to_move();
    int32_t out = 0;
    for (int i = 0; i < NNUE_HIDDEN; ++i) {
        out += std::clamp<int32_t>(acc[us][i], 0, NNUE_QA) * NNUE_L2W[i];
        out += std::clamp<int32_t>(acc[~us][i], 0, NNUE_QA) * NNUE_L2W[NNUE_HIDDEN + i];
    }
    return int((int64_t(out) + NNUE_L2B) * NNUE_SCALE / (NNUE_QA * NNUE_QB));
}
#else
bool g_use_nnue = false;
bool nnue_available() { return false; }
int nnue_evaluate(const Position&) { return 0; }
#endif
