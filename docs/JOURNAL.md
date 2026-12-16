# HemaChess development journal

One entry per build step: what changed, how it was tested, and how strong it got.
Images live in `docs/img`, notable games in `docs/games` (open the PGNs in En Croissant).
Charts are regenerated with `python tools/make_docs.py chart` from `docs/results.json`.

![Match score by step](img/results.svg)

---

## Step 0: Setup (2026-12-16)

- Toolchain: WinLibs MinGW-w64 GCC 15.2, CMake 4.1, Ninja 1.13, Python 3.14 + python-chess 2.0.
- Test tools: fastchess 1.8.3, Stockfish 19 (in `tools/bin`, not in git).
- GUI: En Croissant.

## Step 1: Bitboards and legal move generation (2026-12-16)

**What:** 64-bit bitboards, magic bitboards for sliders (magics searched at startup), fully legal
move generator (pins, checks, en passant discovered check, castling through check), make/unmake,
Zobrist hash keys.

**Tests:**

| Test | Result |
|---|---|
| Perft, 6 standard positions (startpos d6, Kiwipete d5, ...) | all match, 610M nodes |
| Perft speed | about 172M nodes/s |
| Divide vs python-chess, 500 random positions at depth 3 | all match |

Kiwipete, the classic perft torture-test position (castling, pins, en passant, promotions all at once):

![Kiwipete](img/step1_kiwipete.svg)

## Step 2: Search, basic eval, time management (2026-12-16)

**What:** iterative deepening, PVS alpha-beta, check extension, quiescence search, MVV-LVA
ordering, draw detection; hand-made tapered eval (material, piece-square tables, mobility,
bishop pair); threaded UCI with time management.

**Tests:**

| Test | Result |
|---|---|
| Forced mates vs Stockfish (mate in 1, 2, 3) | 7/7 match |
| 40 games vs Stockfish UCI_Elo 1500, 10+0.1 | 35.5/40 (88.75%) |
| 40 games vs Stockfish UCI_Elo 2000, 10+0.1 | 24/40 (60%, about +70 Elo, error about ±115) |
| Time losses / illegal moves / crashes | 0 / 0 / 0 |
| Bench depth 6 | 17,711,468 nodes |

**Hema's own verdict:** won 2 blitz games against Hema with over 90% accuracy, and kept winning
down to 100 ms per move.

**Showcase game:** [Hema vs Stockfish 2000](games/step2_vs_sf2000.pgn), mate in 20 moves.
Castles long, opens the centre and finishes with 20. Qa8#.

| Finishing move | Final position |
|---|---|
| ![Before Qa8#](img/step2_vs_sf2000_sac.svg) | ![Final](img/step2_vs_sf2000_final.svg) |

**Personality note:** none of the 23 wins vs Stockfish 2000 contains a real sacrifice (Hema never
stayed 2+ points down for 6 plies). It is a pure materialist for now; step 6 should change that.

**Known limitations:** openings come from random 8-ply positions (sometimes odd), no
transposition table, searches only about 3M nodes/s because quiescence generates all moves.
