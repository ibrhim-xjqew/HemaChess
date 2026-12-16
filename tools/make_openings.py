"""Generate a balanced opening book (EPD) for test matches and self-play data.

Plays random plies from the start position and keeps positions Stockfish scores
within +-max_cp centipawns.
Usage: python tools/make_openings.py [count] [plies] [out] [depth] [max_cp] [workers]
Defaults: 200 positions, 8 plies, tools/openings.epd, depth 12, 60 cp, 1 worker.
"""
import random
import sys
import threading
from pathlib import Path

import chess
import chess.engine

ROOT = Path(__file__).resolve().parent.parent
STOCKFISH = ROOT / "tools" / "bin" / "stockfish.exe"


def main():
    args = sys.argv[1:] + [None] * 6
    count = int(args[0] or 200)
    plies = int(args[1] or 8)
    out_path = Path(args[2] or ROOT / "tools" / "openings.epd")
    depth = int(args[3] or 12)
    max_cp = int(args[4] or 60)
    workers = int(args[5] or 1)

    lock = threading.Lock()
    seen, out = set(), []

    def work(seed):
        rng = random.Random(seed)
        sf = chess.engine.SimpleEngine.popen_uci(str(STOCKFISH))
        while True:
            with lock:
                if len(out) >= count:
                    break
            b = chess.Board()
            for _ in range(plies):
                moves = list(b.legal_moves)
                if not moves:
                    break
                b.push(rng.choice(moves))
            if b.is_game_over():
                continue
            score = sf.analyse(b, chess.engine.Limit(depth=depth))["score"].white().score()
            if score is None or abs(score) > max_cp:
                continue
            with lock:
                if b.epd() not in seen and len(out) < count:
                    seen.add(b.epd())
                    out.append(b.epd())
                    if len(out) % 1000 == 0:
                        print(f"{len(out)} openings", flush=True)
        sf.quit()

    threads = [threading.Thread(target=work, args=(2026 + i,)) for i in range(workers)]
    for t in threads:
        t.start()
    for t in threads:
        t.join()
    out_path.write_text("\n".join(out) + "\n")
    print(f"wrote {len(out)} openings to {out_path}")


if __name__ == "__main__":
    main()
