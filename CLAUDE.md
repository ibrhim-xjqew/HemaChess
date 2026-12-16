# Chess engine project

## Goal
- A from-scratch chess engine (no forking or copying existing engines) with a risky, attacking personality.
- Master level (about 2200 to 2500 or higher), tuned for blitz and rapid. No classical.
- Side goal: beat my brother (about 2600 blitz, 2400 rapid on chess.com). This likely needs about 2700 on his scale in normal mode. Engine ratings and chess.com ratings are not directly comparable.

## Personality
- Find the best score, then among moves within a margin (start at 0.3 to 0.5 pawns) pick the "spiciest": sacrifices, king attacks, traps where the opponent has only one good reply.
- Never pick a clearly losing move.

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
UCI handles uci, isready, position, `go perft N`, `d`. Plain `go` plays the first legal move (no search yet).
Next: step 2 (alpha-beta, iterative deepening, quiescence, basic eval, time management).
