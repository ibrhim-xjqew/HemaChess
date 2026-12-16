#include <string>
#include "bitboard.h"
#include "perft.h"
#include "position.h"
#include "uci.h"

int main(int argc, char* argv[]) {
    init_bitboards();
    init_zobrist();

    // Command-line mode for tests: hemachess perftsuite [quick]
    if (argc > 1 && std::string(argv[1]) == "perftsuite")
        return run_perft_suite(argc > 2 && std::string(argv[2]) == "quick") ? 0 : 1;

    uci_loop();
    return 0;
}
