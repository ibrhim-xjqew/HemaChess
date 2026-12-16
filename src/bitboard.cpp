#include "bitboard.h"
#include <initializer_list>

Bitboard PawnAttacks[2][64];
Bitboard KnightAttacks[64];
Bitboard KingAttacks[64];
Bitboard Between[64][64];
Bitboard Line[64][64];
Magic RookMagics[64];
Magic BishopMagics[64];

namespace {

Bitboard RookTable[0x19000];   // 102400 entries
Bitboard BishopTable[0x1480];  // 5248 entries

using Dirs = int[4][2];  // {file delta, rank delta}
const Dirs RookDirs = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
const Dirs BishopDirs = {{1, 1}, {1, -1}, {-1, 1}, {-1, -1}};

bool on_board(int f, int r) { return f >= 0 && f < 8 && r >= 0 && r < 8; }

// Slow reference slider attacks, used only to build tables.
Bitboard slide(int s, Bitboard occ, const Dirs& dirs) {
    Bitboard att = 0;
    for (auto& d : dirs) {
        int f = file_of(s) + d[0], r = rank_of(s) + d[1];
        while (on_board(f, r)) {
            att |= sq_bb(r * 8 + f);
            if (occ & sq_bb(r * 8 + f)) break;
            f += d[0];
            r += d[1];
        }
    }
    return att;
}

Bitboard leaper(int s, const int (*deltas)[2], int n) {
    Bitboard att = 0;
    for (int i = 0; i < n; ++i) {
        int f = file_of(s) + deltas[i][0], r = rank_of(s) + deltas[i][1];
        if (on_board(f, r)) att |= sq_bb(r * 8 + f);
    }
    return att;
}

uint64_t rng = 0x9E3779B97F4A7C15ULL;
uint64_t rand64() {  // xorshift64*
    rng ^= rng >> 12;
    rng ^= rng << 25;
    rng ^= rng >> 27;
    return rng * 2685821657736338717ULL;
}

void init_magics(Magic* magics, Bitboard* table, const Dirs& dirs) {
    static Bitboard occs[4096], refs[4096];
    static int epoch[4096];
    int attempt = 0;
    Bitboard* next = table;

    for (int s = 0; s < 64; ++s) {
        Bitboard rank_edges = (RANK_1 | RANK_8) & ~(RANK_1 << (8 * rank_of(s)));
        Bitboard file_edges = (FILE_A | FILE_H) & ~(FILE_A << file_of(s));
        Magic& m = magics[s];
        m.mask = slide(s, 0, dirs) & ~(rank_edges | file_edges);
        m.shift = 64 - popcount(m.mask);
        m.attacks = next;

        // Enumerate all subsets of the mask (Carry-Rippler).
        int size = 0;
        Bitboard b = 0;
        do {
            occs[size] = b;
            refs[size] = slide(s, b, dirs);
            ++size;
            b = (b - m.mask) & m.mask;
        } while (b);
        next += size;

        // Try sparse random numbers until one maps every subset without bad collisions.
        while (true) {
            m.magic = rand64() & rand64() & rand64();
            if (popcount((m.mask * m.magic) >> 56) < 6) continue;
            ++attempt;
            bool ok = true;
            for (int i = 0; i < size && ok; ++i) {
                unsigned idx = m.index(occs[i]);
                if (epoch[idx] < attempt) {
                    epoch[idx] = attempt;
                    m.attacks[idx] = refs[i];
                } else if (m.attacks[idx] != refs[i]) {
                    ok = false;
                }
            }
            if (ok) break;
        }
    }
}

}  // namespace

void init_bitboards() {
    const int knight[8][2] = {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}};
    const int king[8][2] = {{1, 0}, {1, 1}, {0, 1}, {-1, 1}, {-1, 0}, {-1, -1}, {0, -1}, {1, -1}};
    const int wpawn[2][2] = {{-1, 1}, {1, 1}};
    const int bpawn[2][2] = {{-1, -1}, {1, -1}};

    for (int s = 0; s < 64; ++s) {
        KnightAttacks[s] = leaper(s, knight, 8);
        KingAttacks[s] = leaper(s, king, 8);
        PawnAttacks[WHITE][s] = leaper(s, wpawn, 2);
        PawnAttacks[BLACK][s] = leaper(s, bpawn, 2);
    }

    init_magics(RookMagics, RookTable, RookDirs);
    init_magics(BishopMagics, BishopTable, BishopDirs);

    for (int a = 0; a < 64; ++a) {
        for (int b = 0; b < 64; ++b) {
            Between[a][b] = Line[a][b] = 0;
            if (a == b) continue;
            for (const Dirs* d : {&RookDirs, &BishopDirs}) {
                if (slide(a, 0, *d) & sq_bb(b)) {
                    Line[a][b] = (slide(a, 0, *d) & slide(b, 0, *d)) | sq_bb(a) | sq_bb(b);
                    Between[a][b] = slide(a, sq_bb(b), *d) & slide(b, sq_bb(a), *d);
                }
            }
        }
    }
}
