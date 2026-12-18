// NNUE inference (integer). The accumulators live in Position and are updated incrementally
// by make_move (nnue_update); evaluation only runs the small output layer.
#include "nnue.h"
#include <algorithm>
#include <cstdint>

#if __has_include("nnue_weights.h")
#include "nnue_weights.h"
#endif

#ifdef HAVE_NNUE
bool g_use_nnue = true;
bool g_nnue_track = true;
bool nnue_available() { return true; }

static inline void add_feature(int16_t* acc, int f) {
    const int16_t* w = NNUE_L1W + f * NNUE_HIDDEN;
    for (int i = 0; i < NNUE_HIDDEN; ++i) acc[i] += w[i];
}

void nnue_refresh(Accumulator& acc, const Piece board[64]) {
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < NNUE_HIDDEN; ++i) acc.v[c][i] = NNUE_L1B[i];
    for (int s = 0; s < 64; ++s)
        if (board[s] != NO_PIECE) {
            add_feature(acc.v[WHITE], nnue_feature(WHITE, board[s], s));
            add_feature(acc.v[BLACK], nnue_feature(BLACK, board[s], s));
        }
}

void nnue_update(const Accumulator& src, Accumulator& dst,
                 const PieceSq* add, int n_add, const PieceSq* sub, int n_sub) {
    for (int c = 0; c < 2; ++c) {
        const Color persp = Color(c);
        const int16_t* a0 = NNUE_L1W + nnue_feature(persp, add[0].p, add[0].sq) * NNUE_HIDDEN;
        const int16_t* s0 = NNUE_L1W + nnue_feature(persp, sub[0].p, sub[0].sq) * NNUE_HIDDEN;
        const int16_t* in = src.v[c];
        int16_t* out = dst.v[c];
        // Every real move has at least one add and one sub: fuse them with the copy.
        for (int i = 0; i < NNUE_HIDDEN; ++i) out[i] = in[i] + a0[i] - s0[i];
        for (int k = 1; k < n_add; ++k) {
            const int16_t* w = NNUE_L1W + nnue_feature(persp, add[k].p, add[k].sq) * NNUE_HIDDEN;
            for (int i = 0; i < NNUE_HIDDEN; ++i) out[i] += w[i];
        }
        for (int k = 1; k < n_sub; ++k) {
            const int16_t* w = NNUE_L1W + nnue_feature(persp, sub[k].p, sub[k].sq) * NNUE_HIDDEN;
            for (int i = 0; i < NNUE_HIDDEN; ++i) out[i] -= w[i];
        }
    }
}

int nnue_evaluate(const Position& pos) {
    const Accumulator& acc = pos.accumulator();
    const Color us = pos.side_to_move();
    const int16_t* a = acc.v[us];
    const int16_t* b = acc.v[~us];
    int32_t out = 0;
    for (int i = 0; i < NNUE_HIDDEN; ++i) {
        out += std::clamp<int32_t>(a[i], 0, NNUE_QA) * NNUE_L2W[i];
        out += std::clamp<int32_t>(b[i], 0, NNUE_QA) * NNUE_L2W[NNUE_HIDDEN + i];
    }
    return int((int64_t(out) + NNUE_L2B) * NNUE_SCALE / (NNUE_QA * NNUE_QB));
}
#else
bool g_use_nnue = false;
bool g_nnue_track = false;
bool nnue_available() { return false; }
void nnue_refresh(Accumulator&, const Piece*) {}
void nnue_update(const Accumulator&, Accumulator&, const PieceSq*, int, const PieceSq*, int) {}
int nnue_evaluate(const Position&) { return 0; }
#endif