# HemaChess

A chess engine written from scratch in C++20, with a risky, attacking personality.
It plays gambits, looks for sacrifices and king attacks, and never picks a clearly losing move.

![Elo gained per step](docs/img/elo_progress.svg)

- **Play it:** https://ibrhim-xjqew.github.io/HemaChess/ (runs in the browser, nothing to install)
- **Strength:** about 2850 on the engine (CCRL-like) scale, measured against Elo-limited Stockfish at 60+0.6. Engine ratings are not chess.com ratings.
- **Style:** among moves close to the best score, it prefers the spiciest one: sacrifices, checks, king attacks, traps.
- **Evaluation:** its own NNUE (768→128x2→1), trained on 10M positions from its own self-play games.

## Features

| Area | What it has |
|---|---|
| Board | Bitboards, magic sliding attacks, legal move generation (perft verified) |
| Search | Iterative deepening, PVS, aspiration windows, quiescence, transposition table, killers/history, null move pruning, LMR, reverse futility, razoring, futility, late move pruning, SEE pruning, IIR |
| Evaluation | NNUE by default; Texel-tuned hand-made eval as fallback (`UseNNUE=false`) |
| Personality | Spicy move choice, trap bonus, contempt; `SpiceLevel` 25..100 or `OpponentElo` |
| Opening book | Own repertoire: Scotch Gambit, Smith-Morra, Leonhardt Gambit (White); Caro-Kann, Modern (Black) |
| Protocol | UCI, works in En Croissant, Cute Chess, fastchess |

## UCI options

| Option | Default | Meaning |
|---|---|---|
| Hash | 16 | Transposition table size in MB |
| UseNNUE | true | Neural-network eval (false = hand-made eval) |
| OwnBook | true | Play the built-in repertoire |
| Personality | true | Spicy move choice and contempt |
| SpiceLevel | 25 | 25 = slight spice, 100 = wild (never below about -1 pawn) |
| OpponentElo | 0 | If set, picks SpiceLevel automatically (2600+ → 25, 1000 → 100) |
| UCI_LimitStrength | false | Play weaker, at about UCI_Elo |
| UCI_Elo | 1500 | 600..3000, calibrated against Stockfish at 1400, 2000, 2600 |

## Build and test

Windows, GCC (MinGW-w64), CMake, Ninja:

```powershell
cmake -S . -B build -G Ninja; cmake --build build
build\hemachess.exe perftsuite quick
build\hemachess.exe bench 8
python tests\tactics.py
```

Training pipeline (step 7): `hemachess gen <out> <games>` makes self-play data,
`hemachess train <epochs> <files...>` writes `src/nnue_weights.h`.

## Website

`web/` is the playable site: the engine compiled to WebAssembly (`emcmake cmake -S . -B build-web; cmake --build build-web`
writes `web/engine/`), a board, clocks, a rating-based spice level, a Hall of Fame (`web/data/hall_of_fame.json`)
and a results page (`python tools/make_web_data.py`). GitHub Pages deploys it on every push.

## Documentation

- [docs/JOURNAL.md](docs/JOURNAL.md): every development step with results, charts and showcase games.
- [docs/GALLERY.md](docs/GALLERY.md): repertoire boards, sacrifice gallery, filmstrip.
- [docs/games](docs/games): PGNs of notable games.

| Step | Change | Elo gain |
|---|---|---|
| 1 | Bitboards, legal movegen | perft exact |
| 2 | Alpha-beta, quiescence, basic eval, UCI | first playing version |
| 3 | Transposition table, move ordering | +282 |
| 4 | Null move pruning, LMR | +234 |
| 5 | Texel-tuned eval | +87 |
| 6 | Opening book, personality | -17 (price of style) |
| 7 | NNUE | +171 |
| 8 | Incremental NNUE, pruning, aspiration windows | +42, +301, +56 |
| 9 | Strength limit (UCI_Elo) for human opponents | calibrated ±80 |

![Rating estimate](docs/img/ccrl_estimate.svg)
