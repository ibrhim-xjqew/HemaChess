#include "movegen.h"

namespace {

void add_pawn_move(MoveList& list, int from, int to, bool capture) {
    if (rank_of(to) == 7 || rank_of(to) == 0) {
        int base = capture ? PROMO_CAPTURE : PROMO;
        for (int k = 3; k >= 0; --k) list.add(make_move(from, to, base + k));  // Q, R, B, N
    } else {
        list.add(make_move(from, to, capture ? CAPTURE : QUIET));
    }
}

void add_targets(MoveList& list, int from, Bitboard targets, Bitboard enemies) {
    while (targets) {
        int to = pop_lsb(targets);
        list.add(make_move(from, to, (enemies & sq_bb(to)) ? CAPTURE : QUIET));
    }
}

}  // namespace

void generate_legal(const Position& pos, MoveList& list) {
    const Color us = pos.side_to_move(), them = ~us;
    const Bitboard ours = pos.pieces(us), theirs = pos.pieces(them);
    const Bitboard occ = ours | theirs;
    const int ksq = pos.king_sq(us);
    const Bitboard their_rq = pos.pieces(them, ROOK) | pos.pieces(them, QUEEN);
    const Bitboard their_bq = pos.pieces(them, BISHOP) | pos.pieces(them, QUEEN);

    const Bitboard checkers = pos.attackers_to(ksq, occ) & theirs;

    // King: remove it from occupancy so it can't "hide" behind itself on a slider's ray.
    const Bitboard occ_noking = occ ^ sq_bb(ksq);
    Bitboard kt = KingAttacks[ksq] & ~ours;
    while (kt) {
        int to = pop_lsb(kt);
        if (!pos.is_attacked(to, them, occ_noking))
            list.add(make_move(ksq, to, (theirs & sq_bb(to)) ? CAPTURE : QUIET));
    }

    const int num_checkers = popcount(checkers);
    if (num_checkers > 1) return;  // double check: only king moves

    // In check: other pieces must capture the checker or block.
    const Bitboard checkmask = num_checkers ? (Between[ksq][lsb(checkers)] | checkers) : ~0ULL;

    // Pinned pieces: exactly one piece (ours) between king and an enemy slider.
    Bitboard pinned = 0;
    Bitboard snipers = (rook_attacks(ksq, theirs) & their_rq) | (bishop_attacks(ksq, theirs) & their_bq);
    while (snipers) {
        int s = pop_lsb(snipers);
        Bitboard b = Between[ksq][s] & occ;
        if (popcount(b) == 1 && (b & ours)) pinned |= b;
    }
    auto allowed = [&](int from) {
        return (pinned & sq_bb(from)) ? (checkmask & Line[ksq][from]) : checkmask;
    };

    // Knights (a pinned knight can never move)
    Bitboard knights = pos.pieces(us, KNIGHT) & ~pinned;
    while (knights) {
        int from = pop_lsb(knights);
        add_targets(list, from, KnightAttacks[from] & ~ours & checkmask, theirs);
    }

    // Sliders
    Bitboard diag = pos.pieces(us, BISHOP) | pos.pieces(us, QUEEN);
    while (diag) {
        int from = pop_lsb(diag);
        add_targets(list, from, bishop_attacks(from, occ) & ~ours & allowed(from), theirs);
    }
    Bitboard orth = pos.pieces(us, ROOK) | pos.pieces(us, QUEEN);
    while (orth) {
        int from = pop_lsb(orth);
        add_targets(list, from, rook_attacks(from, occ) & ~ours & allowed(from), theirs);
    }

    // Pawns
    const int up = us == WHITE ? 8 : -8;
    const Bitboard start_rank = us == WHITE ? RANK_2 : RANK_7;
    const int ep = pos.ep_square();
    Bitboard pawns = pos.pieces(us, PAWN);
    while (pawns) {
        int from = pop_lsb(pawns);
        Bitboard al = allowed(from);

        int to = from + up;
        if (!(occ & sq_bb(to))) {
            if (al & sq_bb(to)) add_pawn_move(list, from, to, false);
            int to2 = to + up;
            if ((sq_bb(from) & start_rank) && !(occ & sq_bb(to2)) && (al & sq_bb(to2)))
                list.add(make_move(from, to2, DOUBLE_PUSH));
        }

        Bitboard caps = PawnAttacks[us][from] & theirs & al;
        while (caps) add_pawn_move(list, from, pop_lsb(caps), true);

        // En passant: rare, so just test the resulting position for any attack on the king.
        if (ep != NO_SQ && (PawnAttacks[us][from] & sq_bb(ep))) {
            int cap = ep - up;
            Bitboard occ2 = (occ ^ sq_bb(from) ^ sq_bb(cap)) | sq_bb(ep);
            Bitboard att = (rook_attacks(ksq, occ2) & their_rq)
                         | (bishop_attacks(ksq, occ2) & their_bq)
                         | (KnightAttacks[ksq] & pos.pieces(them, KNIGHT))
                         | (PawnAttacks[us][ksq] & pos.pieces(them, PAWN) & ~sq_bb(cap));
            if (!att) list.add(make_move(from, ep, EP_CAPTURE));
        }
    }

    // Castling: not in check, path empty, king doesn't cross an attacked square.
    if (!num_checkers) {
        const int cr = pos.castling();
        const int k = us == WHITE ? E1 : E8;
        const int ks = us == WHITE ? WK : BK, qs = us == WHITE ? WQ : BQ;
        if ((cr & ks) && !(occ & (sq_bb(k + 1) | sq_bb(k + 2)))
            && !pos.is_attacked(k + 1, them, occ) && !pos.is_attacked(k + 2, them, occ))
            list.add(make_move(k, k + 2, KING_CASTLE));
        if ((cr & qs) && !(occ & (sq_bb(k - 1) | sq_bb(k - 2) | sq_bb(k - 3)))
            && !pos.is_attacked(k - 1, them, occ) && !pos.is_attacked(k - 2, them, occ))
            list.add(make_move(k, k - 2, QUEEN_CASTLE));
    }
}

Move parse_uci_move(const Position& pos, const std::string& s) {
    MoveList list;
    generate_legal(pos, list);
    for (Move m : list)
        if (move_to_uci(m) == s) return m;
    return NO_MOVE;
}
