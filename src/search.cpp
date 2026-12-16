// Iterative deepening, PVS alpha-beta, quiescence search.
#include "search.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <memory>
#include <sstream>
#include <thread>
#include "eval.h"
#include "movegen.h"

std::atomic<bool> g_stop{false};
int g_move_overhead = 30;

namespace {

constexpr int INF = 32000;
constexpr int MATE_BOUND = MATE - MAX_PLY;
using Clock = std::chrono::steady_clock;

struct Searcher {
    Position pos;
    SearchLimits limits;
    Clock::time_point start;
    int64_t soft_ms = 0, hard_ms = 0;  // 0 = no time limit
    uint64_t nodes = 0;
    bool stopped = false;
    Move root_best = NO_MOVE;          // best move of the last completed iteration, ordered first

    Move pv[MAX_PLY + 1][MAX_PLY + 1];
    int pv_len[MAX_PLY + 1];

    int64_t elapsed() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
    }

    void check_limits() {
        if (g_stop.load(std::memory_order_relaxed)
            || (hard_ms && elapsed() >= hard_ms)
            || (limits.nodes && nodes >= limits.nodes))
            stopped = true;
    }

    // Higher = searched earlier. Captures by MVV-LVA, queen promotions first.
    int score_move(Move m) const {
        if (m == root_best) return 1 << 20;
        int s = 0;
        if (is_capture(m)) {
            PieceType victim = move_flag(m) == EP_CAPTURE ? PAWN : type_of(pos.piece_on(to_sq(m)));
            PieceType attacker = type_of(pos.piece_on(from_sq(m)));
            s += 10000 + victim * 10 - attacker;
        }
        if (is_promo(m)) s += promo_type(m) == QUEEN ? 20000 : -1000;
        return s;
    }

    void order(MoveList& list, int* scores) const {
        for (int i = 0; i < list.size; ++i) scores[i] = score_move(list.moves[i]);
    }

    // Selection sort step: bring the best remaining move to index i.
    static void pick(MoveList& list, int* scores, int i) {
        int best = i;
        for (int j = i + 1; j < list.size; ++j)
            if (scores[j] > scores[best]) best = j;
        std::swap(list.moves[i], list.moves[best]);
        std::swap(scores[i], scores[best]);
    }

    int qsearch(int alpha, int beta, int ply) {
        if ((++nodes & 2047) == 0) check_limits();
        if (stopped) return 0;
        if (pos.is_draw()) return 0;
        if (ply >= MAX_PLY) return evaluate(pos);

        const bool in_check = pos.in_check();
        int best = -INF;
        if (!in_check) {  // stand pat: we may decline all captures
            best = evaluate(pos);
            if (best >= beta) return best;
            alpha = std::max(alpha, best);
        }

        MoveList list;
        generate_legal(pos, list);
        if (in_check && list.size == 0) return -MATE + ply;

        int scores[256];
        order(list, scores);
        for (int i = 0; i < list.size; ++i) {
            pick(list, scores, i);
            Move m = list.moves[i];
            // Out of check: only captures and queen promotions. In check: all evasions.
            if (!in_check && !is_capture(m) && !(is_promo(m) && promo_type(m) == QUEEN)) continue;

            pos.make_move(m);
            int score = -qsearch(-beta, -alpha, ply + 1);
            pos.unmake_move(m);
            if (stopped) return 0;

            if (score > best) {
                best = score;
                if (score > alpha) {
                    alpha = score;
                    if (score >= beta) break;
                }
            }
        }
        return best;
    }

    int negamax(int depth, int alpha, int beta, int ply) {
        pv_len[ply] = ply;
        const bool in_check = pos.in_check();
        if (in_check) ++depth;  // check extension
        if (depth <= 0) return qsearch(alpha, beta, ply);

        if ((++nodes & 2047) == 0) check_limits();
        if (stopped) return 0;

        if (ply > 0) {
            if (pos.is_draw()) return 0;
            if (ply >= MAX_PLY) return evaluate(pos);
            // Mate distance pruning
            alpha = std::max(alpha, -MATE + ply);
            beta = std::min(beta, MATE - ply - 1);
            if (alpha >= beta) return alpha;
        }

        MoveList list;
        generate_legal(pos, list);
        if (list.size == 0) return in_check ? -MATE + ply : 0;

        int scores[256];
        order(list, scores);
        int best = -INF;
        for (int i = 0; i < list.size; ++i) {
            pick(list, scores, i);
            Move m = list.moves[i];

            pos.make_move(m);
            int score;
            if (i == 0) {
                score = -negamax(depth - 1, -beta, -alpha, ply + 1);
            } else {  // PVS: prove the move is worse with a null window, re-search if not
                score = -negamax(depth - 1, -alpha - 1, -alpha, ply + 1);
                if (score > alpha && score < beta)
                    score = -negamax(depth - 1, -beta, -alpha, ply + 1);
            }
            pos.unmake_move(m);
            if (stopped) return 0;

            if (score > best) {
                best = score;
                if (score > alpha) {
                    alpha = score;
                    pv[ply][ply] = m;
                    for (int j = ply + 1; j < pv_len[ply + 1]; ++j) pv[ply][j] = pv[ply + 1][j];
                    pv_len[ply] = pv_len[ply + 1];
                    if (score >= beta) break;
                }
            }
        }
        return best;
    }

    void setup_time() {
        Color us = pos.side_to_move();
        if (limits.movetime >= 0) {
            soft_ms = hard_ms = std::max<int64_t>(1, limits.movetime - g_move_overhead);
        } else if (limits.time[us] >= 0 && !limits.infinite) {
            int64_t left = std::max<int64_t>(1, limits.time[us] - g_move_overhead);
            int mtg = limits.movestogo > 0 ? std::min(limits.movestogo, 40) : 30;
            soft_ms = left / mtg + limits.inc[us] * 3 / 4;
            hard_ms = std::min(left * 2 / 5, soft_ms * 3);
            soft_ms = std::max<int64_t>(1, std::min(soft_ms, hard_ms));
            hard_ms = std::max<int64_t>(1, hard_ms);
        }
    }
};

std::string score_str(int score) {
    if (std::abs(score) >= MATE_BOUND) {
        int moves = score > 0 ? (MATE - score + 1) / 2 : -(MATE + score) / 2;
        return "mate " + std::to_string(moves);
    }
    return "cp " + std::to_string(score);
}

}  // namespace

SearchResult search(Position pos, const SearchLimits& limits, bool verbose, bool print_best) {
    auto s = std::make_unique<Searcher>();  // large PV table: keep off the stack
    s->pos = pos;
    s->limits = limits;
    s->start = Clock::now();
    s->setup_time();

    SearchResult result;
    MoveList root;
    generate_legal(s->pos, root);
    if (root.size) result.best = root.moves[0];

    int max_depth = limits.depth > 0 ? std::min(limits.depth, MAX_PLY - 1) : MAX_PLY - 1;
    // With one legal move there is nothing to think about (unless analysing).
    if (root.size == 1 && s->hard_ms) max_depth = 1;

    for (int depth = 1; depth <= max_depth && root.size; ++depth) {
        int score = s->negamax(depth, -INF, INF, 0);
        if (s->stopped) break;

        s->root_best = s->pv[0][0];
        result = {s->pv[0][0], score, depth, s->nodes};

        if (verbose) {
            int64_t ms = s->elapsed();
            std::ostringstream info;
            info << "info depth " << depth << " score " << score_str(score) << " nodes " << s->nodes
                 << " nps " << s->nodes * 1000 / std::max<int64_t>(ms, 1) << " time " << ms << " pv";
            for (int i = 0; i < s->pv_len[0]; ++i) info << " " << move_to_uci(s->pv[0][i]);
            std::cout << info.str() << std::endl;
        }

        // Don't start an iteration we probably can't finish.
        if (s->soft_ms && s->elapsed() >= s->soft_ms / 2) break;
        if (std::abs(score) >= MATE_BOUND && s->hard_ms && depth > 4) break;
    }

    // "go infinite" must not answer until told to stop.
    while (limits.infinite && !g_stop.load()) std::this_thread::sleep_for(std::chrono::milliseconds(5));

    result.nodes = s->nodes;
    if (print_best) std::cout << "bestmove " << move_to_uci(result.best) << std::endl;
    return result;
}
