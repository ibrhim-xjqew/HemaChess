// HemaChess entry point. Minimal UCI stub until movegen and search exist.
#include <iostream>
#include <string>

int main() {
    std::string line;
    while (std::getline(std::cin, line)) {
        if (line == "uci") {
            std::cout << "id name HemaChess 0.0\n"
                      << "id author Hema\n"
                      << "uciok" << std::endl;
        } else if (line == "isready") {
            std::cout << "readyok" << std::endl;
        } else if (line == "quit") {
            break;
        }
    }
    return 0;
}
