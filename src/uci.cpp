#include "uci.h"
#include <iostream>
#include <sstream>
#include <string>
#include "movegen.h"
#include "perft.h"

namespace {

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
    std::string token;
    while (in >> token) {
        if (token == "perft") {
            int depth = 1;
            in >> depth;
            perft_divide(pos, depth);
            return;
        }
    }
    // No search yet: play the first legal move so the engine can be loaded in a GUI.
    MoveList list;
    generate_legal(pos, list);
    std::cout << "bestmove " << move_to_uci(list.size ? list.moves[0] : NO_MOVE) << std::endl;
}

}  // namespace

void uci_loop() {
    Position pos;
    std::string line, cmd;
    while (std::getline(std::cin, line)) {
        std::istringstream in(line);
        cmd.clear();
        in >> cmd;
        if (cmd == "uci") {
            std::cout << "id name HemaChess 0.1\nid author Hema\nuciok" << std::endl;
        } else if (cmd == "isready") {
            std::cout << "readyok" << std::endl;
        } else if (cmd == "ucinewgame") {
            pos.set_fen(START_FEN);
        } else if (cmd == "position") {
            cmd_position(pos, in);
        } else if (cmd == "go") {
            cmd_go(pos, in);
        } else if (cmd == "d") {
            std::cout << pos.to_string() << std::flush;
        } else if (cmd == "perftsuite") {
            std::string arg;
            in >> arg;
            run_perft_suite(arg == "quick");
        } else if (cmd == "quit") {
            break;
        }
    }
}
