#include <algorithm>
#include "uci.h"
#include <iostream>
#include <sstream>
#include <string>
#include <thread>
#include "bench.h"
#include "book.h"
#include "eval.h"
#include "movegen.h"
#include "nnue.h"
#include "perft.h"
#include "personality.h"
#include "search.h"
#include "tt.h"

namespace {

#ifdef __EMSCRIPTEN__
void wait_for_search() {}
#else
std::thread search_thread;

void wait_for_search() {
    if (search_thread.joinable()) search_thread.join();
}
#endif

void stop_search() {
    g_stop = true;
    wait_for_search();
}

void cmd_position(Position& pos, std::istringstream& in) {
    std::string token, fen;
    in >> token;
    if (token == "startpos") {
        fen = START_FEN;
        in >> token;  // "moves" or nothing
    } else if (token == "fen") {
        while (in >> token && token != "moves") fen += token + " ";
    } else {
        return;
    }
    pos.set_fen(fen);
    while (in >> token) {
        Move m = parse_uci_move(pos, token);
        if (m == NO_MOVE) break;
        pos.make_move(m);
    }
}

void cmd_go(Position& pos, std::istringstream& in) {
    SearchLimits limits;
    std::string token;
    while (in >> token) {
        if (token == "perft") {
            int depth = 1;
            in >> depth;
            perft_divide(pos, depth);
            return;
        }
        if (token == "wtime") in >> limits.time[WHITE];
        else if (token == "btime") in >> limits.time[BLACK];
        else if (token == "winc") in >> limits.inc[WHITE];
        else if (token == "binc") in >> limits.inc[BLACK];
        else if (token == "movestogo") in >> limits.movestogo;
        else if (token == "movetime") in >> limits.movetime;
        else if (token == "depth") in >> limits.depth;
        else if (token == "nodes") in >> limits.nodes;
        else if (token == "infinite") limits.infinite = true;
    }
    stop_search();
    g_stop = false;
#ifdef __EMSCRIPTEN__
    search(pos, limits, true, true);
#else
    search_thread = std::thread([pos, limits] { search(pos, limits, true, true); });
#endif
}

void cmd_setoption(std::istringstream& in) {
    std::string token, name, value;
    in >> token;  // "name"
    while (in >> token && token != "value") name += (name.empty() ? "" : " ") + token;
    in >> value;
    if (value.empty()) return;
    if (name == "Move Overhead") g_move_overhead = std::stoi(value);
    else if (name == "Hash") TT.resize(std::stoi(value));
    else if (name == "OwnBook") g_own_book = value == "true";
    else if (name == "BookStyle") g_brother_book = value == "Brother";
    else if (name == "UseNNUE") g_use_nnue = value == "true" && nnue_available();
    else if (name == "Personality") g_personality = value == "true";
    else if (name == "SpiceLevel") g_spice_level = std::clamp(std::stoi(value), 25, 100);
    else if (name == "OpponentElo") g_opponent_elo = std::stoi(value);
    else if (name == "Contempt") g_contempt = std::stoi(value);
    else if (name == "UCI_LimitStrength") g_limit_strength = value == "true";
    else if (name == "UCI_Elo") g_strength_elo = std::clamp(std::stoi(value), 600, 3000);
    else if (name == "HumanElo") {
        const int elo = std::stoi(value);
        g_human_elo = elo <= 0 ? 0 : std::clamp(elo, 200, 3000);
    }
    // Threads is accepted but ignored (single-threaded search).
}

}  // namespace

// One UCI command. Returns false on "quit".
bool uci_command(Position& pos, const std::string& line) {
    std::istringstream in(line);
    std::string cmd;
    in >> cmd;
    if (cmd == "uci") {
        std::cout << "id name HemaChess 0.9.2\nid author Hema\n"
                  << "option name Hash type spin default 16 min 1 max 4096\n"
                  << "option name Threads type spin default 1 min 1 max 1\n"
                  << "option name Move Overhead type spin default 30 min 0 max 5000\n"
                  << "option name UseNNUE type check default " << (nnue_available() ? "true" : "false") << "\n"
                  << "option name OwnBook type check default true\n"
                  << "option name BookStyle type combo default Hema var Hema var Brother\n"
                  << "option name Personality type check default true\n"
                  << "option name SpiceLevel type spin default 25 min 25 max 100\n"
                  << "option name OpponentElo type spin default 0 min 0 max 3500\n"
                  << "option name Contempt type spin default 20 min 0 max 200\n"
                  << "option name UCI_LimitStrength type check default false\n"
                  << "option name UCI_Elo type spin default 1500 min 600 max 3000\n"
                  << "option name HumanElo type spin default 0 min 0 max 3000\n"
                  << "uciok" << std::endl;
    } else if (cmd == "isready") {
        std::cout << "readyok" << std::endl;
    } else if (cmd == "setoption") {
        cmd_setoption(in);
    } else if (cmd == "ucinewgame") {
        stop_search();
        pos.set_fen(START_FEN);
        clear_search_state();
    } else if (cmd == "position") {
        stop_search();
        cmd_position(pos, in);
    } else if (cmd == "go") {
        cmd_go(pos, in);
    } else if (cmd == "stop") {
        stop_search();
    } else if (cmd == "d") {
        std::cout << pos.to_string() << std::flush;
    } else if (cmd == "eval") {
        std::cout << "eval " << evaluate(pos) << " (side to move)" << std::endl;
    } else if (cmd == "perftsuite") {
        std::string arg;
        in >> arg;
        run_perft_suite(arg == "quick");
    } else if (cmd == "bench") {
        int depth = 0;
        in >> depth;
        run_bench(depth);
    } else if (cmd == "quit") {
        return false;
    }
    return true;
}

void uci_loop() {
    Position pos;
    std::string line;
    while (std::getline(std::cin, line))
        if (!uci_command(pos, line)) break;
    stop_search();
}

#ifdef __EMSCRIPTEN__
// Browser build: the page's Web Worker calls this for each UCI line. Searches run
// synchronously (no threads in the browser build), output goes through std::cout.
extern "C" void hema_command(const char* line) {
    static Position pos;
    uci_command(pos, line);
}
#endif