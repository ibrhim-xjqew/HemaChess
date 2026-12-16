#include "tt.h"
#include <algorithm>
#include "search.h"

TranspositionTable TT;

void TranspositionTable::resize(size_t mb) {
    size_t n = std::max<size_t>(1, mb) * 1024 * 1024 / sizeof(TTEntry);
    table.assign(n, TTEntry{});
}

void TranspositionTable::clear() {
    std::fill(table.begin(), table.end(), TTEntry{});
}

void TranspositionTable::store(Key key, Move move, int score, int depth, Bound bound) {
    TTEntry& e = table[index(key)];
    // Keep the old best move if we have none for the same position.
    if (move == NO_MOVE && e.key == key) move = e.move;
    // Replace unless it would overwrite a much deeper result for the same position.
    if (e.key != key || bound == BOUND_EXACT || depth + 2 >= e.depth) {
        e.key = key;
        e.move = move;
        e.score = int16_t(score);
        e.depth = uint8_t(std::clamp(depth, 0, 255));
        e.bound = bound;
    }
}

int TranspositionTable::hashfull() const {
    int used = 0, n = int(std::min<size_t>(1000, table.size()));
    for (int i = 0; i < n; ++i) used += table[i].bound != BOUND_NONE;
    return used * 1000 / n;
}

int score_to_tt(int score, int ply) {
    if (score >= MATE - MAX_PLY) return score + ply;
    if (score <= -MATE + MAX_PLY) return score - ply;
    return score;
}

int score_from_tt(int score, int ply) {
    if (score >= MATE - MAX_PLY) return score - ply;
    if (score <= -MATE + MAX_PLY) return score + ply;
    return score;
}
