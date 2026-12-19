"""Build web/data/results.json for the website's Results page from docs/results.json.

Usage: python tools/make_web_data.py
Shows the latest Stockfish result per level at 60+0.6, plus Hema's rating after each step.
"""
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
data = json.loads((ROOT / "docs/results.json").read_text(encoding="utf-8-sig"))

latest = {}
for m in data["matches"]:
    hit = re.match(r"Stockfish (\d+)", m["opponent"])
    if not hit or m["tc"] != "60+0.6":
        continue
    elo = int(hit.group(1))
    step = m["step"]
    if elo not in latest or float(re.sub(r"\D", "", step) or 0) >= float(re.sub(r"\D", "", latest[elo]["step"]) or 0):
        latest[elo] = m

stockfish = [
    {"opponent": f"Stockfish {elo}", "games": m["games"], "points": m["points"], "tc": m["tc"],
     "version": "0." + re.sub(r"\D", "", m["step"])}
    for elo, m in sorted(latest.items())
]

# Rating after each step, measured against Stockfish at fixed ratings (docs/JOURNAL.md), about +-100.
# Steps 5 and 6 are derived from the match against the version before.
RATINGS = [
    (2, "First version that plays", 2070),
    (3, "Remembers positions", 2450),
    (4, "Skips hopeless moves", 2650),
    (5, "Tuned sense of position", 2725),
    (6, "Risky personality", 2710),
    (7, "Neural network", 2750),
    (8, "Faster, smarter search", 2850),
]


def chesscom_blitz(elo):
    """Very rough. Stockfish's UCI_Elo is anchored to the CCRL list; FIDE = 0.7 * CCRL + 840 is a
    formula from the TalkChess forum; chess.com blitz is about 300 above FIDE for titled players."""
    return round((0.7 * elo + 840 + 300) / 50) * 50


steps = [{"step": n, "label": label, "elo": elo, "chesscom": chesscom_blitz(elo)} for n, label, elo in RATINGS]

out = ROOT / "web/data/results.json"
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(json.dumps({"stockfish": stockfish, "steps": steps}, indent=1), encoding="utf-8")
fame = ROOT / "web/data/hall_of_fame.json"
if not fame.exists():
    fame.write_text("[]\n", encoding="utf-8")
print(f"wrote {out}: {len(stockfish)} Stockfish levels, {len(steps)} steps")
