#pragma once
#include "position.h"

// NNUE: 768 inputs (piece type x color x square, from each side's view) -> 128 hidden (shared
// weights, one accumulator per side) -> clipped ReLU -> 1 output. Trained by nnue_train.cpp.
constexpr int NNUE_INPUTS = 768;
constexpr int NNUE_HIDDEN = 128;
constexpr int NNUE_QA = 255;    // hidden layer quantisation
constexpr int NNUE_QB = 64;     // output layer quantisation
constexpr int NNUE_SCALE = 400; // network output 1.0 = 400 cp

extern bool g_use_nnue;  // UCI option UseNNUE

bool nnue_available();               // a trained net was compiled in (src/nnue_weights.h)
int nnue_evaluate(const Position& pos);  // cp, side to move's view

// Input index of piece p on square sq, seen from perspective `persp` (board flipped for black).
inline int nnue_feature(Color persp, Piece p, int sq) {
    return ((color_of(p) == persp ? 0 : 6) + type_of(p)) * 64 + (persp == WHITE ? sq : sq ^ 56);
}

int run_nnue_train(int argc, char* argv[]);  // hemachess train <epochs> <hidden ignored> <files...>
