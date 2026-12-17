// Tapered, linear evaluation. Starting weights are hand-made (formulas below);
// tuned weights from eval_weights.h replace them when present (step 5, Texel tuning).
#include "eval.h"
#include "nnue.h"
#include <algorithm>
#include <cstring>
#include "eval_weights.h"

int W_MG[Param::NUM], W_EG[Param::NUM];

namespace {

const int PHASE_WEIGHT[6] = {0, 1, 1, 2, 4, 0};  // full board = 24

Bitboard FileMask[8];
Bitboard AdjacentFiles[8];
Bitboard PassedMask[2][64];  // squares in front (same + adjacent files) that enemy pawns must not occupy
Bitboard ShieldMask[2][64];  // squares in front of a king where own pawns count as a shield

// Hand-made starting weights (used until tuned weights exist).
void default_weights() {
    const int mg_value[6] = {100, 320, 330, 480, 950, 0};
    const int eg_value[6] = {120, 300, 320, 520, 950, 0};
    for (int pt = PAWN; pt <= KING; ++pt) {
        for (int s = 0; s < 64; ++s) {
            int f = file_of(s), r = rank_of(s);
            int df = std::max(3 - f, f - 4), dr = std::max(3 - r, r - 4);
            int center = 6 - (df + dr);
            int mg = 0, eg = 0;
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
            }
            W_MG[Param::PST + pt * 64 + s] = mg_value[pt] + mg;
            W_EG[Param::PST + pt * 64 + s] = eg_value[pt] + eg;
        }
    }
    struct { int base, n, avg, mg, eg; } mob[] = {
        {Param::MOB_N, 9, 4, 4, 4}, {Param::MOB_B, 14, 6, 5, 5},
        {Param::MOB_R, 15, 6, 2, 4}, {Param::MOB_Q, 28, 12, 1, 2}};
    for (auto& m : mob)
        for (int i = 0; i < m.n; ++i) {
            W_MG[m.base + i] = (i - m.avg) * m.mg;
            W_EG[m.base + i] = (i - m.avg) * m.eg;
        }
    W_MG[Param::BISHOP_PAIR] = 30;
    W_EG[Param::BISHOP_PAIR] = 50;
    // New terms start at small sensible values; the tuner finds the real ones.
    const int passed_eg[8] = {0, 5, 10, 20, 35, 60, 90, 0};
    for (int r = 0; r < 8; ++r) {
        W_MG[Param::PASSED + r] = passed_eg[r] / 2;
        W_EG[Param::PASSED + r] = passed_eg[r];
    }
    W_MG[Param::DOUBLED] = -10; W_EG[Param::DOUBLED] = -20;
    W_MG[Param::ISOLATED] = -10; W_EG[Param::ISOLATED] = -10;
    W_MG[Param::ROOK_OPEN] = 20; W_EG[Param::ROOK_OPEN] = 10;
    W_MG[Param::ROOK_SEMI] = 10; W_EG[Param::ROOK_SEMI] = 5;
    W_MG[Param::KING_SHIELD] = 10; W_EG[Param::KING_SHIELD] = 0;
    const int attack[4] = {8, 6, 8, 10};
    for (int i = 0; i < 4; ++i) {
        W_MG[Param::KING_ATTACK + i] = attack[i];
        W_EG[Param::KING_ATTACK + i] = 0;
    }
}

// TRACE = false: return the score. TRACE = true: fill the trace with feature counts instead.
template <bool TRACE>
int eval_impl(const Position& pos, EvalTrace* trace) {
    int mg = 0, eg = 0, phase = 0;
    auto add = [&](int idx, int c) {  // c is from white's point of view
        if constexpr (TRACE) trace->coef[idx] += c;
        else { mg += c * W_MG[idx]; eg += c * W_EG[idx]; }
    };

    const Bitboard occ = pos.occupied();
    const Bitboard pawns[2] = {pos.pieces(WHITE, PAWN), pos.pieces(BLACK, PAWN)};
    Bitboard pawn_att[2];
    pawn_att[WHITE] = ((pawns[WHITE] & ~FILE_A) << 7) | ((pawns[WHITE] & ~FILE_H) << 9);
    pawn_att[BLACK] = ((pawns[BLACK] & ~FILE_A) >> 9) | ((pawns[BLACK] & ~FILE_H) >> 7);

    for (int c = WHITE; c <= BLACK; ++c) {
        const Color us = Color(c), them = ~us;
        const int sign = us == WHITE ? 1 : -1;
        const int flip = us == WHITE ? 0 : 56;  // mirror squares for black
        const Bitboard ours = pos.pieces(us);
        const Bitboard mob_area = ~ours & ~pawn_att[them];
        const int their_king = pos.king_sq(them);
        const Bitboard king_zone = KingAttacks[their_king] | sq_bb(their_king);

        for (int pt = PAWN; pt <= KING; ++pt) {
            Bitboard b = pos.pieces(us, PieceType(pt));
            while (b) {
                int s = pop_lsb(b);
                add(Param::PST + pt * 64 + (s ^ flip), sign);
                phase += PHASE_WEIGHT[pt];

                if (pt == PAWN) {
                    if (!(PassedMask[us][s] & pawns[them])) add(Param::PASSED + rank_of(s ^ flip), sign);
                    if (!(AdjacentFiles[file_of(s)] & pawns[us])) add(Param::ISOLATED, sign);
                } else if (pt != KING) {
                    Bitboard att = pt == KNIGHT ? KnightAttacks[s]
                                 : pt == BISHOP ? bishop_attacks(s, occ)
                                 : pt == ROOK   ? rook_attacks(s, occ)
                                                : queen_attacks(s, occ);
                    const int mob_base[4] = {Param::MOB_N, Param::MOB_B, Param::MOB_R, Param::MOB_Q};
                    add(mob_base[pt - KNIGHT] + popcount(att & mob_area), sign);
                    add(Param::KING_ATTACK + (pt - KNIGHT), sign * popcount(att & king_zone));
                    if (pt == ROOK) {
                        Bitboard file = FileMask[file_of(s)];
                        if (!(file & (pawns[us] | pawns[them]))) add(Param::ROOK_OPEN, sign);
                        else if (!(file & pawns[us])) add(Param::ROOK_SEMI, sign);
                    }
                }
            }
        }
        for (int f = 0; f < 8; ++f) {
            int n = popcount(pawns[us] & FileMask[f]);
            if (n > 1) add(Param::DOUBLED, sign * (n - 1));
        }
        if (popcount(pos.pieces(us, BISHOP)) >= 2) add(Param::BISHOP_PAIR, sign);
        add(Param::KING_SHIELD, sign * popcount(ShieldMask[us][pos.king_sq(us)] & pawns[us]));
    }

    phase = std::min(phase, 24);
    if constexpr (TRACE) {
        trace->phase = phase;
        return 0;
    } else {
        int score = (mg * phase + eg * (24 - phase)) / 24;
        const int TEMPO = 10;
        return (pos.side_to_move() == WHITE ? score : -score) + TEMPO;
    }
}

}  // namespace

void init_eval() {
    for (int f = 0; f < 8; ++f) FileMask[f] = FILE_A << f;
    for (int f = 0; f < 8; ++f)
        AdjacentFiles[f] = (f > 0 ? FileMask[f - 1] : 0) | (f < 7 ? FileMask[f + 1] : 0);
    for (int s = 0; s < 64; ++s) {
        int f = file_of(s), r = rank_of(s);
        Bitboard files = FileMask[f] | AdjacentFiles[f];
        Bitboard ahead_w = r < 7 ? ~0ULL << (8 * (r + 1)) : 0;
        Bitboard ahead_b = r > 0 ? ~0ULL >> (8 * (8 - r)) : 0;
        PassedMask[WHITE][s] = files & ahead_w;
        PassedMask[BLACK][s] = files & ahead_b;
        // Shield: the two ranks in front of the king, on its file and the adjacent ones.
        Bitboard two_w = r < 6 ? (0xFFFFULL << (8 * (r + 1))) : r < 7 ? (0xFFULL << 56) : 0;
        Bitboard two_b = r > 1 ? (0xFFFFULL << (8 * (r - 2))) : r > 0 ? 0xFFULL : 0;
        ShieldMask[WHITE][s] = files & two_w;
        ShieldMask[BLACK][s] = files & two_b;
    }

    default_weights();
#if HAVE_TUNED_WEIGHTS
    std::memcpy(W_MG, TUNED_MG, sizeof(W_MG));
    std::memcpy(W_EG, TUNED_EG, sizeof(W_EG));
#endif
}

int evaluate(const Position& pos) {
    if (g_use_nnue) return nnue_evaluate(pos);
    return eval_impl<false>(pos, nullptr);
}

void eval_trace(const Position& pos, EvalTrace& trace) {
    std::memset(&trace, 0, sizeof(trace));
    eval_impl<true>(pos, &trace);
}
