// Basic tapered evaluation: material, piece-square tables, mobility, bishop pair.
// All numbers are hand-picked starting values; step 5 replaces them with Texel-tuned ones.
#include "eval.h"
#include <algorithm>

namespace {

const int MG_VALUE[6] = {100, 320, 330, 480, 950, 0};
const int EG_VALUE[6] = {120, 300, 320, 520, 950, 0};
const int PHASE_WEIGHT[6] = {0, 1, 1, 2, 4, 0};  // full board = 24

// Per-square-of-mobility bonus (mg, eg), counted around a typical average.
const int MOB_MG[6] = {0, 4, 5, 2, 1, 0};
const int MOB_EG[6] = {0, 4, 5, 4, 2, 0};
const int MOB_AVG[6] = {0, 4, 6, 6, 12, 0};

int PST_MG[12][64], PST_EG[12][64];  // includes material

// Table for a white piece on square s (a1 = 0).
void pst_for(PieceType pt, int s, int& mg, int& eg) {
    int f = file_of(s), r = rank_of(s);
    int df = std::max(3 - f, f - 4), dr = std::max(3 - r, r - 4);
    int center = 6 - (df + dr);  // 0 in corners .. 6 in the middle

    switch (pt) {
        case PAWN: {
            static const int adv_eg[8] = {0, 0, 5, 10, 20, 35, 60, 0};
            mg = (r - 1) * 4 + ((f == 3 || f == 4) && (r == 3 || r == 4) ? 15 : 0);
            eg = adv_eg[r];
            break;
        }
        case KNIGHT: mg = center * 8 - 20; eg = center * 6 - 15; break;
        case BISHOP: mg = center * 4 - 5;  eg = center * 4 - 10; break;
        case ROOK:   mg = (r == 6 ? 20 : 0) + (f == 3 || f == 4 ? 5 : 0); eg = r == 6 ? 10 : 0; break;
        case QUEEN:  mg = center * 2 - 5;  eg = center * 5 - 12; break;
        case KING:
            mg = r == 0 ? (f <= 2 || f >= 6 ? 20 : 0) : -std::min(15 * r, 60);
            eg = center * 10 - 30;
            break;
        default: mg = eg = 0;
    }
}

}  // namespace

void init_eval() {
    for (int pt = PAWN; pt <= KING; ++pt) {
        for (int s = 0; s < 64; ++s) {
            int mg, eg;
            pst_for(PieceType(pt), s, mg, eg);
            PST_MG[make_piece(WHITE, PieceType(pt))][s] = MG_VALUE[pt] + mg;
            PST_EG[make_piece(WHITE, PieceType(pt))][s] = EG_VALUE[pt] + eg;
            PST_MG[make_piece(BLACK, PieceType(pt))][s ^ 56] = MG_VALUE[pt] + mg;  // mirrored
            PST_EG[make_piece(BLACK, PieceType(pt))][s ^ 56] = EG_VALUE[pt] + eg;
        }
    }
}

int evaluate(const Position& pos) {
    int mg[2] = {0, 0}, eg[2] = {0, 0};
    int phase = 0;
    const Bitboard occ = pos.occupied();

    for (int c = WHITE; c <= BLACK; ++c) {
        const Color us = Color(c);
        const Bitboard ours = pos.pieces(us);
        for (int pt = PAWN; pt <= KING; ++pt) {
            const Piece p = make_piece(us, PieceType(pt));
            Bitboard b = pos.pieces(us, PieceType(pt));
            while (b) {
                int s = pop_lsb(b);
                mg[c] += PST_MG[p][s];
                eg[c] += PST_EG[p][s];
                phase += PHASE_WEIGHT[pt];

                if (pt >= KNIGHT && pt <= QUEEN) {
                    Bitboard att = pt == KNIGHT ? KnightAttacks[s]
                                 : pt == BISHOP ? bishop_attacks(s, occ)
                                 : pt == ROOK   ? rook_attacks(s, occ)
                                                : queen_attacks(s, occ);
                    int mob = popcount(att & ~ours) - MOB_AVG[pt];
                    mg[c] += mob * MOB_MG[pt];
                    eg[c] += mob * MOB_EG[pt];
                }
            }
        }
        if (popcount(pos.pieces(us, BISHOP)) >= 2) {
            mg[c] += 30;
            eg[c] += 50;
        }
    }

    phase = std::min(phase, 24);
    int mg_score = mg[WHITE] - mg[BLACK];
    int eg_score = eg[WHITE] - eg[BLACK];
    int score = (mg_score * phase + eg_score * (24 - phase)) / 24;

    const int TEMPO = 10;
    return (pos.side_to_move() == WHITE ? score : -score) + TEMPO;
}
