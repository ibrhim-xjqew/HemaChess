#include <string>
#include "bench.h"
#include "bitboard.h"
#include "book.h"
#include "eval.h"
#include "perft.h"
#include "position.h"
#include "tt.h"
#include "tune.h"
#include "uci.h"

int main(int argc, char* argv[]) {
    init_bitboards();
    init_zobrist();
    init_eval();
    init_book();
    TT.resize(16);  // MB; UCI "Hash" option changes it

    // Command-line modes for tests:
    //   hemachess perftsuite [quick]
    //   hemachess bench [depth]
    if (argc > 1) {
        std::string mode = argv[1];
        if (mode == "perftsuite")
            return run_perft_suite(argc > 2 && std::string(argv[2]) == "quick") ? 0 : 1;
        if (mode == "tune" && argc > 2)
            return run_tune(argv[2], argc > 3 ? std::stoi(argv[3]) : 1000);
        if (mode == "bench") {
            run_bench(argc > 2 ? std::stoi(argv[2]) : 0);
            return 0;
        }
    }

    uci_loop();
    return 0;
}
