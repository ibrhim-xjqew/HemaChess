#include "bench.h"
#include <chrono>
#include <iostream>
#include "search.h"

namespace {
const char* BENCH_FENS[] = {
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1",
    "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1",
    "8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1",
    "r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1",
    "rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8",
    "r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10",
    "r1bqkb1r/pppp1ppp/2n2n2/4p3/2B1P3/5N2/PPPP1PPP/RNBQK2R w KQkq - 4 4",
    "r2q1rk1/ppp2ppp/2np1n2/2b1p1B1/2B1P1b1/2NP1N2/PPP2PPP/R2Q1RK1 w - - 0 8",
    "2r3k1/pp3ppp/4p3/3pP3/3P4/P4N2/1P3PPP/2R3K1 w - - 0 25",
    "8/5pk1/6p1/7p/7P/6P1/5PK1/8 w - - 0 40",
    "6k1/5p2/6p1/8/7P/8/5PK1/3R4 w - - 0 45",
    "r1b2rk1/2q1bppp/p2p1n2/np2p3/3PP3/5N1P/PPBN1PP1/R1BQR1K1 w - - 0 13",
};
}  // namespace

uint64_t run_bench(int depth) {
    if (depth <= 0) depth = 6;
    SearchLimits limits;
    limits.depth = depth;
    g_stop = false;

    uint64_t total = 0;
    auto t0 = std::chrono::steady_clock::now();
    Position pos;
    for (const char* fen : BENCH_FENS) {
        pos.set_fen(fen);
        clear_search_state();  // same result every run
        SearchResult r = search(pos, limits, false, false);
        total += r.nodes;
    }
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "bench depth " << depth << ": " << total << " nodes " << uint64_t(total / sec) << " nps ("
              << sec << "s)" << std::endl;
    return total;
}
