// Game review: finds sacrifices, judges every move with the engine, and throws confetti.
// No page state in here, so it can be tested on its own.
import { Chess } from './vendor/chess.js';

export const VALUE = { p: 1, n: 3, b: 3, r: 5, q: 9, k: 0 };

// Material won by playing capture m, if both sides keep recapturing on that square
// with their cheapest piece and stop when it no longer pays.
function exchange(c, m) {
  c.move(m);
  const cost = (x) => (x.piece === 'k' ? 100 : VALUE[x.piece]);
  const back = c.moves({ verbose: true }).filter((x) => x.captured && x.to === m.to).sort((a, b) => cost(a) - cost(b))[0];
  const reply = back ? Math.max(0, exchange(c, back)) : 0;
  c.undo();
  return VALUE[m.captured] - reply;
}

// True if the move leaves a piece (not a pawn) that the opponent can win for at least 1 point net
// (so a piece for two pawns counts, an even trade does not).
export function isSacrifice(move) {
  const c = new Chess(move.after);
  let best = 0;
  for (const m of c.moves({ verbose: true })) if (m.captured && m.captured !== 'p') best = Math.max(best, exchange(c, m));
  return best - (move.captured ? VALUE[move.captured] : 0) >= 1;
}

const NODES = 200000;   // per position: about 0.15 s on a laptop

// Winning chance in percent for a centipawn score.
export const winChance = (cp) => 100 / (1 + Math.exp(-0.00368 * Math.max(-2000, Math.min(2000, cp))));

// Verdict for one move, with chess.com's thresholds. before/after: the mover's winning chance
// (0..100) with best play and after the move. prev: the opponent's move just before, if any:
// { loss, before } with before = the opponent's winning chance before their move.
//   brilliant: a sound sacrifice that keeps at least an even game (when already completely
//   winning, only a sacrifice that forces mate counts)
//   best / excellent / good / inaccuracy / mistake / dumb (blunder): by the chance lost
//   miss: the opponent just made a mistake and this move gives the gift straight back
export function judge(move, before, after, onlyMove, prev) {
  const loss = Math.max(0, before - after);
  let kind = loss < 0.5 ? 'best' : loss < 2 ? 'excellent' : loss < 5 ? 'good'
    : loss < 10 ? 'inaccuracy' : loss < 20 ? 'mistake' : 'dumb';
  if (loss < 3 && after >= 45 && (before < 97 || (after === 100 && !move.san.endsWith('#'))) && !onlyMove && isSacrifice(move)) kind = 'brilliant';
  if (prev && prev.loss >= 10 && loss >= 8) {
    const was = 100 - prev.before;            // what this side had before the opponent's mistake
    if (after >= was - 10) kind = 'miss';     // worse than that is a blunder of its own
  }
  return { kind, loss };
}

// moves: verbose chess.js history. Calls progress(fraction), then done(review) or fail().
// review: { white: [white's winning chance at each position], notes: [{kind, loss, best}] per move }
export function analyse(moves, version, { progress, done, fail }) {
  const worker = new Worker('engine-worker.js?v=' + version);
  const send = (s) => worker.postMessage(s);
  const n = moves.length, white = [], best = [];
  let i = 0, cp = 0;
  const stop = () => worker.terminate();

  const next = () => {
    progress(i / (n + 1));
    if (i > n) { stop(); done(summarise()); return; }
    const c = new Chess(i ? moves[i - 1].after : moves[0].before);
    if (c.isCheckmate() || c.isStalemate() || c.isInsufficientMaterial()) {
      white.push(c.isCheckmate() ? (c.turn() === 'w' ? 0 : 100) : 50);
      best.push(null);
      i++; next();
      return;
    }
    const played = moves.slice(0, i).map((m) => m.lan).join(' ');
    send('position startpos' + (played ? ' moves ' + played : ''));
    send('go nodes ' + NODES);
  };
  const summarise = () => {
    const notes = [];
    moves.forEach((m, k) => {
      const mine = (w) => (m.color === 'w' ? w : 100 - w);
      const c = new Chess(m.before);
      const asBest = best[k] === m.lan;
      const after = mine(white[k + 1]), before = asBest ? after : Math.max(mine(white[k]), after);
      let san = null;
      if (!asBest && best[k]) {
        try { san = c.move({ from: best[k].slice(0, 2), to: best[k].slice(2, 4), promotion: best[k][4] }).san; c.undo(); } catch { }
      }
      notes.push({ ...judge(m, before, after, c.moves().length === 1, notes[k - 1]), before, best: san });
    });
    return { white, notes };
  };

  worker.onmessage = (e) => {
    const line = String(e.data);
    const s = line.match(/ score (cp|mate) (-?\d+)/);
    if (s) cp = s[1] === 'cp' ? +s[2] : +s[2] > 0 ? 10000 : -10000;
    if (!line.startsWith('bestmove')) return;
    const turn = i ? (moves[i - 1].color === 'w' ? 'b' : 'w') : moves[0].color;
    const chance = Math.abs(cp) === 10000 ? (cp > 0 ? 100 : 0) : winChance(cp);
    white.push(turn === 'w' ? chance : 100 - chance);
    best.push(line.split(' ')[1]);
    i++; next();
  };
  worker.onerror = () => { stop(); fail(); };
  // Neutral analysis: no book, no personality, no contempt, full strength.
  for (const o of ['OwnBook value false', 'Personality value false', 'Contempt value 0', 'UCI_LimitStrength value false']) send('setoption name ' + o);
  next();
  return stop;
}

// Average accuracy (0 to 100) of one color: 100 for a perfect move, falling fast with the loss.
export function accuracy(moves, notes, color) {
  const a = notes.filter((_, k) => moves[k].color === color).map((x) => 100 * Math.exp(-0.045 * x.loss));
  return a.length ? Math.round(a.reduce((s, x) => s + x, 0) / a.length) : null;
}

const calm = () => matchMedia('(prefers-reduced-motion: reduce)').matches;

// Confetti over the whole page. The canvas is a popover so it sits above the game-over dialog.
export function confetti() {
  const cv = document.createElement('canvas');
  if (calm() || !cv.showPopover) return;
  cv.className = 'confetti';
  cv.popover = 'manual';
  document.body.append(cv);
  cv.showPopover();
  const W = cv.width = innerWidth, H = cv.height = innerHeight, g = cv.getContext('2d');
  const colors = ['#ff7050', '#f5c518', '#8fc45a', '#4fc3d9', '#f2f2f2', '#c58cf0'];
  const bits = Array.from({ length: 170 }, (_, i) => {
    const left = i % 2, a = (left ? -1 : -2.14) + (Math.random() - 0.5) * 0.9, v = (0.55 + Math.random() * 0.75) * Math.sqrt(H) * 46;
    return { x: left ? 0 : W, y: H * 0.75, vx: Math.cos(a) * v * Math.min(1, W / 900 + 0.25), vy: Math.sin(a) * v,
      w: 6 + Math.random() * 6, h: 9 + Math.random() * 8, r: Math.random() * 6, vr: (Math.random() - 0.5) * 14, c: colors[i % colors.length] };
  });
  let t0 = 0, last = 0;
  const frame = (t) => {
    if (!t0) t0 = last = t;
    const dt = Math.min(0.04, (t - last) / 1000); last = t;
    g.clearRect(0, 0, W, H);
    g.globalAlpha = Math.max(0, Math.min(1, (4200 - (t - t0)) / 900));
    for (const b of bits) {
      b.vy += 1150 * dt; b.vx *= 1 - 1.1 * dt; b.vy *= 1 - 1.3 * dt;
      b.x += b.vx * dt; b.y += b.vy * dt; b.r += b.vr * dt;
      g.save(); g.translate(b.x, b.y); g.rotate(b.r); g.scale(1, Math.cos(b.r * 1.7));
      g.fillStyle = b.c; g.fillRect(-b.w / 2, -b.h / 2, b.w, b.h); g.restore();
    }
    if (t - t0 < 4200) requestAnimationFrame(frame); else cv.remove();
  };
  requestAnimationFrame(frame);
}

// A handful of chilies bursting out of a board square (x, y: 0..7 from the top left).
export function chiliBurst(board, x, y) {
  if (calm()) return;
  for (let i = 0; i < 12; i++) {
    const d = document.createElement('div');
    d.className = 'chili-bit';
    d.innerHTML = '<svg><use href="#i-chili"/></svg>';
    d.style.left = x * 12.5 + 3 + '%'; d.style.top = y * 12.5 + 3 + '%';
    board.append(d);
    const a = (i / 12) * Math.PI * 2 + Math.random() * 0.4, r = 130 + Math.random() * 170, turn = (Math.random() - 0.5) * 500;
    d.animate([
      { transform: 'translate(0, 0) scale(.3)', opacity: 1 },
      { transform: `translate(${Math.cos(a) * r}%, ${Math.sin(a) * r - 60}%) rotate(${turn / 2}deg) scale(1)`, opacity: 1, offset: 0.45 },
      { transform: `translate(${Math.cos(a) * r * 1.4}%, ${Math.sin(a) * r * 1.3 + 160}%) rotate(${turn}deg) scale(.8)`, opacity: 0 },
    ], { duration: 1300 + Math.random() * 400, easing: 'cubic-bezier(.2,.7,.4,1)' }).onfinish = () => d.remove();
  }
}
