"""Smoke test: the engine answers the UCI handshake via python-chess."""
import sys
from pathlib import Path

import chess.engine

ENGINE = Path(__file__).resolve().parent.parent / "build" / "hemachess.exe"

engine = chess.engine.SimpleEngine.popen_uci(str(ENGINE))
print("OK:", engine.id.get("name"))
engine.quit()
sys.exit(0)
