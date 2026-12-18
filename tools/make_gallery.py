"""Visual documentation: repertoire boards, a repertoire map, progress and personality charts,
a gallery of winning sacrifices, and a filmstrip of a showcase game. Writes docs/img/* and
docs/GALLERY.md.

Usage: python tools/make_gallery.py <test pgn files...>   (games where "Spice" is Hema 0.6)
"""
import sys
from pathlib import Path

import chess
import chess.pgn
import chess.svg

sys.path.insert(0, str(Path(__file__).resolve().parent))
from make_docs import GRID, SERIES, SURFACE, TEXT, TEXT2, sacrifices  # noqa: E402

ROOT = Path(__file__).resolve().parent.parent
IMG = ROOT / "docs" / "img"
GAL = IMG / "gallery"
DOC = ROOT / "docs" / "GALLERY.md"

# (file, title, SAN moves, Hema plays white?, caption)
REPERTOIRE = [
    ("rep_scotch_gambit", "Scotch Gambit", "e4 e5 Nf3 Nc6 d4 exd4 Bc4", True,
     "4.Bc4: develop and attack f7 instead of taking back the pawn."),
    ("rep_max_lange", "Max Lange Attack", "e4 e5 Nf3 Nc6 d4 exd4 Bc4 Nf6 O-O Bc5 e5 d5 exf6 dxc4 Re1+ Be6 Ng5",
     True, "9.Ng5: a wild Scotch Gambit line where both kings feel the heat."),
    ("rep_smith_morra", "Smith-Morra Gambit", "e4 c5 d4 cxd4 c3 dxc3 Nxc3", True,
     "A pawn for fast development and open lines against the Sicilian."),
    ("rep_leonhardt", "Leonhardt Gambit", "e4 d5 exd5 Qxd5 Nc3 Qa5 b4", True,
     "4.b4!? offers a second pawn to chase the queen and open the b-file."),
    ("rep_fantasy", "Caro-Kann: Fantasy Variation", "e4 c6 d4 d5 f3", True,
     "3.f3: keep the big centre and invite complications."),
    ("rep_milner_barry", "French: Milner-Barry Gambit",
     "e4 e6 d4 d5 e5 c5 c3 Nc6 Nf3 Qb6 Bd3 cxd4 cxd4 Bd7 O-O Nxd4 Nxd4 Qxd4 Nc3", True,
     "The d-pawn is gone, but White leads in development."),
    ("rep_austrian", "Pirc: Austrian Attack", "e4 d6 d4 Nf6 Nc3 g6 f4", True,
     "Four pawns in the centre, aiming at e5 and the black king."),
    ("rep_caro_black", "Black: Caro-Kann (Classical)", "e4 c6 d4 d5 Nc3 dxe4 Nxe4 Bf5", False,
     "Solid structure, bishop outside the pawn chain."),
    ("rep_modern_black", "Black: Modern Defense", "d4 g6 c4 Bg7 Nc3 d6", False,
     "Let White build a centre, then hit it."),
]


def board_file(board, path, lastmove=None, arrows=(), flip=False, size=300):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(chess.svg.board(board, size=size, lastmove=lastmove, arrows=list(arrows),
                                    check=board.king(board.turn) if board.is_check() else None,
                                    orientation=chess.BLACK if flip else chess.WHITE))


def repertoire(md):
    md.append("## Opening repertoire\n")
    rows = []
    for name, title, sans, white, caption in REPERTOIRE:
        b = chess.Board()
        last = None
        for san in sans.split():
            last = b.push_san(san)
        board_file(b, GAL / f"{name}.svg", lastmove=last, flip=not white, size=260)
        rows.append(f"![{title}](img/gallery/{name}.svg)<br>**{title}**<br>{caption}")
    md += table(rows, 3)
    md.append("![Repertoire map](img/repertoire_map.svg)\n")


def table(cells, cols):
    out = ["| " + " | ".join([" "] * cols) + " |", "|" + "---|" * cols]
    for i in range(0, len(cells), cols):
        row = cells[i:i + cols] + [" "] * (cols - len(cells[i:i + cols]))
        out.append("| " + " | ".join(row) + " |")
    return out + [""]


def svg_text(x, y, s, size=13, color=TEXT, anchor="start", weight="400"):
    return (f'<text x="{x}" y="{y}" font-size="{size}" fill="{color}" text-anchor="{anchor}" '
            f'font-weight="{weight}">{s}</text>')


def repertoire_map():
    """Tree: Hema's first move as White, the opponent's reply, and the chosen line."""
    rows = [("1...e5", "Scotch Gambit 4.Bc4 (3 of 4) / Scotch 4.Nxd4"),
            ("1...c5", "Smith-Morra Gambit 2.d4 cxd4 3.c3"),
            ("1...d5", "Leonhardt Gambit 4.b4 (after 2...Qxd5 3.Nc3 Qa5)"),
            ("1...c6", "Fantasy 3.f3, with 2-3 sub-variations per reply"),
            ("1...e6", "Advance + Milner-Barry Gambit 6.Bd3"),
            ("1...d6 / 1...g6", "Austrian Attack f4 (or 150 Attack Be3)"),
            ("1...Nf6", "Alekhine: Four Pawns Attack"),
            ("others", "engine plays on its own")]
    w, h, top, step = 720, 70 + len(rows) * 40, 60, 40
    s = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" font-family="Segoe UI, Arial, sans-serif">',
         f'<rect width="{w}" height="{h}" fill="{SURFACE}"/>',
         svg_text(16, 28, "HemaChess as White: 1.e4 and then...", 16, weight="600")]
    root_y = top + (len(rows) - 1) * step / 2
    s.append(f'<rect x="16" y="{root_y - 16}" width="70" height="32" rx="6" fill="{SERIES}"/>')
    s.append(svg_text(51, root_y + 5, "1.e4", 14, "#ffffff", "middle", "600"))
    for i, (reply, line) in enumerate(rows):
        y = top + i * step
        s.append(f'<path d="M86 {root_y} C 130 {root_y}, 130 {y}, 170 {y}" fill="none" stroke="{GRID}" stroke-width="2"/>')
        s.append(f'<rect x="170" y="{y - 14}" width="120" height="28" rx="6" fill="none" stroke="{SERIES}" stroke-width="1.5"/>')
        s.append(svg_text(230, y + 5, reply, 13, TEXT, "middle", "600"))
        s.append(f'<line x1="290" y1="{y}" x2="310" y2="{y}" stroke="{GRID}" stroke-width="2"/>')
        s.append(svg_text(318, y + 5, line, 13, TEXT2 if reply == "others" else TEXT))
    s.append("</svg>")
    (IMG / "repertoire_map.svg").write_text("\n".join(s))


def bar_chart(path, title, subtitle, rows, unit="", vmin=0, vmax=None, ticks=5):
    """Horizontal bars (one series). rows: (label, value, note). Supports negative values."""
    vmax = vmax if vmax is not None else max(v for _, v, _ in rows) * 1.15
    w, left, top, bh, gap = 680, 230, 58, 26, 12
    h = top + len(rows) * (bh + gap) + 32
    span = vmax - vmin
    sx = lambda v: left + (v - vmin) / span * (w - left - 120)  # noqa: E731
    s = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" font-family="Segoe UI, Arial, sans-serif">',
         f'<rect width="{w}" height="{h}" fill="{SURFACE}"/>',
         svg_text(16, 26, title, 16, weight="600"), svg_text(16, 44, subtitle, 12, TEXT2)]
    for k in range(ticks + 1):
        v = vmin + span * k / ticks
        s.append(f'<line x1="{sx(v):.1f}" y1="{top}" x2="{sx(v):.1f}" y2="{h - 28}" stroke="{GRID}"/>')
        s.append(svg_text(f"{sx(v):.1f}", h - 12, f"{v:+.0f}" if vmin < 0 else f"{v:.0f}", 11, TEXT2, "middle"))
    for j, (label, v, note) in enumerate(rows):
        y = top + 6 + j * (bh + gap)
        x0, x1 = sorted((sx(0), sx(v)))
        s.append(svg_text(left - 10, y + bh / 2 + 4, label, 13, TEXT, "end"))
        s.append(f'<rect x="{x0:.1f}" y="{y}" width="{max(x1 - x0, 1):.1f}" height="{bh}" rx="4" fill="{SERIES}"/>')
        s.append(svg_text(f"{max(x1, sx(0)) + 6:.1f}", y + bh / 2 + 4, f"{v:+.0f}{unit} {note}".strip()
                          if vmin < 0 else f"{v:.0f}{unit} {note}".strip(), 12))
    s.append("</svg>")
    path.write_text("\n".join(s))


def loss_chart(log_path, out_path):
    """Validation loss per epoch of NNUE training (line, one series)."""
    pts = []
    for line in Path(log_path).read_text().splitlines():
        if line.startswith("epoch"):
            parts = line.split()
            pts.append((int(parts[1]), float(parts[parts.index("valid") + 1])))
    w, h, left, top, bottom = 640, 300, 70, 56, 40
    ymin, ymax = 0.0090, 0.0130
    xmax = max(e for e, _ in pts)
    sx = lambda e: left + (e - 1) / (xmax - 1) * (w - left - 30)  # noqa: E731
    sy = lambda v: top + (ymax - min(v, ymax)) / (ymax - ymin) * (h - top - bottom)  # noqa: E731
    s = [f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" font-family="Segoe UI, Arial, sans-serif">',
         f'<rect width="{w}" height="{h}" fill="{SURFACE}"/>',
         svg_text(16, 26, "NNUE training: prediction error on unseen positions", 16, weight="600"),
         svg_text(16, 44, "10M self-play positions, 20 epochs, 2.6 minutes on 16 CPU threads. Lower is better.", 12, TEXT2)]
    for k in range(5):
        v = ymin + (ymax - ymin) * k / 4
        s.append(f'<line x1="{left}" y1="{sy(v):.1f}" x2="{w - 30}" y2="{sy(v):.1f}" stroke="{GRID}"/>')
        s.append(svg_text(left - 8, sy(v) + 4, f"{v:.4f}", 11, TEXT2, "end"))
    for e in range(1, xmax + 1, 3):
        s.append(svg_text(f"{sx(e):.1f}", h - bottom + 18, str(e), 11, TEXT2, "middle"))
    s.append(svg_text((left + w - 30) / 2, h - 6, "epoch", 11, TEXT2, "middle"))
    path = " ".join(f"{'M' if i == 0 else 'L'}{sx(e):.1f} {sy(v):.1f}" for i, (e, v) in enumerate(pts))
    s.append(f'<path d="{path}" fill="none" stroke="{SERIES}" stroke-width="2"/>')
    for e, v in pts:
        s.append(f'<circle cx="{sx(e):.1f}" cy="{sy(v):.1f}" r="4" fill="{SERIES}" stroke="{SURFACE}" stroke-width="2"/>')
    e, v = pts[-1]
    s.append(svg_text(f"{sx(e) - 6:.1f}", sy(v) - 10, f"{v:.4f}", 12, TEXT, "end"))
    s.append("</svg>")
    Path(out_path).write_text("\n".join(s))


def charts(md):
    log = ROOT / "docs" / "data" / "nnue1_train.log"
    if log.exists():
        loss_chart(log, IMG / "nnue_training.svg")
    md.append("## Progress and personality in numbers\n")
    bar_chart(IMG / "elo_progress.svg", "Strength gained per step (self-play SPRT, Elo)",
              "Each bar: the new step vs the step before, 10+0.1. Total since step 2: about +1156.",
              [("Step 3: hash table + ordering", 282, ""), ("Step 4a: null move pruning", 110, ""),
               ("Step 4b: late move reductions", 124, ""), ("Step 5: tuned evaluation", 87, ""),
               ("Step 6: personality (level 25)", -17, "(price of style)"),
               ("Step 7: NNUE evaluation", 171, ""),
               ("Step 8a: incremental NNUE", 42, ""),
               ("Step 8b: pruning (RFP, LMP, futility, SEE)", 301, ""),
               ("Step 8c: aspiration windows", 56, "")],
              vmin=-50, vmax=350, ticks=8)
    bar_chart(IMG / "ccrl_estimate.svg", "Estimated rating (CCRL-like scale, vs Elo-limited Stockfish)",
              "Calibration matches at 60+0.6; error bars about +-100.",
              [("Step 2", 2070, "(10+0.1, rough)"), ("Step 3", 2450, ""), ("Step 4", 2650, ""),
               ("Step 5", 2725, "(derived: step 4 + 77)"), ("Step 6, level 25", 2710, "(derived: -17)"),
               ("Step 7, NNUE", 2750, "(35/56 vs SF 2700, 4.5/28 vs SF 2900)"),
               ("Step 8, search", 2850, "(23/28 vs SF 2700, 7/28 vs SF 2900)")],
              vmin=0, vmax=3000, ticks=6)
    bar_chart(IMG / "spice_cost.svg", "Spice level: Elo cost vs Hema 0.5",
              "SpiceLevel 25 is the default; OpponentElo picks the level from the player's rating.",
              [("Level 25 (vs 2600+)", -17, "+-13"), ("Level 100 (vs ~1000)", -180, "+-34")],
              vmin=-200, vmax=0, ticks=4)
    bar_chart(IMG / "spice_swaps.svg", "How often the personality changes the move",
              "Share of Hema's moves where a spicier move replaced the engine's first choice.",
              [("First try (rejected, -92 Elo)", 7, ""), ("Level 25", 1, ""), ("Level 100", 10, "")],
              unit="%", vmin=0, vmax=12, ticks=6)
    cells = ["![NNUE training](img/nnue_training.svg)", "![Step 7 showcase](img/step7_sac.svg)",
             "![Elo per step](img/elo_progress.svg)", "![Rating estimate](img/ccrl_estimate.svg)",
             "![Spice cost](img/spice_cost.svg)", "![Spice swaps](img/spice_swaps.svg)",
             "![Sacrifices](img/step6_sacrifices.svg)", "![Match scores](img/results.svg)"]
    md += table(cells, 2)


def sacrifice_gallery(md, pgns, n=9):
    found = []
    for path in pgns:
        with open(path) as f:
            while (g := chess.pgn.read_game(f)) is not None:
                me = chess.WHITE if g.headers["White"] == "Spice" else chess.BLACK
                if g.headers["Black"] != "Spice" and me == chess.BLACK:
                    continue
                if g.headers["Result"] != ("1-0" if me == chess.WHITE else "0-1"):
                    continue
                moves = list(g.mainline_moves())
                for deficit, i in sacrifices(g, me):
                    b = g.board()
                    for m in moves[:i]:
                        b.push(m)
                    if b.fullmove_number > 40:
                        continue
                    found.append((-deficit, len(moves) - i, g, i, b.copy(), moves[i], me))
    found.sort(key=lambda t: (t[0], t[1]))
    md.append("## Sacrifice gallery\n")
    md.append("Winning sacrifices by Hema 0.6 in step 6 test games (the arrow is the sacrifice; "
              "\"down\" = material Hema stays behind for at least 6 plies).\n")
    cells, used = [], set()
    for neg_def, left, g, i, b, mv, me in found:
        key = (g.headers.get("Round"), g.headers.get("FEN"))
        if key in used:
            continue
        used.add(key)
        k = len(cells) + 1
        san = b.san(mv)
        num = f"{b.fullmove_number}{'.' if b.turn == chess.WHITE else '...'}"
        board_file(b, GAL / f"sac_{k}.svg", arrows=[chess.svg.Arrow(mv.from_square, mv.to_square, color="#d64545")]
                   if hasattr(chess.svg, "Arrow") else [(mv.from_square, mv.to_square)],
                   flip=me == chess.BLACK, size=260)
        pgn = ROOT / "docs" / "games" / f"gallery_sac_{k}.pgn"
        g.headers["White"] = g.headers["White"].replace("Spice", "Hema 0.6").replace("Step5", "Hema 0.5")
        g.headers["Black"] = g.headers["Black"].replace("Spice", "Hema 0.6").replace("Step5", "Hema 0.5")
        pgn.write_text(str(g) + "\n")
        cells.append(f"![{num}{san}](img/gallery/sac_{k}.svg)<br>**{num} {san}!** down {-neg_def}, "
                     f"won {left // 2 + 1} moves later ([game](games/{pgn.name}))")
        if len(cells) >= n:
            break
    md += table(cells, 3)


def filmstrip(md, pgn_path, title, plies):
    g = chess.pgn.read_game(open(pgn_path))
    me = chess.WHITE if "0.6" in g.headers["White"] else chess.BLACK
    moves = list(g.mainline_moves())
    md.append(f"## Filmstrip: {title}\n")
    cells = []
    for k, ply in enumerate(plies):
        b = g.board()
        for m in moves[:ply]:
            b.push(m)
        last = moves[ply - 1]
        b2 = b.copy()
        b2.pop()
        label = f"{b2.fullmove_number}{'.' if b2.turn == chess.WHITE else '...'} {b2.san(last)}"
        board_file(b, GAL / f"film_{k}.svg", lastmove=last, flip=me == chess.BLACK, size=240)
        cells.append(f"![{label}](img/gallery/film_{k}.svg)<br>**{label}**")
    md += table(cells, 3)


def main():
    pgns = sys.argv[1:]
    md = ["# HemaChess gallery", "",
          "Generated by `tools/make_gallery.py`. Boards are SVG; click a game link to open the PGN in "
          "En Croissant.", ""]
    repertoire(md)
    repertoire_map()
    charts(md)
    if pgns:
        sacrifice_gallery(md, pgns)
    showcase = ROOT / "docs" / "games" / "step6_sac.pgn"
    g = chess.pgn.read_game(open(showcase))
    n = sum(1 for _ in g.mainline_moves())
    # After 27.Nf4+, 28.Rd5+!!, 28...Qxd5, 29.Qc8+, 32.Ne7+, and the final mate.
    plies = [p for p in (53, 55, 56, 57, 63, n) if p <= n]
    filmstrip(md, showcase, "28. Rd5+!! and the king hunt (Hema 0.6 vs Hema 0.5)", plies)
    DOC.write_text("\n".join(md) + "\n", encoding="utf-8")
    print("wrote", DOC)


if __name__ == "__main__":
    main()
