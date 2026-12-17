// NNUE training data: Hema plays itself at a fixed node count and writes quiet positions with
// the search score and the final game result.  hemachess gen <out file> <games> [nodes] [seed]
// Output lines: "<fen>;<score, cp, white's view>;<result: 1 / 0.5 / 0 for white>"
#include <cstdio>
#include <random>
#include <string>
#include <vector>
#include "book.h"
#include "movegen.h"
#include "personality.h"
#include "search.h"
#include "tt.h"

int run_datagen(const std::string& out_path, int games, int nodes, unsigned seed) {
    g_personality = false;  // plain, objective play
    g_own_book = false;
    std::mt19937 rng(seed);
    FILE* out = std::fopen(out_path.c_str(), "a");
    if (!out) return 1;
    long total = 0;

    for (int g = 0; g < games; ++g) {
        clear_search_state();
        Position pos;
        // Random opening: 8-9 random legal plies.
        bool ok = true;
        const int random_plies = 8 + int(rng() % 2);
        for (int i = 0; i < random_plies && ok; ++i) {
            MoveList list;
            generate_legal(pos, list);
            if (list.size == 0) ok = false;
            else pos.make_move(list.moves[rng() % list.size]);
        }
        if (!ok) continue;

        SearchLimits limits;
        limits.nodes = nodes;
        std::vector<std::pair<std::string, int>> recorded;  // fen, white-view score
        double result = 0.5;
        int big_score_plies = 0;
        for (int ply = 0; ply < 400; ++ply) {
            MoveList list;
            generate_legal(pos, list);
            if (list.size == 0) {
                if (pos.in_check()) result = pos.side_to_move() == WHITE ? 0.0 : 1.0;
                break;
            }
            if (pos.is_draw()) break;
            g_stop = false;
            SearchResult r = search(pos, limits, false, false);
            const int white_score = pos.side_to_move() == WHITE ? r.score : -r.score;
            if (ply == 0 && std::abs(r.score) > 300) { ok = false; break; }  // unbalanced opening

            // Adjudicate clearly decided games.
            if (std::abs(r.score) >= 2000) {
                if (++big_score_plies >= 4) { result = white_score > 0 ? 1.0 : 0.0; break; }
            } else {
                big_score_plies = 0;
            }
            // Keep quiet positions only: not in check, best move not a capture or promotion.
            if (!pos.in_check() && !is_capture(r.best) && !is_promo(r.best) && std::abs(r.score) < 2000)
                recorded.push_back({pos.fen(), white_score});
            pos.make_move(r.best);
        }
        if (!ok) continue;
        for (auto& [fen, s] : recorded) std::fprintf(out, "%s;%d;%.1f\n", fen.c_str(), s, result);
        total += long(recorded.size());
        if ((g + 1) % 100 == 0) {
            std::fflush(out);
            std::printf("games %d positions %ld\n", g + 1, total);
            std::fflush(stdout);
        }
    }
    std::fclose(out);
    return 0;
}
