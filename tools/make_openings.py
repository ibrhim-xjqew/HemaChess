"""Generate a balanced opening book (EPD) for test matches.

Plays random plies from the start position and keeps positions Stockfish scores
within +-MAX_CP centipawns. Usage: python tools/make_openings.py [count] [plies]
"""
import random
import sys
from pathlib import Path

import chess
import chess.engine

ROOT = Path(__file__).resolve().parent.parent
STOCKFISH = ROOT / "tools" / "bin" / "stockfish.exe"
OUT = ROOT / "tools" / "openings.epd"
MAX_CP = 60


def main():
    count = int(sys.argv[1]) if len(sys.argv) > 1 else 200
    plies = int(sys.argv[2]) if len(sys.argv) > 2 else 8
    rng = random.Random(2026)
    sf = chess.engine.SimpleEngine.popen_uci(str(STOCKFISH))
    seen, out = set(), []
    while len(out) < count:
        b = chess.Board()
        for _ in range(plies):
            moves = list(b.legal_moves)
            if not moves:
                break
            b.push(rng.choice(moves))
        if b.is_game_over() or b.epd() in seen:
            continue
        score = sf.analyse(b, chess.engine.Limit(depth=12))["score"].white().score()
        if score is not None and abs(score) <= MAX_CP:
            seen.add(b.epd())
            out.append(b.epd())
    sf.quit()
    OUT.write_text("\n".join(out) + "\n")
    print(f"wrote {len(out)} openings to {OUT}")


if __name__ == "__main__":
    main()
