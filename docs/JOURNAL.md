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

## Step 3: Transposition table and move ordering (2026-12-16)

**What:**
- Transposition table (16 MB default, UCI `Hash` option now works): stores score, depth, bound
  and best move per position; cuts off in non-PV nodes, and its move is searched first.
- Move ordering: TT move, then captures (MVV-LVA), killer moves (2 per ply), then quiet moves by
  history score (bonus for moves that cause cutoffs, penalty for those that didn't).
- Quiescence uses a new captures-only generator (checked against the full generator in the perft suite).

**Tests:**

| Test | Result |
|---|---|
| Perft suite + capture-generator check | all pass |
| Forced mates vs Stockfish | 7/7 match |
| Bench depth 8 (tree size) | 85.6M nodes, was 482.6M in step 2 (5.6x smaller) |
| **SPRT vs step 2**, 10+0.1 | **H1 accepted, +282 ± 42 Elo**, 304/364 (270 W, 26 L, 68 D) |
| 40 games vs Stockfish 2000 | 32.5/40 (81%) |
| 40 games vs Stockfish 2500 | 18/40 (45%, about −35 Elo, roughly even) |
| Bench depth 6 signature | 3,962,229 nodes |

**Showcase game:** [Hema vs Stockfish 2500](games/step3_vs_sf2500.pgn), won with 30. Rxe8#.

| Finishing move | Final position |
|---|---|
| ![Before Rxe8#](img/step3_vs_sf2500_sac.svg) | ![Final](img/step3_vs_sf2500_final.svg) |

Still no real sacrifices in its wins: personality comes in step 6.

### Elo checkpoint after step 3

Stockfish's `UCI_Elo` limiter is calibrated at 60s+0.6s and anchored to the CCRL engine rating list,
so these games were played at that time control:

| Opponent | Score | Performance |
|---|---|---|
| Stockfish 2400, 60+0.6 | 15.5/28 (55%) | about 2440 |
| Stockfish 2700, 60+0.6 | 8/28 (29%) | about 2540 |
| Stockfish 2500, 10+0.1 | 18/40 (45%) | about 2465 |
| Stockfish 2000, 10+0.1 | 32.5/40 (81%) | about 2255 |

**Estimate: about 2450 on the CCRL-style engine scale, give or take 100.** This is an engine rating,
not a chess.com or FIDE rating.

## Step 4: Null move pruning and late move reductions (2026-12-16)

**What:**
- **Null move pruning:** if passing the turn still leaves us above beta (with a search reduced by
  3 + depth/4 plies), the branch is cut. Not used in check, twice in a row, or with only pawns (zugzwang).
- **Late move reductions:** quiet moves ordered late are first searched shallower (log(depth) x log(move
  number) table), less for PV nodes, killers and good history; re-searched at full depth if they beat alpha.

Each was tested on its own:

| Test | Result |
|---|---|
| Bench depth 8 tree size | step 3: 85.6M, + null move: 14.0M, + LMR: **2.0M** nodes (42x smaller) |
| **SPRT null move vs step 3** | **+110 ± 24 Elo**, 418/640 |
| **SPRT LMR vs null move** | **+124 ± 25 Elo**, 376/560 |
| Stockfish 2700, 60+0.6 | 13/28 (step 3 scored 8/28), performance about 2675 |
| Stockfish 2900, 60+0.6 | 4.5/28, performance about 2610 |
| Bench depth 8 signature | 2,016,983 nodes |

**Estimate after step 4: about 2650 on the CCRL-style scale (±80).**

**Showcase game:** [Hema vs Stockfish 2700](games/step4_vs_sf2700.pgn), mates with 35. Qg2#.

| Finishing move | Final position |
|---|---|
| ![Before Qg2#](img/step4_vs_sf2700_sac.svg) | ![Final](img/step4_vs_sf2700_final.svg) |
