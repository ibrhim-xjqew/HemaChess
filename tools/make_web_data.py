"""Build web/data/results.json for the website's Results page from docs/results.json.

Usage: python tools/make_web_data.py
Shows the latest Stockfish result per level at 60+0.6, plus the Elo gained per step.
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

steps = [
    {"label": "3 · memory + move order", "elo": 282},
    {"label": "4 · null move", "elo": 110},
    {"label": "4 · late move reductions", "elo": 124},
    {"label": "5 · tuned evaluation", "elo": 87},
    {"label": "6 · spicy personality", "elo": -17},
    {"label": "7 · neural network", "elo": 171},
    {"label": "8 · faster network updates", "elo": 42},
    {"label": "8 · smarter pruning", "elo": 301},
    {"label": "8 · aspiration windows", "elo": 56},
]

out = ROOT / "web/data/results.json"
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text(json.dumps({"stockfish": stockfish, "steps": steps}, indent=1), encoding="utf-8")
fame = ROOT / "web/data/hall_of_fame.json"
if not fame.exists():
    fame.write_text("[]\n", encoding="utf-8")
print(f"wrote {out}: {len(stockfish)} Stockfish levels, {len(steps)} steps")
