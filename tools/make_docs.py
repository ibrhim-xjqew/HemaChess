"""Documentation helpers: results chart, board diagrams and the "spiciest" game.

  python tools/make_docs.py chart
      Redraw docs/img/results.svg from docs/results.json.
  python tools/make_docs.py spicy <pgn> <tag>
      Find the Hema win with the biggest sustained material sacrifice; save the PGN to
      docs/games/<tag>.pgn and diagrams to docs/img/<tag>_sac.svg and <tag>_final.svg.
  python tools/make_docs.py board "<fen>" <name> [uci_arrow]
      Save a board diagram to docs/img/<name>.svg.
"""
import json
import sys
from pathlib import Path

import chess
import chess.pgn
import chess.svg

ROOT = Path(__file__).resolve().parent.parent
DOCS = ROOT / "docs"
IMG = DOCS / "img"
GAMES = DOCS / "games"
VALUES = {chess.PAWN: 1, chess.KNIGHT: 3, chess.BISHOP: 3, chess.ROOK: 5, chess.QUEEN: 9, chess.KING: 0}

# Reference palette (dataviz skill): one series -> slot 1; text inks; light surface.
SERIES = "#257de0"
TEXT, TEXT2, GRID, SURFACE = "#191919", "#666666", "#e0e0e0", "#ffffff"


def material(board: chess.Board, color: bool) -> int:
    return sum(VALUES[p.piece_type] for p in board.piece_map().values() if p.color == color)


def board_svg(board: chess.Board, path: Path, move: chess.Move | None = None, flip=False):
    arrows = [(move.from_square, move.to_square)] if move else []
    path.write_text(chess.svg.board(board, size=420, arrows=arrows,
                                    orientation=chess.BLACK if flip else chess.WHITE))


def sacrifices(game, me) -> list[tuple[int, int]]:
    """(deficit, ply) for each move by `me` after which it stays >= 2 points below the material
    balance it had before that move, from the opponent's reply on, for 6 plies, and the reply
    captured the piece that moved."""
    board = game.board()
    my_turn_first = board.turn == me
    diffs, moves = [], list(game.mainline_moves())
    for mv in moves:
        board.push(mv)
        diffs.append(material(board, me) - material(board, not me))
    out = []
    for i in range(0 if my_turn_first else 1, len(diffs) - 7, 2):
        before = diffs[i - 1] if i > 0 else material(game.board(), me) - material(game.board(), not me)
        deficit = before - max(diffs[i + 1:i + 7])
        # The opponent must take the piece we just moved (an offered piece, not a blunder elsewhere).
        if deficit >= 2 and moves[i + 1].to_square == moves[i].to_square:
            out.append((deficit, i))
    return out


def count_sacs(pgn_path: str):
    """Sustained sacrifices per player, and how those games ended for the sacrificer."""
    stats = {}
    with open(pgn_path) as f:
        while (game := chess.pgn.read_game(f)) is not None:
            for color, name in ((chess.WHITE, game.headers["White"]), (chess.BLACK, game.headers["Black"])):
                s = stats.setdefault(name, {"games": 0, "sac_games": 0, "won": 0, "drawn": 0, "lost": 0})
                s["games"] += 1
                if sacrifices(game, color):
                    s["sac_games"] += 1
                    res = game.headers["Result"]
                    win = "1-0" if color == chess.WHITE else "0-1"
                    s["won" if res == win else "drawn" if res == "1/2-1/2" else "lost"] += 1
    print(json.dumps(stats, indent=1))


def spicy(pgn_path: str, tag: str, name: str = "Hema"):
    best = None  # (deficit, game, ply of sacrifice)
    quickest = None  # fallback: shortest win
    with open(pgn_path) as f:
        while (game := chess.pgn.read_game(f)) is not None:
            hema_white = game.headers["White"] == name
            if not hema_white and game.headers["Black"] != name:
                continue
            result = game.headers["Result"]
            if result != ("1-0" if hema_white else "0-1"):
                continue
            n = sum(1 for _ in game.mainline_moves())
            if quickest is None or n < quickest[0]:
                quickest = (n, game)
            me = chess.WHITE if hema_white else chess.BLACK
            for deficit, i in sacrifices(game, me):
                if best is None or deficit > best[0]:
                    best = (deficit, game, i)
    if best is None:
        if quickest is None:
            print("no wins found")
            return
        print("no sacrificial win found; using the quickest win")
        # Highlight Hema's last move (the finishing blow).
        n, game = quickest
        best = (0, game, n - 1)
    deficit, game, ply = best
    GAMES.mkdir(parents=True, exist_ok=True)
    IMG.mkdir(parents=True, exist_ok=True)
    (GAMES / f"{tag}.pgn").write_text(str(game) + "\n")

    hema_white = game.headers["White"] == name
    board = game.board()
    moves = list(game.mainline_moves())
    sac_ply = ply
    for mv in moves[:sac_ply]:
        board.push(mv)
    sac_move = moves[sac_ply]
    sac_san = board.san(sac_move)
    move_no = board.fullmove_number
    board_svg(board, IMG / f"{tag}_sac.svg", sac_move, flip=not hema_white)
    for mv in moves[sac_ply:]:
        board.push(mv)
    board_svg(board, IMG / f"{tag}_final.svg", flip=not hema_white)
    print(json.dumps({
        "white": game.headers["White"], "black": game.headers["Black"], "result": game.headers["Result"],
        "opening_fen": game.headers.get("FEN", "startpos"), "plies": len(moves),
        "sacrifice": f"{move_no}{'.' if hema_white else '...'} {sac_san}", "material_down": deficit,
        "termination": game.headers.get("Termination", ""),
    }, indent=1))


def chart():
    data = json.loads((DOCS / "results.json").read_text())
    rows = data["matches"]
    w, row_h, left, right, top = 640, 34, 230, 70, 56
    h = top + row_h * len(rows) + 46
    plot_w = w - left - right
    x = lambda pct: left + plot_w * pct / 100
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {w} {h}" width="{w}" height="{h}" '
           f'font-family="Segoe UI, Arial, sans-serif">',
           f'<rect width="{w}" height="{h}" fill="{SURFACE}"/>',
           f'<text x="16" y="26" font-size="16" font-weight="600" fill="{TEXT}">HemaChess match score by step</text>',
           f'<text x="16" y="44" font-size="12" fill="{TEXT2}">Points scored (%), fastchess, balanced openings. 50% = equal strength.</text>']
    for pct in (0, 25, 50, 75, 100):
        out.append(f'<line x1="{x(pct)}" y1="{top - 4}" x2="{x(pct)}" y2="{top + row_h * len(rows)}" '
                   f'stroke="{GRID}" stroke-width="1"/>')
        out.append(f'<text x="{x(pct)}" y="{top + row_h * len(rows) + 18}" font-size="11" fill="{TEXT2}" '
                   f'text-anchor="middle">{pct}%</text>')
    for i, r in enumerate(rows):
        y = top + i * row_h
        pct = 100 * r["points"] / r["games"]
        label = f'Step {r["step"]} vs {r["opponent"]}'
        out.append(f'<text x="{left - 10}" y="{y + row_h / 2 + 4}" font-size="12" fill="{TEXT}" '
                   f'text-anchor="end">{label}</text>')
        out.append(f'<rect x="{left}" y="{y + 7}" width="{max(plot_w * pct / 100, 2):.1f}" height="{row_h - 14}" '
                   f'rx="4" fill="{SERIES}"><title>{label}: {r["points"]}/{r["games"]} ({r["tc"]})</title></rect>')
        out.append(f'<text x="{x(pct) + 6}" y="{y + row_h / 2 + 4}" font-size="12" fill="{TEXT}">'
                   f'{r["points"]}/{r["games"]}</text>')
    out.append(f'<line x1="{x(50)}" y1="{top - 4}" x2="{x(50)}" y2="{top + row_h * len(rows)}" '
               f'stroke="{TEXT2}" stroke-width="1" stroke-dasharray="4 3"/>')
    out.append("</svg>")
    IMG.mkdir(parents=True, exist_ok=True)
    (IMG / "results.svg").write_text("\n".join(out))
    print("wrote", IMG / "results.svg")


def sac_chart():
    """Share of games with a sacrifice (step 6 tests); static SVG, one series."""
    rows = [("Hema 0.5 (no personality)", 239, 1549), ("Hema 0.6, spice level 25", 327, 1549),
            ("Hema 0.6, spice level 100", 91, 300)]
    w, left, top, bar_h, gap = 640, 210, 52, 28, 14
    h = top + len(rows) * (bar_h + gap) + 30
    scale = (w - left - 70) / 40  # 0..40 %
    svg = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" font-family="Segoe UI, Arial, sans-serif">',
           f'<rect width="{w}" height="{h}" fill="{SURFACE}"/>',
           f'<text x="16" y="26" font-size="16" font-weight="600" fill="{TEXT}">Games with a sacrifice (%)</text>',
           f'<text x="16" y="44" font-size="12" fill="{TEXT2}">Hema offers a piece, it is taken, and Hema stays 2+ points down for 6 plies</text>']
    for k in range(0, 41, 10):
        x = left + k * scale
        svg.append(f'<line x1="{x:.1f}" y1="{top}" x2="{x:.1f}" y2="{h - 26}" stroke="{GRID}"/>')
        svg.append(f'<text x="{x:.1f}" y="{h - 10}" font-size="11" fill="{TEXT2}" text-anchor="middle">{k}</text>')
    for j, (label, n, games) in enumerate(rows):
        y = top + 6 + j * (bar_h + gap)
        pct = 100 * n / games
        svg.append(f'<text x="{left - 10}" y="{y + bar_h / 2 + 4}" font-size="13" fill="{TEXT}" text-anchor="end">{label}</text>')
        svg.append(f'<rect x="{left}" y="{y}" width="{pct * scale:.1f}" height="{bar_h}" rx="4" fill="{SERIES}"/>')
        svg.append(f'<text x="{left + pct * scale + 6:.1f}" y="{y + bar_h / 2 + 4}" font-size="12" fill="{TEXT}">{pct:.0f}% ({n}/{games})</text>')
    svg.append("</svg>")
    IMG.mkdir(parents=True, exist_ok=True)
    (IMG / "step6_sacrifices.svg").write_text("\n".join(svg))


if __name__ == "__main__":
    cmd = sys.argv[1]
    if cmd == "chart":
        chart()
    elif cmd == "spicy":
        spicy(sys.argv[2], sys.argv[3], *sys.argv[4:5])
    elif cmd == "sacchart":
        sac_chart()
    elif cmd == "sacs":
        count_sacs(sys.argv[2])
    elif cmd == "board":
        b = chess.Board(sys.argv[2])
        mv = chess.Move.from_uci(sys.argv[4]) if len(sys.argv) > 4 else None
        IMG.mkdir(parents=True, exist_ok=True)
        board_svg(b, IMG / f"{sys.argv[3]}.svg", mv)
