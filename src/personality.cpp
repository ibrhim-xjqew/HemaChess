// Hema's personality: what makes a move "spicy". The search (search.cpp, choose_spicy)
// only lets a spicy move replace the best one if it scores within g_spice_margin of it.
#include "personality.h"
#include <cstdlib>
#include <algorithm>

bool g_personality = true;
int g_spice_level = 25;
int g_opponent_elo = 0;
int g_contempt = 20;

namespace {

constexpr int VALUE[6] = {100, 320, 330, 500, 950, 20000};

Bitboard attacks_of(PieceType pt, Color c, int s, Bitboard occ) {
    switch (pt) {
        case PAWN: return PawnAttacks[c][s];
        case KNIGHT: return KnightAttacks[s];
        case BISHOP: return bishop_attacks(s, occ);
        case ROOK: return rook_attacks(s, occ);
        case QUEEN: return queen_attacks(s, occ);
        default: return KingAttacks[s];
    }
}

int distance(int a, int b) {
    return std::max(std::abs(file_of(a) - file_of(b)), std::abs(rank_of(a) - rank_of(b)));
}

}  // namespace

int spice_level() {
    if (g_opponent_elo <= 0) return g_spice_level;
    return std::clamp(100 - (g_opponent_elo - 1000) * 75 / 1600, 25, 100);
}

int spice_margin() { return 30 + (spice_level() - 25) * 120 / 75; }

int spice_min() { return 80 - (spice_level() - 25) * 40 / 75; }

int spice_threshold(int best_score) {
    // Allowed to be spice_margin() worse than the best, but never to choose a score below
    // -100 (when already worse than that: at most 30 cp worse).
    return std::max(best_score - spice_margin(), std::min(best_score - 30, -100));
}

int see(const Position& pos, Move m) {
    const int flag = move_flag(m);
    if (flag == KING_CASTLE || flag == QUEEN_CASTLE) return 0;
    const int from = from_sq(m), to = to_sq(m);
    PieceType on_square = type_of(pos.piece_on(from));  // the piece that can be captured next
    Color side = ~color_of(pos.piece_on(from));          // side to capture next

    int gain[40];
    int d = 0;
    gain[0] = flag == EP_CAPTURE ? VALUE[PAWN]
            : pos.piece_on(to) != NO_PIECE ? VALUE[type_of(pos.piece_on(to))] : 0;
    Bitboard occ = pos.occupied() ^ sq_bb(from);
    if (flag == EP_CAPTURE) occ ^= sq_bb(to + (side == WHITE ? 8 : -8));
    if (is_promo(m)) {
        gain[0] += VALUE[promo_type(m)] - VALUE[PAWN];
        on_square = promo_type(m);
    }

    const Bitboard diag = pos.pieces(WHITE, BISHOP) | pos.pieces(BLACK, BISHOP)
                        | pos.pieces(WHITE, QUEEN) | pos.pieces(BLACK, QUEEN);
    const Bitboard ortho = pos.pieces(WHITE, ROOK) | pos.pieces(BLACK, ROOK)
                         | pos.pieces(WHITE, QUEEN) | pos.pieces(BLACK, QUEEN);
    Bitboard attackers = pos.attackers_to(to, occ) & occ;

    while (d < 38) {
        Bitboard mine = attackers & pos.pieces(side);
        if (!mine) break;
        PieceType pt = PAWN;
        while (!(mine & pos.pieces(side, pt))) pt = PieceType(pt + 1);
        // The king may only capture if nothing defends the square any more.
        if (pt == KING && (attackers & pos.pieces(~side) & ~sq_bb(to))) break;
        ++d;
        gain[d] = VALUE[on_square] - gain[d - 1];
        occ ^= sq_bb(lsb(mine & pos.pieces(side, pt)));
        attackers |= (bishop_attacks(to, occ) & diag) | (rook_attacks(to, occ) & ortho);
        attackers &= occ;
        on_square = pt;
        side = ~side;
    }
    for (; d > 0; --d) gain[d - 1] = -std::max(-gain[d - 1], gain[d]);
    return gain[0];
}

int spice_static(Position& pos, Move m) {
    const Color us = pos.side_to_move(), them = ~us;
    const int from = from_sq(m), to = to_sq(m);
    const PieceType pt = is_promo(m) ? promo_type(m) : type_of(pos.piece_on(from));
    const int their_king = pos.king_sq(them);
    const Piece victim = pos.piece_on(to);
    int spice = 0;

    // Sacrifice: material we give up if the opponent takes everything on offer.
    const int s = see(pos, m);
    if (s < 0) spice += std::min(-s, 900) / 2;

    // Trades are dull: an even exchange, especially of queens.
    if (victim != NO_PIECE && s == 0 && type_of(victim) == pt && pt != PAWN)
        spice -= pt == QUEEN ? 50 : 20;

    pos.make_move(m);
    const bool check = pos.in_check();
    const Bitboard occ = pos.occupied();
    const Bitboard zone = KingAttacks[their_king] | sq_bb(their_king);
    const int zone_hits = popcount(attacks_of(pt, us, to, occ) & zone);
    pos.unmake_move(m);

    if (check) spice += 40;
    spice += 12 * zone_hits;
    if (pt != KING && pt != PAWN && distance(to, their_king) <= 2 && distance(from, their_king) > 2)
        spice += 15;  // a piece joins the attack

    // Pawn storm: pushing a pawn toward the enemy king on its wing.
    if (pt == PAWN && victim == NO_PIECE && std::abs(file_of(to) - file_of(their_king)) <= 1
        && distance(to, their_king) < distance(from, their_king))
        spice += 15;

    // Retreats toward our own side are not very spicy.
    const int forward = us == WHITE ? rank_of(to) - rank_of(from) : rank_of(from) - rank_of(to);
    if (victim == NO_PIECE && forward < 0 && !check) spice -= 10;

    return spice;
}
