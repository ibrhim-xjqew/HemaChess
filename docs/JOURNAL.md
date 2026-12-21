# HemaChess development journal

One entry per build step: what changed, how it was tested, and how strong it got.

**Picture book:** [GALLERY.md](GALLERY.md) has every board, chart and sacrifice in one place.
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

## Step 5: Texel-tuned evaluation (2026-12-16)

**What:**
- Eval rewritten as a linear sum of 543 weights (middlegame + endgame each), so it can be tuned.
- New terms: passed pawns by rank, doubled and isolated pawns, rooks on open / semi-open files,
  king pawn shield, attacks on the enemy king zone (per piece type), safe mobility tables.
- **Data:** 40,000 self-play games of the step-4 engine (12,000 nodes per move, 20,000 balanced
  random openings, about 42 minutes). 1,384,732 quiet positions labelled with the game result.
- **Tuner** (`hemachess tune`): fits all weights so `sigmoid(eval)` predicts the result (Adam, 1,000
  epochs, 16 threads, 25 seconds). Error dropped from 0.1078 to 0.1045. Output: `src/eval_weights.h`.

Learned values make chess sense: pawn ≈ 0.9 / 1.2 (mg / eg), knight 3.25 / 2.95, bishop 3.4 / 3.1,
rook 4.8 / 5.6, queen 10.4 / 9.7; passed pawn on the 6th rank +1.2 pawns in the endgame; rook on an
open file +0.5 in the middlegame; bishop pair +0.74 in the endgame.

**Tests:**

| Test | Result |
|---|---|
| Perft, colour-mirror symmetry (500 positions), forced mates | all pass |
| Speed | about 2.1–2.6M nodes/s (was about 3.5M: richer eval) |
| **SPRT vs step 4**, 10+0.1 | **+87 ± 22 Elo**, 498.5/800 (445 W, 248 L, 107 D) |
| **Step 5 vs step 4, 60+0.6** | **+77 ± 32 Elo**, 243.5/400 (217 W, 130 L, 53 D) |
| Stockfish 2700, 60+0.6 | 12/28 (step 4: 13/28) |
| Stockfish 2900, 60+0.6 | 3/28 (step 4: 4.5/28) |
| Bench depth 8 signature | 1,739,138 nodes |

**Honest note:** the SPRT (800 games) is the reliable number. The Stockfish samples (56 games, about
±140 Elo each) are too small to show an 87-point gain, and came out slightly lower than step 4's; the
difference is within noise. A direct step 5 vs step 4 match at 60+0.6 settled it: +77 ± 32 over
400 games (87 minutes), close to the +87 at 10+0.1. The SPRT hit its 400-game cap just short of a
formal pass (LLR 2.45 of 2.94), but even the low end of the error bar is about +45. The tuning
holds at rapid-style time controls.

**Showcase game:** [Stockfish 2700 vs Hema](games/step5_vs_sf2700.pgn), Hema (Black) mates with 23... Rc5#.

| Finishing move | Final position |
|---|---|
| ![Before Rc5#](img/step5_vs_sf2700_sac.svg) | ![Final](img/step5_vs_sf2700_final.svg) |

**Total so far:** step 2 → 5 gained about +280 (step 3) +110 +124 (step 4) +87 (step 5) in
self-play SPRTs.

## Step 6: Personality and opening book (2026-12-17)

**Opening book** (`book/repertoire.txt` → `tools/make_book.py` → `src/book_data.h`, 105 lines):
- White 1.e4: Scotch Gambit (3× as often) and Scotch Game vs 1...e5, Smith-Morra vs 1...c5,
  Leonhardt Gambit vs 1...d5, plus spicy choices elsewhere: Fantasy Caro-Kann, Milner-Barry Gambit
  vs the French, Austrian Attack vs the Pirc/Modern, Four Pawns vs the Alekhine.
- Black: Caro-Kann vs 1.e4, Modern Defense (...g6, ...Bg7, ...d6) vs everything else.
- `make_book.py` checks every line with python-chess and scores every book move with Stockfish
  (depth 16). Three illegal Leonhardt lines were caught and fixed; one line was trimmed for scoring
  −1.27. No book move now scores below −1.2 for Hema.
- Lookup is by position hash, so transpositions into the repertoire are recognised. UCI option `OwnBook`.

**Personality** (`src/personality.cpp`, end of `search()` in `src/search.cpp`):
1. Normal search finds the best move and its score.
2. Every root move gets a *spice* score: sacrifice size (static exchange evaluation), check, attacks
   on the enemy king zone, pieces joining the attack, pawn storms; minus for even trades and retreats.
3. The spiciest candidates are re-searched at the same depth with a null window: they qualify only
   if they score within the margin of the best move.
4. Traps: a move that leaves the opponent exactly one good reply gets +100 spice.
5. The spiciest qualifying move is played if it is clearly spicier than the best move.
6. Contempt 20: draws count as −0.2 for Hema, so it avoids drawish repetitions.

**Spice level** (user's idea): `SpiceLevel` 25–100, or `OpponentElo` to set it automatically
(2600+ → 25, 1000 → 100). Level 25 allows 0.3 pawns and only real spice. Level 100 allows 1.5 pawns
and milder spice, but never chooses a move scoring below −1.

**Tests** (vs step 5, 10+0.1, book off):

| Version | Games | Result | Spicy swaps |
|---|---|---|---|
| First try: margin 0.4, any king-side move counts | 300 | **−92 ± 34 Elo**, rejected | 7% of moves |
| Level 25 (default) | 1,546 (SPRT [−20, 0]) | **−17 ± 13 Elo** | about 1% of moves |
| Level 25, contempt 0 | 1,000 | −18 ± 16 Elo (contempt costs nothing) | |
| Level 100 | 300 | −180 ± 34 Elo | 10% of moves |

The first try swapped too often for mild "toward the king" moves; restricting swaps to real spice
cut the cost from −92 to −17 Elo. That is the accepted price of the style at the default level.

![Games with a sacrifice](img/step6_sacrifices.svg)

Level 25 plays a real sacrifice (a piece offered, taken, and Hema stays 2+ points down) in 21% of
games vs 15% for step 5; level 100 in 30% (its opponent: 8%). Perft, tactics and symmetry tests pass.
Bench depth 8: 1,739,131 nodes (contempt changes the tree slightly).

Also fixed: the showcase-game finder in `tools/make_docs.py` could never see a sacrifice (it measured
material before the opponent took the piece), which is why earlier steps reported none.

**Showcase game:** [Hema 0.6 vs Hema 0.5](games/step6_sac.pgn): 28. Rd5+!! gives up a rook
(Qxd5), then 29. Qc8+ starts a king hunt that ends in mate with 36. Qb4#.

| The sacrifice, 28. Rd5+ | Final position, 36. Qb4# |
|---|---|
| ![Rd5+](img/step6_sac.svg) | ![Mate](img/step6_final.svg) |

### Step 6 update: opening variety, neutral analysis, picture book (2026-12-17)

**Feedback after playing it (spice level 100):** the gambits show up (an early b4 check!), it never
let its own position drop below about +1 for the human, and it is strong against people. But it
played the same Fantasy line every game, and its analysis scores differ from a 3400 engine.

**Changes:**
- **Variety:** the book now has 129 lines and 21 positions where Hema chooses between moves. The
  Fantasy stays the main line vs the Caro-Kann, but Hema picks between 2-3 sub-variations at each of its
  moves (for example 4.Nc3 / 4.Nd2 / 4.Be3 against 3...e6). Same for the Scotch Gambit, Smith-Morra,
  Leonhardt, Milner-Barry, Pirc and Alekhine lines, and more variety as Black in the Caro-Kann.
  Stockfish rejected two of the new ideas (5.Ba3 in the Leonhardt and 8.O-O in a Fantasy gambit line,
  each 6-8 pawns worse), so they were left out.
- **Analysis mode:** contempt (draws count as -0.2) is now off when analysing, so scores are neutral.

**Why Hema's analysis scores differ from a 3400 engine:** Hema searches about 2 million positions a
second to depth 10-14; top engines reach depth 25-30 with a neural network evaluation (NNUE) and far
more selective search. Hema's hand-built evaluation also has no idea about many attack and endgame
patterns, so it can over-score a won ending and under-score a strong attack. That is what step 7 (NNUE)
and further search work address. For playing people it is already strong.

**Repertoire at a glance:**

![Repertoire map](img/repertoire_map.svg)

| Scotch Gambit | Smith-Morra | Leonhardt | Fantasy |
|---|---|---|---|
| ![](img/gallery/rep_scotch_gambit.svg) | ![](img/gallery/rep_smith_morra.svg) | ![](img/gallery/rep_leonhardt.svg) | ![](img/gallery/rep_fantasy.svg) |
| **Max Lange** | **Milner-Barry** | **Black: Caro-Kann** | **Black: Modern** |
| ![](img/gallery/rep_max_lange.svg) | ![](img/gallery/rep_milner_barry.svg) | ![](img/gallery/rep_caro_black.svg) | ![](img/gallery/rep_modern_black.svg) |

**Progress so far:**

| | |
|---|---|
| ![Elo per step](img/elo_progress.svg) | ![Rating estimate](img/ccrl_estimate.svg) |
| ![Spice cost](img/spice_cost.svg) | ![Spice swaps](img/spice_swaps.svg) |

**Filmstrip of the showcase game** (28. Rd5+!! and the king hunt):

| | | |
|---|---|---|
| ![](img/gallery/film_0.svg)<br>27. Nf4+ | ![](img/gallery/film_1.svg)<br>28. Rd5+!! | ![](img/gallery/film_2.svg)<br>28... Qxd5 |
| ![](img/gallery/film_3.svg)<br>29. Qc8+ | ![](img/gallery/film_4.svg)<br>32. Ne7+ | ![](img/gallery/film_5.svg)<br>36. Qb4# |

Nine more winning sacrifices from the test games are in the [gallery](GALLERY.md#sacrifice-gallery).

## Step 7: NNUE, a neural network evaluation (2026-12-18)

**What:** the hand-written evaluation is replaced by a small neural network that Hema trained itself.
- **Network:** 768 inputs (each piece type and colour on each square) → 128 hidden units per side →
  1 output, the standard "NNUE" shape. Integer arithmetic in the engine, about 3.2M positions per
  second (a bit faster than the old evaluation).
- **Data** (`hemachess gen`): 140,000 self-play games, 14 copies in parallel, 10,000 nodes per move,
  random openings. 10,053,240 quiet positions with the search score and the game result, in 86 minutes.
- **Training** (`hemachess train`, our own C++ trainer): predicts
  0.7 × (search score as win chance) + 0.3 × (game result). 20 epochs in **2.6 minutes** on 16 threads.
  No PyTorch needed.
- The old evaluation is still there: UCI option `UseNNUE` (on by default).

![NNUE training curve](img/nnue_training.svg)

**Tests:**

| Test | Result |
|---|---|
| Perft, colour-mirror symmetry, forced mates | all pass |
| **SPRT: network vs old eval** (same engine), 10+0.1 | **+171 ± 33 Elo**, 352.5/484, passed |
| Network vs old eval, 60+0.6 | **+168 ± 52 Elo**, 145/200 |
| vs Stockfish 2700, 60+0.6 | **35/56 (62.5%)**, step 5 scored 43% |
| vs Stockfish 2900 / 3100, 60+0.6 | 4.5/28, 2/28 (small samples, ±185) |

**Estimate after step 7: about 2750 on the CCRL-like scale (±100)**, the biggest jump since step 3.
The gain held at the slower time control and against Stockfish, not only in self-play.

![Strength per step](img/elo_progress.svg)

![Rating estimate](img/ccrl_estimate.svg)

**Showcase game:** [Hema 0.7 with the network vs the old evaluation](games/step7_sac.pgn).
Hema (Black) plays 27... Rc1!, giving up a rook so its passed pawn and queen can break through;
it mates with 35... Be7#.

| The sacrifice, 27... Rc1 | Final position, 35... Be7# |
|---|---|
| ![Rc1](img/step7_sac.svg) | ![Mate](img/step7_final.svg) |

**Next ideas:** a bigger network (256 hidden units) trained on more and deeper data, and incremental
accumulator updates (faster search). Both are cheap to try now that the pipeline exists.


## Step 8: Faster search, and Hema goes online (2026-12-18)

**Engine (v0.8):** three search upgrades, each tested by its own SPRT match against the version before.

| Change | What it does | SPRT, 10+0.1 |
|---|---|---|
| Incremental NNUE | `make_move` updates the network's first layer for the 2-4 pieces that moved, instead of rebuilding it at every evaluation. Same moves, about 25% faster. | **+42 ± 14** (1368 games) |
| Pruning | Reverse futility pruning, razoring, futility pruning, late move pruning, SEE pruning (main search and quiescence), internal iterative reduction, with an "improving" flag. Depth-12 tree is 50x smaller. | **+301 ± 43** (352 games) |
| Aspiration windows | Each new depth first searches a narrow window around the last score, and widens it only if the score falls outside. | **+56 ± 16** (1040 games) |

**vs Elo-limited Stockfish, 60+0.6, 28 games each:**

| Stockfish | v0.7 | v0.8 |
|---|---|---|
| 2500 | | **25.5/28 (91%)** |
| 2700 | 35/56 (63%) | **23/28 (82%)** |
| 2900 | 4.5/28 (16%) | **7/28 (25%)** |
| 3100 | 2/28 (7%) | **4.5/28 (16%)** |

**Estimate after step 8: about 2850 on the CCRL-like scale (±100).** Self-play gained about +400, but gains
against a different engine are always smaller than in self-play.

![Strength per step](img/elo_progress.svg)

![Rating estimate](img/ccrl_estimate.svg)

**Showcase game:** [Hema 0.8 vs Stockfish 3100](games/step8.pgn). Hema (White) mates Stockfish 3100 with 41. Rh8#.

![Mate vs Stockfish 3100](img/step8_final.svg)

### The website

Hema now runs in the browser. The engine is compiled to WebAssembly with Emscripten
(`emcmake cmake -S . -B build-web`) and runs in a Web Worker, so there is no server and nothing to
install. It searches about 860k positions per second in the browser, a third of the native speed.

- **Play:** a board styled like chess.com's (cburnett pieces), with drag or click moves, clocks,
  a move list and a sound on each move. Hema's spicy moves get a 🌶 in the move list and a toast.
- **Your rating sets the spice:** the setup dialog asks for your rating and shows the spice level it gives.
- **Score:** each player's wins, draws and losses against Hema are kept in the browser.
- **Hall of Fame:** winners copy a "victory card" (name, rating, spice, PGN) and send it in; entries go in
  `web/data/hall_of_fame.json`. Tiers: Legend (spice 25-40), Master (41-70), Challenger (71-100).
- **Results:** the Stockfish matches and Elo gained per step (`python tools/make_web_data.py`).
- Deployed to GitHub Pages by `.github/workflows/pages.yml` on every push that changes `web/`.

| Setup | Playing |
|---|---|
| ![Setup](img/web_setup.jpg) | ![Play](img/web_play.jpg) |

| Game over | Results page |
|---|---|
| ![Game over](img/web_over.jpg) | ![Results](img/web_results.jpg) |

## Step 9: Strength limit, so friends can win (2026-12-18)

**Why:** even at spice 100 Hema played around 2700, so a 1200 player had no chance. Now the website
asks for your rating and Hema plays at about that level.

**How** (UCI options `UCI_LimitStrength` and `UCI_Elo`, 600-3000):
- **Shallower search:** depth = 1 + (Elo - 600) / 200, so 1 ply at 600 and 11 plies at 2600.
- **Human-like mistakes:** every root move is scored at the same depth, then one is drawn at random with
  weight exp((score - best) / T), where T = (2600 - Elo) / 24 cp. A 1200 setting (T = 58 cp) often picks a
  move half a pawn worse, and sometimes a real blunder.
- **Still spicy:** spicy moves get a small bonus in that draw, so weak Hema prefers fun mistakes
  (sacrifices, attacks) over dull ones. The opening book stays on: gambits at every level.
- Full strength is unchanged (same node count on the fixed test search).

**Calibration** against Stockfish limited to the same rating, 10+0.1:

| Hema set to | First try | Final |
|---|---|---|
| 1400 | 0/40 (T too high) | **36/60 (+70 ± 79)** |
| 2000 | 0/40 | **24.5/60 (-64 ± 91)** |
| 2600 | 20/40 (0 ± 111) | same (no randomness at 2600) |

Stockfish can't be limited below 1320, so the settings under 1300 are extrapolated.

**Website:** a new "Hema's strength" choice: **Fair** (your rating), **Tougher** (+300) or **Full power**
(no limit, about 2850). At limited strength Hema pauses 0.4-1.3 s before moving so it doesn't feel robotic.
The Hall of Fame now ranks by how strong Hema was: Legend (full power), Master (Hema 2000+),
Challenger (below 2000).

**Bug fixed:** Sara (1200) beat Hema on time at 1+0: the browser engine had crashed. Emscripten's default
stack is only 64 KB, and a deep search overflowed it ("memory access out of bounds"). Replaying her
game in a test worker reproduced it at move 10. The fix is an 8 MB stack, and the page now restarts the
engine automatically if it ever crashes. She is the first name in the Hall of Fame.
## Step 10: website redesign, dark mode, premoves

| Setup, dark | Premoves queued while Hema thinks |
|---|---|
| ![Setup in dark mode](img/web2_setup_dark.jpg) | ![Queued premoves](img/web2_premoves.jpg) |

| Light mode | On a phone |
|---|---|
| ![Light mode](img/web2_light.jpg) | ![Mobile](img/web2_mobile.jpg) |

- **Premoves:** on Hema's turn you can move as many pieces as you like (drag or click). They show in red and
  are played one by one after each of Hema's moves, at no clock cost. If one turns out illegal, the whole queue
  is dropped. Right-click or tap an empty square to cancel. Premoved promotions always make a queen.
- **Dark mode:** follows the system setting; the button in the top corner overrides it and is remembered.
- **Redesign:** setup now sits beside the board instead of in a pop-up, one side panel instead of three cards,
  a ten-step spice gauge, and a two-click confirm instead of browser pop-ups for resigning.
- The clock now charges exactly up to the moment a move is made (it was rounded to 0.1 s ticks).
- The Results page only shows matches of the newest tested version.

**Material counter:** each player now shows the pieces they captured, and "+N" for whoever is ahead on the board
(pawn 1, knight and bishop 3, rook 5, queen 9; promotions count). Layout test on a phone with a worst case of 15 captures:

![Material counter](img/web3_material.jpg)

**Win reports:** winners tap "Report my win" instead of copying a card and hunting for a contact. The page posts
the game to a small Netlify form (`inbox/`, project `hemachess-reports`). Reports are checked by hand:
`tools/check_report.py` replays the game and rejects illegal moves, fake mates and results that don't fit.
Wins on time are only flagged, because the moves can't prove them. If sending fails, the victory card is the backup.

![Win report](img/web4_report.jpg)

## Step 11: game report, confetti and flying chilies

| Game report | Hema plays something spicy |
|---|---|
| ![Game report](img/web5_report.jpg) | ![Chilies](img/web5_spicy.jpg) |

Confetti for beating Hema (triggered by hand for this picture):

![Confetti](img/web5_confetti.jpg)

- **Review:** after a game, step through it with the buttons, the arrow keys, the move list or the graph.
- **Report:** Hema searches every position (200k nodes, about 0.15 s each on a laptop, no book or personality) and
  compares winning chances before and after each move.
  - *Brilliant move*: a sacrifice that keeps at least an even game. If already winning, it must force mate.
  - *Good move*: costs under 5 points of winning chance.
  - *Insanely dumb move*: throws away 15 points or more. Anything in between gets no label.
- **Checked on famous games:**

| Game | Marked brilliant | Marked insanely dumb |
|---|---|---|
| Legal's Mate | 6.Nxe5 | 6...Bxd1 |
| Morphy's Opera Game | 10.Nxb5, 16.Qb8+ | 11...Nbd7 |
| Immortal Game | 22.Qf6+ | 16...Bc5 and four more |
| A quiet Ruy Lopez opening | none | none |

- **Spicy alerts now work at every strength.** The engine only signals its gambles at full power, so the page also
  looks for sacrifices itself. At low levels some of those "sacrifices" are just blunders.
- The win report no longer asks for a contact. The tagline is now "the chess engine that loves sacrifices".

**Results page:** it now shows Hema's rating after each step instead of Elo gained, with a rough chess.com number.

![Ratings per step](img/web5_ratings.jpg)

The engine ratings come from the Stockfish matches (give or take 100). The chess.com number is a chain of rough
conversions: Stockfish's fixed ratings are tied to the CCRL list, a forum formula gives FIDE = 0.7 x CCRL + 840,
and chess.com blitz runs about 300 above FIDE. There is no official conversion, so it could easily be 200 off.

## Step 12: "Fair" now means your chess.com rating (v0.9.1)

![Hema's mistakes vs chess.com players](img/human_levels.svg)

**Problem:** the strength setting used the engine rating scale. Measuring it against real players showed the old
levels were about right at 1000-1400, up to 550 points too strong from 1600 up, and far too weak below 800 (the
600 level lost 60-0 to the 1000 level, because the search depth dropped from 3 moves to 1).

**Yardstick:** [336 million chess.com blitz moves](https://www.chess.com/blog/Jordi641/hunting-for-context-in-336-million-blitz-moves),
which give the average centipawn loss for every 100 rating points. `tools/human_level.py` measures Hema the same way:
48-60 games against itself per level, every move scored by Stockfish.

**Change:** a new engine option `HumanElo` (200-3000, chess.com blitz) with its own table of depth and randomness,
used by the website. `UCI_Elo` and full strength are unchanged (same bench signature).

| Hema level | Centipawn loss | Plays like (by loss) | By blunder rate |
|---|---|---|---|
| 400 | 113.8 | 498 | 524 |
| 600 | 98.1 | 671 | 608 |
| 800 | 84.3 | 872 | 763 |
| 1000 | 73.3 | 1083 | 816 |
| 1200 | 69.0 | 1199 | 966 |
| 1500 | 58.7 | 1586 | 1273 |
| 1800 | 58.0 | 1624 | 1276 |
| 2000 | 51.7 | 1925 | 1525 |
| 2200 | 47.5 | 2088 | 1693 |
| 2400 | 37.7 | 2463 | 2329 |
| 2700 | 34.4 | 2631 | 2393 |

The levels were fitted on centipawn loss. By blunder rate Hema looks weaker in the middle of the range. In a
round robin (20 games per pair) every level beat the one below it.

**Limits:** this compares mistakes, not results. Nobody has checked the levels with enough games against real people,
and Hema punishes blunders more reliably than a human, so it may feel stronger than its number.

## Step 13: phones, tablets, big brother openings (v0.9.2)

**Phones and iPads.** On a phone the board now runs edge to edge with the clocks above and below, and the moves
sit in one scrolling line under the board, like the chess.com app. iPads get a bigger board (portrait) or the
desktop layout (landscape). Tested at 390x844 (iPhone), 820x1180 and 1180x820 (iPad).

<img src="img/web6_phone_lookback.jpg" width="234"> <img src="img/web6_phone_report.jpg" width="234">

**During a game:** the arrows (or a tap on a move) show earlier positions while the game goes on; a tap on the
board or "Back to the game" returns. Copy PGN is always in the button row. "Reset match" clears the score.
**Custom time:** separate time and increment for you and for Hema (m:ss allowed, so 1 minute vs 1 second works).

**Game report:** chess.com's classes, renamed: Brilliant, Best, Excellent, Good, Book, Bit sloppy (inaccuracy),
Oops (mistake), "How the hell did you miss this?!" (miss: the opponent just erred and the move gives it back)
and Really dumb (blunder). Thresholds by winning chance lost: 0.5 / 2 / 5 / 10 / 20 points.
Book = everything up to Hema's last book move.

**Big brother openings:** new engine option `BookStyle` (Hema or Brother). `tools/make_brother_book.py` reads
6,270 of his blitz and rapid chess.com games (no bullet, no daily) and keeps every move he played at least twice
and in at least 5% of the games that reached the position, up to move 12: 2,265 moves (src/book_brother.h).
He plays 1.e4 as White (2,940 of 3,117 games), the Sicilian against 1.e4 and 1...Nf6 against 1.d4.
His lines are kept even where an engine prefers something else. Bench unchanged (111,173), perft and tactics pass.

Tagline: "the sacrificing chess engine".

**Later the same day.** New logo: a white knight on an orange tile (web/logo.svg, also the tab and home-screen
icon); spicy moves now show a flame instead of a chili. The brother option is called "Brother (EZZ)".
Hema now talks: a speech bubble with a one-liner when the game reaches certain openings (the French: "Bonjour,
je m'appelle Hema."; declined Smith-Morra: "How dare you decline my gambit?"; Petrov, Alekhine/Pirc, Caro-Kann,
the Fantasy, and "I dare you to eat my pawn." on Hema's gambit moves).
New book lines: Smith-Morra declined (2...e5, 2...d5, 2...e6, 2...Nf6) and, sometimes, the Cochrane Gambit
against the Petrov (4.Nxf7). All new book moves are above -120 cp for Stockfish.

<img src="img/web6_bonjour.jpg" width="208">
