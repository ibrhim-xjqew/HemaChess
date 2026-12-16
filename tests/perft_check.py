"""Cross-check engine perft against python-chess on random positions.

Usage: python tests/perft_check.py [num_positions] [depth]
Reports the first mismatching move (per-move divide) so bugs are easy to locate.
"""
import random
import subprocess
import sys
from pathlib import Path

import chess

ENGINE = Path(__file__).resolve().parent.parent / "build" / "hemachess.exe"


def py_divide(board: chess.Board, depth: int) -> dict[str, int]:
    def perft(b: chess.Board, d: int) -> int:
        if d == 1:
            return b.legal_moves.count()
        n = 0
        for m in b.legal_moves:
            b.push(m)
            n += perft(b, d - 1)
            b.pop()
        return n

    out = {}
    for m in board.legal_moves:
        board.push(m)
        out[m.uci()] = perft(board, depth - 1) if depth > 1 else 1
        board.pop()
    return out


def engine_divide(proc, fen: str, depth: int) -> dict[str, int]:
    proc.stdin.write(f"position fen {fen}\ngo perft {depth}\n")
    proc.stdin.flush()
    out = {}
    while True:
        line = proc.stdout.readline().strip()
        if line.startswith("Nodes searched"):
            return out
        if ":" in line:
            mv, n = line.split(":")
            out[mv] = int(n)


def random_position(rng: random.Random) -> chess.Board:
    b = chess.Board()
    for _ in range(rng.randint(0, 80)):
        moves = list(b.legal_moves)
        if not moves:
            break
        # Prefer captures/promotions/castling sometimes to reach tricky positions.
        special = [m for m in moves if b.is_capture(m) or m.promotion or b.is_castling(m)]
        b.push(rng.choice(special if special and rng.random() < 0.3 else moves))
    return b


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 300
    depth = int(sys.argv[2]) if len(sys.argv) > 2 else 3
    rng = random.Random(42)
    proc = subprocess.Popen([str(ENGINE)], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            stderr=subprocess.DEVNULL, text=True)
    failures = 0
    for i in range(count):
        board = random_position(rng)
        fen = board.fen()
        expected, got = py_divide(board, depth), engine_divide(proc, fen, depth)
        if expected != got:
            failures += 1
            print(f"MISMATCH {fen}")
            for mv in sorted(set(expected) | set(got)):
                if expected.get(mv) != got.get(mv):
                    print(f"  {mv}: python-chess={expected.get(mv)} engine={got.get(mv)}")
            if failures >= 5:
                break
    proc.stdin.write("quit\n")
    proc.stdin.flush()
    print(f"{count} positions, depth {depth}: {'ALL MATCH' if not failures else f'{failures} FAILED'}")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
