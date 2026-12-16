"""Eval symmetry test: a position and its colour-mirrored copy must evaluate the same
(eval is from the side to move's view). Catches white/black bugs in eval terms.
Usage: python tests/eval_symmetry.py [count]   (engine path: $HEMA_ENGINE or build/hemachess.exe)
"""
import os
import random
import subprocess
import sys
from pathlib import Path

import chess

ROOT = Path(__file__).resolve().parent.parent
ENGINE = Path(os.environ.get("HEMA_ENGINE", ROOT / "build" / "hemachess.exe"))


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 500
    rng = random.Random(1)
    proc = subprocess.Popen([str(ENGINE)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)

    def ev(fen):
        proc.stdin.write(f"position fen {fen}\neval\n")
        proc.stdin.flush()
        return int(proc.stdout.readline().split()[1])

    bad = 0
    for _ in range(count):
        b = chess.Board()
        for _ in range(rng.randint(5, 120)):
            moves = list(b.legal_moves)
            if not moves:
                break
            b.push(rng.choice(moves))
        if b.is_game_over():
            continue
        a, m = ev(b.fen()), ev(b.mirror().fen())
        if a != m:
            bad += 1
            print(f"ASYMMETRIC {a} vs {m}: {b.fen()}")
    proc.stdin.write("quit\n")
    proc.stdin.flush()
    print("ALL SYMMETRIC" if not bad else f"{bad} FAILED")
    sys.exit(1 if bad else 0)


if __name__ == "__main__":
    main()
