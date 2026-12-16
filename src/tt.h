#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>
#include "types.h"

// Transposition table: remembers results of positions already searched
// (score, depth, bound type and best move), keyed by the Zobrist hash.
enum Bound : uint8_t { BOUND_NONE, BOUND_UPPER, BOUND_LOWER, BOUND_EXACT };

struct TTEntry {
    Key key;
    Move move;
    int16_t score;
    uint8_t depth;
    Bound bound;
    uint8_t pad[2];
};
static_assert(sizeof(TTEntry) == 16);

class TranspositionTable {
public:
    void resize(size_t mb);
    void clear();
    // Returns the entry for this key, or nullptr.
    const TTEntry* probe(Key key) const {
        const TTEntry& e = table[index(key)];
        return e.key == key && e.bound != BOUND_NONE ? &e : nullptr;
    }
    void store(Key key, Move move, int score, int depth, Bound bound);
    int hashfull() const;  // permille of used entries (sampled)

private:
    size_t index(Key key) const { return size_t((unsigned __int128)key * table.size() >> 64); }
    std::vector<TTEntry> table;
};

extern TranspositionTable TT;

// Mate scores are stored relative to the node, not the root.
int score_to_tt(int score, int ply);
int score_from_tt(int score, int ply);
