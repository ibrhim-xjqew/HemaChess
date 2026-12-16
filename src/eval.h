#pragma once
#include "position.h"

// Every evaluation term is "weight x feature count", with separate middlegame (MG) and
// endgame (EG) weights blended by game phase. That makes the eval linear in its weights,
// which is what the Texel tuner (tune.cpp) needs.
namespace Param {
enum : int {
    PST = 0,                    // [piece type][square], white's view; includes material
    MOB_N = PST + 6 * 64,       // knight mobility by number of safe squares (0..8)
    MOB_B = MOB_N + 9,          // bishop (0..13)
    MOB_R = MOB_B + 14,         // rook (0..14)
    MOB_Q = MOB_R + 15,         // queen (0..27)
    BISHOP_PAIR = MOB_Q + 28,
    PASSED = BISHOP_PAIR + 1,   // passed pawn by relative rank [8]
    DOUBLED = PASSED + 8,       // per extra pawn on a file
    ISOLATED = DOUBLED + 1,
    ROOK_OPEN = ISOLATED + 1,   // no pawns on the file
    ROOK_SEMI = ROOK_OPEN + 1,  // no own pawns on the file
    KING_SHIELD = ROOK_SEMI + 1,  // own pawns in front of the king
    KING_ATTACK = KING_SHIELD + 1,  // [N, B, R, Q] attacked squares in the enemy king zone
    NUM = KING_ATTACK + 4
};
}

extern int W_MG[Param::NUM], W_EG[Param::NUM];

void init_eval();

// Static evaluation in centipawns from the side to move's point of view.
int evaluate(const Position& pos);

// For the tuner: feature counts (white minus black) and game phase (0..24) of a position.
struct EvalTrace {
    int coef[Param::NUM];
    int phase;
};
void eval_trace(const Position& pos, EvalTrace& trace);
