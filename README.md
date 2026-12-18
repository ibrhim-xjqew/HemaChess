# HemaChess

A chess engine written from scratch in C++20, with a risky, attacking personality.
It plays gambits, looks for sacrifices and king attacks, and never picks a clearly losing move.

![Elo gained per step](docs/img/elo_progress.svg)

- **Strength:** about 2750 on the engine (CCRL-like) scale, measured against Elo-limited Stockfish at 60+0.6. Engine ratings are not chess.com ratings.
- **Style:** among moves close to the best score, it prefers the spiciest one: sacrifices, checks, king attacks, traps.
- **Evaluation:** its own NNUE (768→128x2→1), trained on 10M positions from its own self-play games.

## Features

| Area | What it has |
|---|---|
| Board | Bitboards, magic sliding attacks, legal move generation (perft verified) |
| Search | Iterative deepening, PVS, quiescence, transposition table, killers/history, null move pruning, LMR |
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

![Rating estimate](docs/img/ccrl_estimate.svg)
