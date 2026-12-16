"""Turn PGN games into Texel-tuning data: "<fen>;<result>" lines (result from white's view).

Keeps "quiet" positions only: not in check, and the move played from it is not a capture or
promotion (so the static eval is meaningful). Skips the opening plies and mate-score positions.
Usage: python tools/extract_positions.py <out.txt> <pgn> [<pgn> ...]
"""
import random
import sys

import chess
import chess.pgn

SKIP_PLIES = 8
KEEP_FRACTION = 0.5  # positions in one game are highly correlated; keep a sample


def main():
    out_path, pgns = sys.argv[1], sys.argv[2:]
    rng = random.Random(7)
    n_games = n_pos = 0
    with open(out_path, "w") as out:
        for path in pgns:
            with open(path) as f:
                while (game := chess.pgn.read_game(f)) is not None:
                    result = {"1-0": "1.0", "0-1": "0.0", "1/2-1/2": "0.5"}.get(game.headers["Result"])
                    if result is None:
                        continue
                    n_games += 1
                    board = game.board()
                    for ply, node in enumerate(game.mainline()):
                        move = node.move
                        quiet = not board.is_check() and not board.is_capture(move) and not move.promotion
                        c = node.comments  # python-chess 2.x: list of comments
                        comment = " ".join(c) if isinstance(c, list) else (c or "")
                        mate = "M" in comment.split("/")[0]
                        if ply >= SKIP_PLIES and quiet and not mate and rng.random() < KEEP_FRACTION:
                            out.write(f"{board.fen()};{result}\n")
                            n_pos += 1
                        board.push(move)
                    if n_games % 2000 == 0:
                        print(f"{n_games} games, {n_pos} positions", flush=True)
    print(f"done: {n_games} games, {n_pos} positions -> {out_path}")


if __name__ == "__main__":
    main()
