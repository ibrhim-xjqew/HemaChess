// Opening book: Hema's repertoire (book/repertoire.txt, compiled by tools/make_book.py).
// Positions are looked up by Zobrist key, so transpositions into the repertoire also work.
#include "book.h"
#include <chrono>
#include <random>
#include <sstream>
#include <unordered_map>
#include <vector>
#include "book_brother.h"
#include "book_data.h"
#include "movegen.h"

bool g_own_book = true;
bool g_brother_book = false;

namespace {

struct Entry {
    std::string uci;
    int weight;
};
std::unordered_map<Key, std::vector<Entry>> Book, Brother;
std::mt19937 rng(uint32_t(std::chrono::steady_clock::now().time_since_epoch().count()));

}  // namespace

void init_book() {
    for (const BookLine& line : BOOK_LINES) {
        const Color hema = line.side == 'W' ? WHITE : BLACK;
        Position pos;
        std::istringstream in(line.moves);
        std::string uci;
        while (in >> uci) {
            Move m = parse_uci_move(pos, uci);
            if (m == NO_MOVE) break;  // can't happen: make_book.py checked legality
            if (pos.side_to_move() == hema) {
                auto& moves = Book[pos.key()];
                bool found = false;
                for (Entry& e : moves)
                    if (e.uci == uci) e.weight = std::max(e.weight, line.weight), found = true;
                if (!found) moves.push_back({uci, line.weight});
            }
            pos.make_move(m);
        }
    }
    // Brother book: a move tree in preorder; each node's parent is the last node one ply up.
    Position pos;
    std::vector<Move> path;
    for (const BrotherNode& n : BROTHER_BOOK) {
        while (int(path.size()) > n.depth) {
            pos.unmake_move(path.back());
            path.pop_back();
        }
        Move m = parse_uci_move(pos, n.uci);
        if (m == NO_MOVE) break;  // can't happen: make_brother_book.py checked legality
        if (n.weight > 0) {
            auto& moves = Brother[pos.key()];
            bool found = false;
            for (Entry& e : moves)
                if (e.uci == n.uci) e.weight += n.weight, found = true;
            if (!found) moves.push_back({n.uci, n.weight});
        }
        pos.make_move(m);
        path.push_back(m);
    }
}

Move book_move(const Position& pos) {
    const auto& book = g_brother_book ? Brother : Book;
    auto it = book.find(pos.key());
    if (it == book.end()) return NO_MOVE;
    int total = 0;
    for (const Entry& e : it->second) total += e.weight;
    int r = std::uniform_int_distribution<int>(0, total - 1)(rng);
    for (const Entry& e : it->second) {
        if ((r -= e.weight) < 0) return parse_uci_move(pos, e.uci);
    }
    return NO_MOVE;
}
