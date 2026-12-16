"""Tactics sanity check: the engine must find the same forced mates as Stockfish,
and win material in simple "free piece" positions.

Usage: python tests/tactics.py [movetime_ms]
"""
import os
import sys
from pathlib import Path

import chess
import chess.engine

ROOT = Path(__file__).resolve().parent.parent
ENGINE = Path(os.environ.get("HEMA_ENGINE", ROOT / "build" / "hemachess.exe"))
STOCKFISH = ROOT / "tools" / "bin" / "stockfish.exe"

MATES = [
    "6k1/5ppp/8/8/8/8/8/R5K1 w - - 0 1",
    "r1bqkb1r/pppp1ppp/2n2n2/4p2Q/2B1P3/8/PPPP1PPP/RNB1K1NR w KQkq - 4 4",
    "1k6/ppp5/8/8/8/8/5PPP/3R2K1 w - - 0 1",
    "r2qkb1r/pp2nppp/3p4/2pNN1B1/2BnP3/3P4/PPP2PPP/R2bK2R w KQkq - 1 1",
    "r1b3kr/ppp1Bp1p/1b6/n2P4/2p3q1/2Q2N2/P4PPP/RN2R1K1 w - - 1 1",
    "6k1/5ppp/8/8/8/8/5PPP/3RR1K1 b - - 0 1",  # black to move: no mate, sanity
    "5rk1/pp4pp/4p3/2R3Q1/3n4/2q4r/P1P2PPP/5RK1 b - - 1 1",
]
# (fen, expected best move)
WIN_MATERIAL = [
    ("4k3/8/8/3q4/8/8/3R4/3K4 w - - 0 1", "d2d5"),
    ("r3k3/8/8/8/8/8/8/4K2R w - - 0 1", None),  # just must not crash/lose
    ("6k1/5ppp/8/4n3/8/8/5PPP/4R1K1 w - - 0 1", "e1e5"),
]


def mate_in(score: chess.engine.PovScore):
    return score.relative.mate()


def main():
    movetime = int(sys.argv[1]) if len(sys.argv) > 1 else 3000
    hema = chess.engine.SimpleEngine.popen_uci(str(ENGINE))
    sf = chess.engine.SimpleEngine.popen_uci(str(STOCKFISH))
    fails = 0

    for fen in MATES:
        board = chess.Board(fen)
        ref = sf.analyse(board, chess.engine.Limit(depth=22))
        got = hema.analyse(board, chess.engine.Limit(time=movetime / 1000))
        want, have = mate_in(ref["score"]), mate_in(got["score"])
        ok = want == have if want is not None else have is None or have < 0
        fails += not ok
        print(f"{'ok  ' if ok else 'FAIL'} mate sf={want} hema={have} "
              f"move={got['pv'][0].uci() if got.get('pv') else '-'}  {fen}")

    for fen, expected in WIN_MATERIAL:
        board = chess.Board(fen)
        got = hema.play(board, chess.engine.Limit(time=movetime / 1000))
        ok = expected is None or got.move.uci() == expected
        fails += not ok
        print(f"{'ok  ' if ok else 'FAIL'} move={got.move.uci()} expected={expected}  {fen}")

    hema.quit()
    sf.quit()
    print("ALL PASSED" if not fails else f"{fails} FAILED")
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
