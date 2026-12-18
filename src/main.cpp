#include <string>
#include "bench.h"
#include "bitboard.h"
#include "book.h"
#include "eval.h"
#include "nnue.h"
#include "perft.h"
#include "nnue_acc.h"
#include "position.h"
#include "tt.h"
#include "tune.h"
#include "uci.h"

int run_datagen(const std::string& out_path, int games, int nodes, unsigned seed);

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
        if (mode == "perftsuite") {
            g_nnue_track = false;  // perft measures movegen speed only
            return run_perft_suite(argc > 2 && std::string(argv[2]) == "quick") ? 0 : 1;
        }
        if (mode == "tune" && argc > 2)
            return run_tune(argv[2], argc > 3 ? std::stoi(argv[3]) : 1000);
        if (mode == "train" && argc > 3) return run_nnue_train(argc, argv);  // train <epochs> <files...>
        if (mode == "gen" && argc > 3)  // hemachess gen <out> <games> [nodes] [seed]
            return run_datagen(argv[2], std::stoi(argv[3]), argc > 4 ? std::stoi(argv[4]) : 10000,
                               argc > 5 ? unsigned(std::stoul(argv[5])) : 1);
        if (mode == "bench") {
            run_bench(argc > 2 ? std::stoi(argv[2]) : 0);
            return 0;
        }
    }

    uci_loop();
    return 0;
}
