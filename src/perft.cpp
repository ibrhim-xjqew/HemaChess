#include "perft.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include "movegen.h"

uint64_t perft(Position& pos, int depth) {
    if (depth == 0) return 1;
    MoveList list;
    generate_legal(pos, list);
    if (depth == 1) return list.size;  // bulk counting
    uint64_t nodes = 0;
    for (Move m : list) {
        pos.make_move(m);
        nodes += perft(pos, depth - 1);
        pos.unmake_move(m);
    }
    return nodes;
}

void perft_divide(Position& pos, int depth) {
    auto t0 = std::chrono::steady_clock::now();
    MoveList list;
    generate_legal(pos, list);
    uint64_t total = 0;
    for (Move m : list) {
        pos.make_move(m);
        uint64_t n = depth > 1 ? perft(pos, depth - 1) : 1;
        pos.unmake_move(m);
        std::cout << move_to_uci(m) << ": " << n << "\n";
        total += n;
    }
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::cout << "\nNodes searched: " << total << "\n";
    std::cerr << "time " << sec << "s, " << uint64_t(total / (sec + 1e-9)) << " nps\n";
    std::cout << std::flush;
}

namespace {

// Walks the tree and checks generate_captures == legal moves filtered to captures/queen promos.
bool check_capture_gen(Position& pos, int depth) {
    MoveList all, caps;
    generate_legal(pos, all);
    generate_captures(pos, caps);
    int expected = 0;
    for (Move m : all) {
        // Captures, plus queen promotions; under-promotions (even capturing ones) are left out.
        bool want = is_promo(m) ? promo_type(m) == QUEEN : is_capture(m);
        if (!want) continue;
        ++expected;
        if (std::find(caps.begin(), caps.end(), m) == caps.end()) return false;
    }
    if (expected != caps.size) return false;
    if (depth == 0) return true;
    for (Move m : all) {
        pos.make_move(m);
        bool ok = check_capture_gen(pos, depth - 1);
        pos.unmake_move(m);
        if (!ok) return false;
    }
    return true;
}

struct PerftCase {
    const char* fen;
    int depth, quick_depth;
    uint64_t nodes[7];  // index = depth
};

// Reference counts from the Chess Programming Wiki "Perft Results" page.
const PerftCase CASES[] = {
    {"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1", 6, 5,
     {1, 20, 400, 8902, 197281, 4865609, 119060324}},
    {"r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1", 5, 4,
     {1, 48, 2039, 97862, 4085603, 193690690}},
    {"8/2p5/3p4/KP5r/1R3p1k/8/4P1P1/8 w - - 0 1", 6, 5,
     {1, 14, 191, 2812, 43238, 674624, 11030083}},
    {"r3k2r/Pppp1ppp/1b3nbN/nP6/BBP1P3/q4N2/Pp1P2PP/R2Q1RK1 w kq - 0 1", 5, 4,
     {1, 6, 264, 9467, 422333, 15833292}},
    {"rnbq1k1r/pp1Pbppp/2p5/8/2B5/8/PPP1NnPP/RNBQK2R w KQ - 1 8", 5, 4,
     {1, 44, 1486, 62379, 2103487, 89941194}},
    {"r4rk1/1pp1qppp/p1np1n2/2b1p1B1/2B1P1b1/P1NP1N2/1PP1QPPP/R4RK1 w - - 0 10", 5, 4,
     {1, 46, 2079, 89890, 3894594, 164075551}},
};
}  // namespace

bool run_perft_suite(bool quick) {
    bool all_ok = true;
    uint64_t total = 0;
    auto t0 = std::chrono::steady_clock::now();
    Position pos;
    for (const auto& c : CASES) {
        pos.set_fen(c.fen);
        int maxd = quick ? c.quick_depth : c.depth;
        for (int d = 1; d <= maxd; ++d) {
            uint64_t n = perft(pos, d);
            total += n;
            bool ok = n == c.nodes[d];
            all_ok &= ok;
            if (!ok || d == maxd)
                std::cout << (ok ? "ok   " : "FAIL ") << "d" << d << " " << n
                          << (ok ? "" : " expected " + std::to_string(c.nodes[d])) << "  " << c.fen << "\n";
        }
        if (!check_capture_gen(pos, 3)) {
            std::cout << "FAIL capture generator mismatch: " << c.fen << "\n";
            all_ok = false;
        }
        if (pos.fen() != c.fen || pos.key() != pos.compute_key()) {
            std::cout << "FAIL make/unmake did not restore position: " << c.fen << "\n";
            all_ok = false;
        }
    }
    double sec = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    std::cout << (all_ok ? "ALL PASSED" : "SOME FAILED") << "  (" << total << " nodes, " << sec << "s, "
              << uint64_t(total / sec / 1e6) << " Mnps)\n";
    return all_ok;
}
