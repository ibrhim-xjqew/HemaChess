"""How human is each strength level? Average centipawn loss and blunder rate per player name in a PGN.

Usage: python tools/human_level.py games.pgn [more.pgn ...] [--nodes 60000] [--workers 12]
Compares with chess.com blitz players (336M moves of 3+0 blitz, read off the chart in
https://www.chess.com/blog/Jordi641/hunting-for-context-in-336-million-blitz-moves).
Use games between equal levels, from the normal start position, like human rating pools.
"""
import argparse
import re
from collections import defaultdict
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import chess
import chess.engine
import chess.pgn

SF = Path(__file__).resolve().parent / "bin" / "stockfish.exe"
CAP = 1000   # scores are clipped to +-10 pawns, so a missed mate does not count as 300 pawns

# chess.com blitz rating -> (average centipawn loss, % of moves losing 100 cp or more)
RATINGS = list(range(450, 2851, 100))
CP_LOSS = [120.2, 107.0, 99.7, 91.9, 85.6, 79.6, 74.6, 70.6, 67.3, 64.5, 62.0, 59.4, 57.5, 55.5, 53.4, 51.1,
           48.5, 45.8, 43.0, 40.1, 38.0, 36.0, 34.0, 32.3, 29.2]
BLUNDERS = [33.9, 30.7, 28.6, 26.4, 24.6, 22.9, 21.5, 20.3, 19.3, 18.5, 17.7, 16.9, 16.3, 15.6, 15.0, 14.3,
            13.5, 12.6, 11.7, 10.9, 10.2, 9.5, 8.9, 8.3, 7.3]


def rating(x, curve):
    """chess.com rating whose players score x on this (falling) curve."""
    if x >= curve[0]:
        return f"<{RATINGS[0]}"
    for i in range(1, len(curve)):
        if x >= curve[i]:
            return f"{RATINGS[i] - 100 * (x - curve[i]) / (curve[i - 1] - curve[i]):.0f}"
    return f">{RATINGS[-1]}"


def losses(job):
    """(player, loss) for every move of some games."""
    games, nodes = job
    out = []
    with chess.engine.SimpleEngine.popen_uci(str(SF)) as sf:
        sf.configure({"Hash": 32, "Threads": 1})
        for white, black, moves in games:
            board = chess.Board()
            score = lambda: (sf.analyse(board, chess.engine.Limit(nodes=nodes))["score"].white().score(mate_score=100000)
                             if not board.is_game_over() else
                             (0 if not board.is_checkmate() else (-100000 if board.turn else 100000)))
            clip = lambda s: max(-CAP, min(CAP, s))
            before = clip(score())
            for uci in moves:
                mover = board.turn
                board.push_uci(uci)
                after = clip(score())
                out.append((white if mover else black, max(0, before - after if mover else after - before)))
                before = after
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("pgn", nargs="+")
    ap.add_argument("--nodes", type=int, default=60000)
    ap.add_argument("--workers", type=int, default=12)
    a = ap.parse_args()

    games = []
    for path in a.pgn:
        with open(path, encoding="utf-8") as f:
            while (g := chess.pgn.read_game(f)) is not None:
                if g.headers.get("FEN"):
                    raise SystemExit("games must start from the normal position")
                games.append((g.headers["White"], g.headers["Black"], [m.uci() for m in g.mainline_moves()]))

    table = defaultdict(list)
    jobs = [(games[i::a.workers * 4], a.nodes) for i in range(a.workers * 4)]
    with ProcessPoolExecutor(a.workers) as pool:
        for part in pool.map(losses, jobs):
            for name, loss in part:
                table[name].append(loss)

    print(f"{'player':12} {'moves':>6} {'cp loss':>8} {'blunders':>9}   chess.com by loss / by blunders")
    for name in sorted(table, key=lambda n: -sum(table[n]) / len(table[n])):
        v = table[name]
        loss, bad = sum(v) / len(v), 100 * sum(x >= 100 for x in v) / len(v)
        print(f"{name:12} {len(v):6} {loss:8.1f} {bad:8.1f}%   {rating(loss, CP_LOSS)} / {rating(bad, BLUNDERS)}")


if __name__ == "__main__":
    main()
