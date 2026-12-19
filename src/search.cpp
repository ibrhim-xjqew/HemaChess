// Iterative deepening, PVS alpha-beta, quiescence search, transposition table,
// move ordering (TT move, MVV-LVA captures, killers, history).
#include "search.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <iostream>
#include <memory>
#include <random>
#include <sstream>
#include <thread>
#include "book.h"
#include "eval.h"
#include "movegen.h"
#include "personality.h"
#include "tt.h"

std::atomic<bool> g_stop{false};
int g_move_overhead = 30;
bool g_limit_strength = false;
int g_strength_elo = 1500;
int g_human_elo = 0;

namespace {

// Strength limit tuning (see calibration in docs/JOURNAL.md, step 9).
// HumanElo: chess.com blitz rating -> {search depth, temperature}, interpolated. Chosen so that Hema
// loses as many centipawns per move as real players of that rating (tools/human_level.py, step 12).
struct HumanLevel { int rating; double depth, temperature; };
constexpr HumanLevel HUMAN_LEVELS[] = {
    {200, 1, 250},  {400, 1, 140},  {450, 2, 160},  {550, 2, 120},    {800, 2, 73},  {850, 3, 82}, {950, 3, 67},
    {1150, 4, 58},  {1350, 5, 50},  {1650, 6, 43},  {1800, 6, 38},    {1850, 7, 44}, {2200, 7, 33}, {2300, 8, 26},
    {2650, 9, 16},  {2850, 10, 8},  {3000, 11, 0},
};
HumanLevel human_level() {
    const auto* hi = std::begin(HUMAN_LEVELS) + 1;
    while (hi != std::end(HUMAN_LEVELS) - 1 && hi->rating < g_human_elo) ++hi;
    const auto* lo = hi - 1;
    const double f = std::clamp(double(g_human_elo - lo->rating) / (hi->rating - lo->rating), 0.0, 1.0);
    return {g_human_elo, lo->depth + f * (hi->depth - lo->depth), lo->temperature + f * (hi->temperature - lo->temperature)};
}

int strength_depth() {
    if (g_human_elo) return int(human_level().depth + 1e-9);
    return std::clamp(1 + (g_strength_elo - 600) / 200, 1, 14);
}
// Softmax temperature in cp: how far below the best move a move can be and still get picked.
int strength_temperature() {
    if (g_human_elo) return int(human_level().temperature);
    return std::max(0, (2600 - g_strength_elo) / 24);
}

constexpr int INF = 32000;
constexpr int MATE_BOUND = MATE - MAX_PLY;
using Clock = std::chrono::steady_clock;

// Quiet-move history, kept between searches of the same game: [color][from][to].
int History[2][64][64];

// Late move reduction table [depth][move number]: grows with both, logarithmically.
int LMR[64][64];
struct LmrInit {
    LmrInit() {
        for (int d = 1; d < 64; ++d)
            for (int m = 1; m < 64; ++m)
                LMR[d][m] = int(0.75 + std::log(d) * std::log(m) / 2.25);
    }
} lmr_init;

void update_history(int& h, int bonus) {
    h += bonus - h * std::abs(bonus) / 16384;  // "gravity": stays within +-16384
}

// Move ordering buckets
constexpr int ORDER_ROOT = 1 << 26;
constexpr int ORDER_TT = 1 << 25;
constexpr int ORDER_CAPTURE = 1 << 22;
constexpr int ORDER_KILLER = 1 << 21;
constexpr int ORDER_UNDERPROMO = -(1 << 22);

struct Searcher {
    Position pos;
    SearchLimits limits;
    Clock::time_point start;
    int64_t soft_ms = 0, hard_ms = 0;  // 0 = no time limit
    uint64_t nodes = 0;
    bool stopped = false;
    Move root_best = NO_MOVE;          // best move of the last completed iteration

    Move pv[MAX_PLY + 1][MAX_PLY + 1];
    int pv_len[MAX_PLY + 1];
    Move killers[MAX_PLY + 1][2] = {};
    int evals[MAX_PLY + 2] = {};      // static eval per ply, for the "improving" flag

    int64_t elapsed() const {
        return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();
    }

    void check_limits() {
        if (g_stop.load(std::memory_order_relaxed)
            || (hard_ms && elapsed() >= hard_ms)
            || (limits.nodes && nodes >= limits.nodes))
            stopped = true;
    }

    int capture_score(Move m) const {
        PieceType victim = move_flag(m) == EP_CAPTURE ? PAWN : type_of(pos.piece_on(to_sq(m)));
        PieceType attacker = type_of(pos.piece_on(from_sq(m)));
        return victim * 16 - attacker;  // MVV-LVA
    }

    int score_move(Move m, Move tt_move, int ply) const {
        if (ply == 0 && m == root_best) return ORDER_ROOT;
        if (m == tt_move) return ORDER_TT;
        if (is_promo(m) && promo_type(m) != QUEEN) return ORDER_UNDERPROMO;
        if (is_capture(m) || is_promo(m))
            return ORDER_CAPTURE + (is_promo(m) ? 1000 : 0) + (is_capture(m) ? capture_score(m) : 0);
        if (m == killers[ply][0]) return ORDER_KILLER + 1;
        if (m == killers[ply][1]) return ORDER_KILLER;
        return History[pos.side_to_move()][from_sq(m)][to_sq(m)];
    }

    void order(MoveList& list, int* scores, Move tt_move, int ply) const {
        for (int i = 0; i < list.size; ++i) scores[i] = score_move(list.moves[i], tt_move, ply);
    }

    // Selection sort step: bring the best remaining move to index i.
    static void pick(MoveList& list, int* scores, int i) {
        int best = i;
        for (int j = i + 1; j < list.size; ++j)
            if (scores[j] > scores[best]) best = j;
        std::swap(list.moves[i], list.moves[best]);
        std::swap(scores[i], scores[best]);
    }

    // Contempt: a draw is slightly bad for the side that started the search (Hema).
    // Off when analysing (go infinite), so analysis scores stay neutral.
    int draw_score(int ply) const {
        if (!g_personality || limits.infinite) return 0;
        return (ply & 1) ? g_contempt : -g_contempt;
    }

    static bool tt_cutoff(const TTEntry* e, int score, int alpha, int beta) {
        return e->bound == BOUND_EXACT
            || (e->bound == BOUND_LOWER && score >= beta)
            || (e->bound == BOUND_UPPER && score <= alpha);
    }

    int qsearch(int alpha, int beta, int ply) {
        if ((++nodes & 2047) == 0) check_limits();
        if (stopped) return 0;
        if (pos.is_draw()) return draw_score(ply);
        if (ply >= MAX_PLY) return evaluate(pos);

        const bool pv_node = beta - alpha > 1;
        const TTEntry* tte = TT.probe(pos.key());
        if (tte && !pv_node) {
            int s = score_from_tt(tte->score, ply);
            if (tt_cutoff(tte, s, alpha, beta)) return s;
        }

        const bool in_check = pos.in_check();
        const int alpha_orig = alpha;
        int best = -INF;
        if (!in_check) {  // stand pat: we may decline all captures
            best = evaluate(pos);
            if (best >= beta) return best;
            alpha = std::max(alpha, best);
        }

        // Out of check: captures and queen promotions. In check: all evasions.
        MoveList list;
        if (in_check) generate_legal(pos, list);
        else generate_captures(pos, list);
        if (in_check && list.size == 0) return -MATE + ply;

        int scores[256];
        order(list, scores, tte ? tte->move : NO_MOVE, ply);
        Move best_move = NO_MOVE;
        for (int i = 0; i < list.size; ++i) {
            pick(list, scores, i);
            Move m = list.moves[i];
            // Skip captures that lose material (static exchange), unless escaping check.
            if (!in_check && !is_promo(m) && see(pos, m) < 0) continue;

            pos.make_move(m);
            int score = -qsearch(-beta, -alpha, ply + 1);
            pos.unmake_move(m);
            if (stopped) return 0;

            if (score > best) {
                best = score;
                if (score > alpha) {
                    alpha = score;
                    best_move = m;
                    if (score >= beta) break;
                }
            }
        }

        Bound bound = best >= beta ? BOUND_LOWER : best > alpha_orig ? BOUND_EXACT : BOUND_UPPER;
        TT.store(pos.key(), best_move, score_to_tt(best, ply), 0, bound);
        return best;
    }

    int negamax(int depth, int alpha, int beta, int ply, bool allow_null = true) {
        pv_len[ply] = ply;
        const bool in_check = pos.in_check();
        if (in_check) ++depth;  // check extension
        if (depth <= 0) return qsearch(alpha, beta, ply);

        if ((++nodes & 2047) == 0) check_limits();
        if (stopped) return 0;

        const bool pv_node = beta - alpha > 1;
        if (ply > 0) {
            if (pos.is_draw()) return draw_score(ply);
            if (ply >= MAX_PLY) return evaluate(pos);
            // Mate distance pruning
            alpha = std::max(alpha, -MATE + ply);
            beta = std::min(beta, MATE - ply - 1);
            if (alpha >= beta) return alpha;
        }

        // Transposition table: reuse an earlier result (not in PV nodes, to keep the PV intact).
        const TTEntry* tte = TT.probe(pos.key());
        const Move tt_move = tte ? tte->move : NO_MOVE;
        if (tte && !pv_node && tte->depth >= depth) {
            int s = score_from_tt(tte->score, ply);
            if (tt_cutoff(tte, s, alpha, beta)) return s;
        }

        const Color us = pos.side_to_move();
        const int static_eval = in_check ? -INF : evaluate(pos);
        evals[ply] = static_eval;
        // Is our position better than two plies ago? Then prune less aggressively.
        const bool improving = !in_check && ply >= 2 && static_eval > evals[ply - 2];

        if (!pv_node && !in_check && ply > 0 && std::abs(beta) < MATE_BOUND) {
            // Reverse futility pruning: far above beta at low depth, assume it holds.
            if (depth <= 7 && static_eval - 80 * (depth - improving) >= beta) return static_eval;
            // Razoring: far below alpha, check with quiescence only.
            if (depth <= 2 && static_eval + 250 * depth < alpha) {
                int s = qsearch(alpha, alpha + 1, ply);
                if (s <= alpha) return s;
            }
        }

        // Null move pruning: give the opponent a free move. If we still beat beta with a
        // reduced search, this node is almost certainly a cutoff. Skipped in pawn endings
        // (zugzwang), in check, and twice in a row.
        if (!pv_node && !in_check && allow_null && ply > 0 && depth >= 3
            && static_eval >= beta && pos.has_non_pawn_material(us)) {
            int r = 3 + depth / 4 + std::min((static_eval - beta) / 200, 3);
            pos.make_null_move();
            int score = -negamax(depth - 1 - r, -beta, -beta + 1, ply + 1, false);
            pos.unmake_null_move();
            if (stopped) return 0;
            if (score >= beta) return score >= MATE_BOUND ? beta : score;
        }

        // Internal iterative reduction: no TT move means poor ordering here; search shallower.
        if (depth >= 4 && tt_move == NO_MOVE) --depth;

        MoveList list;
        generate_legal(pos, list);
        if (list.size == 0) return in_check ? -MATE + ply : draw_score(ply);

        int scores[256];
        order(list, scores, tt_move, ply);
        const int alpha_orig = alpha;
        int best = -INF;
        Move best_move = NO_MOVE;
        Move quiets[256];
        int num_quiets = 0;

        for (int i = 0; i < list.size; ++i) {
            pick(list, scores, i);
            Move m = list.moves[i];
            const bool quiet = !is_capture(m) && !is_promo(m);
            const int hist = quiet ? History[us][from_sq(m)][to_sq(m)] : 0;

            // Shallow-depth pruning of hopeless moves (never the first move, never in check).
            const bool can_prune = !pv_node && !in_check && best > -MATE_BOUND && ply > 0;
            if (can_prune && quiet && depth <= 8
                && num_quiets >= (3 + depth * depth) / (improving ? 1 : 2)) {  // late move pruning
                quiets[num_quiets++] = m;
                continue;
            }
            if (can_prune && depth <= 6
                && see(pos, m) < (quiet ? -30 * depth * depth : -100 * depth))  // SEE pruning
                continue;

            pos.make_move(m);
            const bool gives_check = pos.in_check();
            // Futility pruning: a quiet move can't lift a hopeless static eval above alpha.
            if (can_prune && quiet && !gives_check && depth <= 6
                && static_eval + 100 + 100 * depth <= alpha) {
                pos.unmake_move(m);
                quiets[num_quiets++] = m;
                continue;
            }
            const int new_depth = depth - 1;
            int score;
            if (i == 0) {
                score = -negamax(new_depth, -beta, -alpha, ply + 1);
            } else {
                // Late move reductions: quiet moves ordered late are probably bad,
                // so search them shallower first.
                int r = 0;
                if (depth >= 3 && i >= (pv_node ? 3 : 2) && quiet && !in_check && !gives_check) {
                    r = LMR[std::min(depth, 63)][std::min(i, 63)];
                    if (pv_node) --r;
                    if (m == killers[ply][0] || m == killers[ply][1]) --r;
                    r -= hist / 8192;  // good history: reduce less, bad: more
                    r = std::clamp(r, 0, new_depth - 1);
                }
                // PVS: prove the move is worse with a null window...
                score = -negamax(new_depth - r, -alpha - 1, -alpha, ply + 1);
                if (r > 0 && score > alpha)  // ...the reduced search was wrong: full depth
                    score = -negamax(new_depth, -alpha - 1, -alpha, ply + 1);
                if (score > alpha && score < beta)  // ...it might be the new best: full window
                    score = -negamax(new_depth, -beta, -alpha, ply + 1);
            }
            pos.unmake_move(m);
            if (stopped) return 0;

            if (score > best) {
                best = score;
                if (score > alpha) {
                    alpha = score;
                    best_move = m;
                    pv[ply][ply] = m;
                    for (int j = ply + 1; j < pv_len[ply + 1]; ++j) pv[ply][j] = pv[ply + 1][j];
                    pv_len[ply] = pv_len[ply + 1];

                    if (score >= beta) {
                        if (quiet) {  // remember quiet moves that refute the opponent's play
                            if (killers[ply][0] != m) {
                                killers[ply][1] = killers[ply][0];
                                killers[ply][0] = m;
                            }
                            int bonus = std::min(depth * depth, 1200);
                            update_history(History[us][from_sq(m)][to_sq(m)], bonus);
                            for (int q = 0; q < num_quiets; ++q)  // and punish the ones that didn't
                                update_history(History[us][from_sq(quiets[q])][to_sq(quiets[q])], -bonus);
                        }
                        break;
                    }
                }
            }
            if (quiet) quiets[num_quiets++] = m;
        }

        Bound bound = best >= beta ? BOUND_LOWER : best > alpha_orig ? BOUND_EXACT : BOUND_UPPER;
        TT.store(pos.key(), best_move, score_to_tt(best, ply), depth, bound);
        return best;
    }

    // Does the opponent have exactly one good reply to our move m? "Good" = within 100 cp
    // of their best, which is about -m_score. Checked with shallow null-window searches.
    bool is_trap(Move m, int m_score, int depth) {
        pos.make_move(m);
        MoveList replies;
        generate_legal(pos, replies);
        int good = 0;
        if (replies.size >= 3) {
            const int target = -m_score - 100;  // opponent's view
            int scores[256];
            const TTEntry* tte = TT.probe(pos.key());
            order(replies, scores, tte ? tte->move : NO_MOVE, 1);
            for (int i = 0; i < replies.size && good < 2; ++i) {
                pick(replies, scores, i);
                pos.make_move(replies.moves[i]);
                int s = -negamax(std::max(1, depth - 3), -target, -target + 1, 2);
                pos.unmake_move(replies.moves[i]);
                if (stopped) break;
                if (s >= target) ++good;
            }
        }
        pos.unmake_move(m);
        return !stopped && replies.size >= 3 && good == 1;
    }

    // Personality: among root moves scoring within spice_margin() of the best, play the
    // spiciest. Each candidate is verified with a null-window search at the same depth.
    Move choose_spicy(const MoveList& root, Move best, int best_score, int depth) {
        struct Cand { Move m; int spice; int score; };
        std::vector<Cand> cands;
        int best_spice = 0;
        for (int i = 0; i < root.size; ++i) {
            Move m = root.moves[i];
            int sp = spice_static(pos, m);
            if (m == best) best_spice = sp;
            else if (sp >= spice_min()) cands.push_back({m, sp, 0});
        }
        std::sort(cands.begin(), cands.end(), [](const Cand& a, const Cand& b) { return a.spice > b.spice; });
        if (cands.size() > 6) cands.resize(6);

        const int threshold = spice_threshold(best_score);
        std::vector<Cand> ok;
        for (Cand& c : cands) {
            if (c.spice < best_spice + spice_min()) break;  // sorted: nothing spicier left
            pos.make_move(c.m);
            int s = -negamax(depth - 1, -threshold, -threshold + 1, 1);
            pos.unmake_move(c.m);
            if (stopped) break;
            if (s >= threshold) ok.push_back({c.m, c.spice, s});
        }
        // Traps: one good reply for the opponent.
        if (!stopped && is_trap(best, best_score, depth)) best_spice += SPICE_TRAP;
        for (Cand& c : ok) {
            if (stopped) break;
            if (is_trap(c.m, c.score, depth)) c.spice += SPICE_TRAP;
        }

        Move choice = best;
        int choice_spice = best_spice + spice_min() - 1;  // must clearly beat the best move's own spice
        for (const Cand& c : ok)
            if (c.spice > choice_spice) choice = c.m, choice_spice = c.spice;
        if (choice != best) {
            std::cout << "info string spice " << move_to_uci(choice) << " (spice " << choice_spice
                      << ") over " << move_to_uci(best) << " (spice " << best_spice << ")" << std::endl;
        }
        return choice;
    }

    // Strength limit: score every root move with a search one ply shallower, then pick one at
    // random with weight exp((score - best) / T). Spicy moves get a small bonus, so a weakened
    // Hema still prefers fun mistakes (sacrifices, attacks) over dull ones.
    Move weak_choice(const MoveList& root, Move best, int best_score, int depth) {
        const int T = strength_temperature();
        if (T <= 0) return best;
        // Every move (the best one too) is scored at the same depth, so they compare fairly.
        const int floor = best_score - 4 * T - 150;
        std::vector<std::pair<Move, double>> scored;
        double top = -INF;
        for (int i = 0; i < root.size; ++i) {
            Move m = root.moves[i];
            pos.make_move(m);
            int s = -negamax(std::max(0, depth - 1), -INF, -floor, 1);
            pos.unmake_move(m);
            if (stopped) break;
            if (s <= floor) continue;
            const double util = s + spice_static(pos, m) * spice_level() / 400.0;
            scored.push_back({m, util});
            top = std::max(top, util);
        }
        std::vector<std::pair<Move, double>> cand;
        double total = 0;
        for (auto& [m, util] : scored) {
            const double w = std::exp((util - top) / T);
            cand.push_back({m, w});
            total += w;
        }
        if (cand.empty()) return best;
        static std::mt19937 rng(std::random_device{}());
        double r = std::uniform_real_distribution<double>(0, total)(rng);
        for (auto& [m, w] : cand) {
            if ((r -= w) <= 0) return m;
        }
        return cand.back().first;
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

void clear_search_state() {
    TT.clear();
    std::memset(History, 0, sizeof(History));
}

SearchResult search(Position pos, const SearchLimits& limits, bool verbose, bool print_best) {
    auto s = std::make_unique<Searcher>();  // large PV table: keep off the stack
    s->pos = pos;
    s->limits = limits;
    s->start = Clock::now();
    s->setup_time();

    SearchResult result;

    // Opening book (not when analysing or searching to a fixed depth).
    if (g_own_book && !limits.infinite && limits.depth == 0) {
        Move bm = book_move(pos);
        if (bm != NO_MOVE) {
            result.best = bm;
            if (print_best) {
                std::cout << "info string book move\n"
                          << "bestmove " << move_to_uci(bm) << std::endl;
            }
            return result;
        }
    }

    MoveList root;
    generate_legal(s->pos, root);
    if (root.size) result.best = root.moves[0];

    int max_depth = limits.depth > 0 ? std::min(limits.depth, MAX_PLY - 1) : MAX_PLY - 1;
    const bool weak = g_limit_strength && !limits.infinite && limits.depth == 0;
    if (weak) max_depth = std::min(max_depth, strength_depth());
    // With one legal move there is nothing to think about (unless analysing).
    if (root.size == 1 && s->hard_ms) max_depth = 1;

    for (int depth = 1; depth <= max_depth && root.size; ++depth) {
        // Aspiration window: expect a score near the last one; widen and retry if outside.
        int score;
        int delta = 25;
        int alpha = -INF, beta = INF;
        if (depth >= 5 && std::abs(result.score) < MATE_BOUND) {
            alpha = std::max(-INF, result.score - delta);
            beta = std::min(INF, result.score + delta);
        }
        while (true) {
            score = s->negamax(depth, alpha, beta, 0);
            if (s->stopped) break;
            if (score <= alpha) {
                beta = (alpha + beta) / 2;
                alpha = std::max(-INF, score - delta);
            } else if (score >= beta) {
                beta = std::min(INF, score + delta);
            } else {
                break;
            }
            delta += delta;
            if (delta > 1000) alpha = -INF, beta = INF;
        }
        if (s->stopped) break;

        s->root_best = s->pv[0][0];
        result = {s->pv[0][0], score, depth, s->nodes};

        if (verbose) {
            int64_t ms = s->elapsed();
            std::ostringstream info;
            info << "info depth " << depth << " score " << score_str(score) << " nodes " << s->nodes
                 << " nps " << s->nodes * 1000 / std::max<int64_t>(ms, 1) << " hashfull " << TT.hashfull()
                 << " time " << ms << " pv";
            for (int i = 0; i < s->pv_len[0]; ++i) info << " " << move_to_uci(s->pv[0][i]);
            std::cout << info.str() << std::endl;
        }

        // Don't start an iteration we probably can't finish.
        if (s->soft_ms && s->elapsed() >= s->soft_ms / 2) break;
        if (std::abs(score) >= MATE_BOUND && s->hard_ms && depth > 4) break;
    }

    // Personality pass: may swap the best move for a spicier one that is nearly as good.
    // Gets a bit of extra time (or nodes); skipped when analysing, at fixed depth, near mates.
    if (weak && root.size > 1 && std::abs(result.score) < MATE_BOUND && !g_stop.load()) {
        s->stopped = false;
        if (s->hard_ms) s->hard_ms = std::max(s->hard_ms, s->elapsed() + s->soft_ms);
        result.best = s->weak_choice(root, result.best, result.score, result.depth);
    } else if (!weak && g_personality && !limits.infinite && limits.depth == 0 && root.size > 1 && result.depth >= 5
        && std::abs(result.score) < MATE_BOUND && !g_stop.load()) {
        s->stopped = false;
        if (s->hard_ms) s->hard_ms = std::min(s->hard_ms, std::max(s->soft_ms, s->elapsed() * 4 / 3));
        if (limits.nodes) s->limits.nodes = s->nodes + s->nodes / 3;
        result.best = s->choose_spicy(root, result.best, result.score, result.depth);
    }

    // "go infinite" must not answer until told to stop.
    while (limits.infinite && !g_stop.load()) std::this_thread::sleep_for(std::chrono::milliseconds(5));

    result.nodes = s->nodes;
    if (print_best) std::cout << "bestmove " << move_to_uci(result.best) << std::endl;
    return result;
}
