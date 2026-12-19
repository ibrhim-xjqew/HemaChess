"""Check win reports before they go into the Hall of Fame.

  python tools/check_report.py report.json          check only
  python tools/check_report.py report.json --add    also add the valid ones to web/data/hall_of_fame.json

report.json holds one report or a list: the fields sent by the website (or a pasted victory card).
Keep it outside the repo, because it may contain the player's contact. The contact is never copied over.

Checks that the moves are legal, the result fits the final position, and it is a win for the player.
A loss on time can't be proven from the moves, so those are marked for a closer look.
"""
import io
import json
import sys
from pathlib import Path

import chess
import chess.pgn

HALL = Path(__file__).resolve().parent.parent / "web" / "data" / "hall_of_fame.json"
REASONS = {"by checkmate", "on time"}


def check(r):
    """Returns (problems, warnings, clean entry)."""
    bad, warn = [], []
    try:
        game = chess.pgn.read_game(io.StringIO(r["pgn"]))
        entry = {
            "name": str(r["name"]).strip()[:24],
            "rating": int(r["rating"]),
            "hema": "full" if r["hema"] == "full" else int(r["hema"]),
            "spice": int(r["spice"]),
            "tc": str(r["tc"])[:8],
            "color": r["color"],
            "date": str(r["date"])[:10],
            "reason": r["reason"],
            "moves": int(r["moves"]),
            "pgn": r["pgn"],
        }
    except (KeyError, TypeError, ValueError) as e:
        return [f"missing or broken field: {e!r}"], warn, None
    if game is None:
        return ["no game in the PGN"], warn, None
    if game.errors:
        bad.append(f"illegal or unreadable moves: {game.errors[0]}")
    if game.headers.get("FEN"):
        bad.append("does not start from the normal position")
    if entry["color"] not in ("white", "black"):
        return bad + ["unknown color"], warn, None

    board = game.end().board()
    n = len(board.move_stack)
    player = chess.WHITE if entry["color"] == "white" else chess.BLACK
    if n != entry["moves"]:
        bad.append(f"says {entry['moves']} moves, the game has {n}")
    if game.headers.get("Result") != ("1-0" if player else "0-1"):
        bad.append("the result is not a win for the player")
    if entry["reason"] not in REASONS:
        bad.append(f"Hema can't lose this way: {entry['reason']}")
    elif entry["reason"] == "by checkmate":
        if not board.is_checkmate() or board.turn == player:
            bad.append("the final position is not a checkmate by the player")
    else:
        warn.append("won on time: the moves can't prove it")
        if board.turn == player:
            bad.append("it was the player's turn, so Hema's clock was not running")
    if n < 20:
        warn.append(f"very short game ({n} half-moves)")
    return bad, warn, entry


def main():
    args = [a for a in sys.argv[1:] if a != "--add"]
    if len(args) != 1:
        sys.exit(__doc__)
    text = Path(args[0]).read_text(encoding="utf-8")
    reports = json.loads(text[min(i for i in (text.find("{"), text.find("[")) if i >= 0):])
    reports = reports if isinstance(reports, list) else [reports]
    hall = json.loads(HALL.read_text(encoding="utf-8"))
    added = 0
    for r in reports:
        bad, warn, entry = check(r)
        dup = entry and any(e["pgn"] == entry["pgn"] for e in hall)
        status = "REJECT" if bad else "DUPLICATE" if dup else "OK"
        print(f"{status:9} {str(r.get('name'))!r}, rating {r.get('rating')}, Hema {r.get('hema')}, {r.get('reason')}")
        for line in bad + warn:
            print("          -", line)
        if status == "OK" and "--add" in sys.argv:
            hall.append(entry)
            added += 1
    if added:
        HALL.write_text(json.dumps(hall, indent=1, ensure_ascii=False) + "\n", encoding="utf-8", newline="\n")
        print(f"Added {added} to {HALL.name}. Commit and push to publish.")


if __name__ == "__main__":
    main()
