# Chess engine project

## Goal
- A from-scratch chess engine (no forking or copying existing engines) with a risky, attacking personality.
- Master level (about 2200 to 2500 or higher), tuned for blitz and rapid. No classical.
- Side goal: beat my brother (about 2600 blitz, 2400 rapid on chess.com). This likely needs about 2700 on his scale in normal mode. Engine ratings and chess.com ratings are not directly comparable.

## Personality
- Find the best score, then among moves within a margin (start at 0.3 to 0.5 pawns) pick the "spiciest": sacrifices, king attacks, traps where the opponent has only one good reply.
- Never pick a clearly losing move.
- Opening repertoire (via own opening book in step 6). White plays 1.e4:
  - vs 1...e5: Scotch Game 1.e4 e5 2.Nf3 Nc6 3.d4, incl. Scotch Gambit 3...exd4 4.Bc4
  - vs 1...c5 (Sicilian): Smith-Morra Gambit 1.e4 c5 2.d4 cxd4 3.c3
  - vs 1...d5 (Scandinavian): Leonhardt Gambit 1.e4 d5 2.exd5 Qxd5 3.Nc3 Qa5 4.b4
  Black: Caro-Kann vs 1.e4, Modern Defense (...g6) vs everything else (assumed; user didn't object).
  Prefer creative, risky, spicy lines (gambits) over the sharpest theoretical main lines.

## Workflow rules
- Only one engine exe: build\hemachess.exe (the user loads it in En Croissant). Dev and baseline builds go in the scratchpad, never extra exes in the project.
- Before replacing build\hemachess.exe, check whether it is running; if so, tell the user to stop playing first.
- Keep docs/JOURNAL.md updated each step, with images (docs/img) and notable games (docs/games).

## About me
- I know Python and C++, and took an intro AI course (COE 292).
- Vibe coding: you do most of the coding. Explain briefly and keep answers concise.

## Setup
- Windows x64, VS Code
- C++20 engine, Python test scripts
- MSYS2 (g++), CMake, Ninja, Git with a private GitHub repo
- GUI: Cute Chess or En Croissant
- Testing: perft, python-chess, fastchess (SPRT), Stockfish as a benchmark opponent

## Layout
src/ (board, movegen, search, eval, personality, uci), tests/, tools/

## Build order
1. Bitboards and legal move generation
2. Alpha-beta, iterative deepening, quiescence search, basic eval, UCI
3. Transposition table and move ordering
4. Null move pruning, late move reductions
5. Tapered eval with Texel tuning
6. Personality layer
7. Optional: NNUE

## Rule
No change is accepted unless it passes perft or wins test matches.

## Status
Environment set up. Toolchain is WinLibs MinGW-w64 GCC 15.2 at C:\mingw64 (not MSYS2), CMake 4.1, Ninja 1.13, Python 3.14 + python-chess 2.0.
fastchess and Stockfish live in tools/bin (gitignored). Build: `cmake -S . -B build -G Ninja; cmake --build build` (or Ctrl+Shift+B in VS Code).
GUI: En Croissant installed.

Step 1 done: bitboards (magics searched at startup), legal movegen, make/unmake, Zobrist keys. Perft verified:
- `build\hemachess.exe perftsuite [quick]` (also `ctest --test-dir build`): 6 standard positions, about 610M nodes, about 170 Mnps.
- `python tests\perft_check.py [n] [depth]`: divide cross-check against python-chess on random positions.

Step 2 done: iterative deepening, PVS alpha-beta, check extension, mate distance pruning, quiescence (captures, queen promos, check evasions),
MVV-LVA ordering, draw detection (50-move, repetition, bare minors). Eval: hand-made tapered material + formula PSTs + mobility + bishop pair
(src/eval.cpp, to be replaced by Texel tuning in step 5). Search runs in a thread so UCI `stop` works; time = left/30 + 0.75*inc, hard cap 3x.
- `hemachess bench [depth]`: fixed-depth node count signature (depth 6 = 17,711,468 nodes at step 2).
- `python tests\tactics.py`: mates must match Stockfish.
- `.\tools\match.ps1 -Elo 2000` or `-Base old.exe [-Sprt]`: fastchess matches with tools/openings.epd (made by tools/make_openings.py).
Step 2 results at 10+0.1: 35.5/40 vs SF UCI_Elo 1500, 24/40 vs SF UCI_Elo 2000 (about +70, big error bars). No time losses.
Note: En Croissant locks build\hemachess.exe while loaded; ask the user to stop playing instead of renaming it.

Step 3 done: TT (Hash option), TT-move/MVV-LVA/killers/history ordering, captures-only qsearch generator.
SPRT vs step 2: +282 ± 42. 32.5/40 vs SF 2000, 18/40 vs SF 2500. Bench depth 6 = 3,962,229 nodes.
Testing flow: build dev in scratchpad (`cmake -B <scratchpad>\build-dev`), `$env:HEMA_ENGINE` for tactics.py,
`tools\match.ps1 -New <dev exe> -Base <old exe> -Sprt`, then rebuild build\hemachess.exe only when the user isn't playing.
Elo checkpoint after step 3 (60+0.6 vs SF UCI_Elo): about 2450.

Step 4 done: null move pruning (+110 ± 24) and LMR (+124 ± 25), each SPRT-tested. Bench depth 8 = 2,016,983 nodes.
Elo after step 4: about 2650 (13/28 vs SF 2700, 4.5/28 vs SF 2900 at 60+0.6).

Step 5 done: eval is linear weights (src/eval.h Param enum) incl. passed/doubled/isolated pawns, rook files,
king shield, king-zone attacks. Tuned on 1.38M quiet positions from 40k self-play games:
make_openings.py -> fastchess self-play (nodes=12000) -> tools/extract_positions.py -> `hemachess tune <file>`
(writes src/eval_weights.h). SPRT vs step 4: +87 ± 22 (10+0.1), +77 ± 32 at 60+0.6 (400 games). 12/28 vs SF 2700, 3/28 vs SF 2900 at 60+0.6 (noisy).
Bench depth 8 = 1,739,138 nodes. Tests: perft, tests/eval_symmetry.py, tests/tactics.py.
Step 6 done: opening book (book/repertoire.txt -> python tools/make_book.py -> src/book_data.h; UCI OwnBook)
and personality (src/personality.cpp + choose_spicy in search.cpp): spicy root moves re-searched with a null
window, played if within the margin; traps +100; contempt 20. SpiceLevel 25..100 or OpponentElo sets it
(margin 30..150 cp, never below -100 by choice). Cost vs step 5: -17 +/- 13 at level 25 (SPRT, 1546 games),
-180 at level 100. Test matches use option.OwnBook=false. tools/make_docs.py sacs/sacchart count sacrifices.
Bench depth 8 = 1,739,131 nodes. Version 0.6. Book: 129 lines, Hema picks between sub-variations (weights).
Contempt is off in analysis (go infinite). Visual docs: python tools/make_gallery.py <test pgns> -> docs/GALLERY.md
(repertoire boards, charts, sacrifice gallery, filmstrip); the user wants lots of images in docs.
Step 7 done: NNUE 768->128x2->1 (src/nnue.cpp inference, full refresh per eval; src/nnue_train.cpp trainer;
src/datagen.cpp). Pipeline: 14x hemachess gen <out> 10000 10000 <seed> -> hemachess train 20 <files> (from
project root, writes src/nnue_weights.h; touch src/nnue.cpp so ninja rebuilds). 10M positions, 2.6 min training.
+171 +/- 33 vs old eval (SPRT), +168 at 60+0.6, 35/56 vs SF 2700 at 60+0.6: about 2750. UseNNUE option. Version 0.7.
Step 8 done (v0.8): incremental NNUE accumulator in Position (+42), RFP/razoring/futility/LMP/SEE pruning/IIR (+301),
aspiration windows (+56). 82% vs SF 2700, 25% vs SF 2900, 16% vs SF 3100 at 60+0.6: about 2850. Bench depth 8 = 111,173.
Website in web/ (GitHub Pages, deployed by .github/workflows/pages.yml; private repo ibrhim-xjqew/HemaChess, Pro plan):
engine built with Emscripten (C:\emsdk; run C:\emsdk\emsdk_env.ps1, then emcmake cmake -S . -B (scratch)\build-web -G Ninja
and cmake --build (scratch)\build-web, which writes web/engine/). Runs in a Web Worker, synchronous search (no threads).
Bump ENGINE_VERSION in web/app.js and the ?v= tags in index.html when engine/app files change (cache busting).
Hall of fame: winners send a victory card; add it to web/data/hall_of_fame.json. tools/make_web_data.py builds web/data/results.json.
Step 9 done (v0.9): UCI_LimitStrength/UCI_Elo (search.cpp weak_choice: depth 1+(Elo-600)/200, softmax T=(2600-Elo)/24 cp,
spice bonus). Calibrated vs SF UCI_Elo 1400/2000/2600 at 10+0.1 (within +-80). Web: Fair/Tougher(+300)/Full power; Hall of Fame tiers by Hema strength.
Wasm needs -sSTACK_SIZE=8MB (64 KB default crashed deep searches). Page auto-restarts a crashed engine worker.
Step 10 done (web only, engine still v0.9): premoves (S.premoves queue, shown() = real position + queue), dark mode
(data-theme on <html>, localStorage hema.theme), redesign with the setup form in the side panel. Material counter (renderMaterial). Asset tags are ?v=1.5; review.js has its own tag in the app.js import.
Win reports: the win screen posts to a Netlify form (inbox/, project hemachess-reports, deployed from a copy of inbox/ only, never the repo).
Read them with the Netlify connector (get-submissions), save outside the repo, run python tools/check_report.py <file> [--add]. Never publish IP addresses.
Game review (web/review.js): after a game, step with arrows/clicks; report judges each move with 200k-node searches
(brilliant = sound sacrifice, good < 5 points of winning chance lost, "insanely dumb" >= 15). isSacrifice also triggers the chili effect.
Step 12 done (v0.9.1): engine option HumanElo (200..3000, chess.com blitz; table HUMAN_LEVELS in search.cpp), used by the website's
Fair/Tougher instead of UCI_Elo. Calibrated with tools/human_level.py (cp loss vs 336M chess.com moves): self-play PGN from startpos with the book.
The "hema" field in win reports is now on the chess.com scale. Web build: EMSDK=C:/emsdk EM_CONFIG=C:/emsdk/.emscripten cmake --build (scratch)/build-web in Git Bash.
Step 13 (v0.9.2): phone/iPad layout, look back during a game, custom clocks per side, Reset match, chess.com-style report
classes with fun names, BookStyle option (Brother = his openings from tools/make_brother_book.py <pgn> AnaPapaYla; his games
are in %APPDATA%\org.encroissant.app\db). Tagline: "the sacrificing chess engine". Local preview: .claude/launch.json "web".
Don't call the engine "spicy" in taglines; "spicy" is only for its moves and the Spice gauge.
Next: bigger net / more data, more search (singular extensions, continuation history). Ideas parked: brother-prep from his chess.com games,
custom GUI after the engine is complete (GUI should set OpponentElo from the player's rating).
