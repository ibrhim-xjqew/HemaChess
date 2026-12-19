import { Chess } from './vendor/chess.js';
import { VALUE, isSacrifice, analyse, accuracy, confetti, chiliBurst } from './review.js?v=1.3';

const $ = (id) => document.getElementById(id);
const FILES = 'abcdefgh';
const ENGINE_VERSION = '0.9.1';  // bump to make browsers fetch a new engine build

// ---------- state ----------
const S = {
  chess: new Chess(),
  you: 'w',            // player's color
  flipped: false,
  name: '', elo: 1200, spice: 81, tcLabel: '3+2',
  clock: { w: 180000, b: 180000 }, inc: 2000,
  running: false, lastTick: 0,
  over: false, gameId: 0,
  sel: null, pieces: new Map(), spicyPly: new Set(),
  pendingSpice: false,
  premoves: [],        // queued {from, to}, played one by one after Hema's moves
};

// Same mapping as the engine's OpponentElo option: 2600+ -> 25, 1000 -> 100.
const spiceFor = (elo) => Math.max(25, Math.min(100, Math.round(100 - (elo - 1000) * 75 / 1600)));

// ---------- engine (Web Worker running the WebAssembly build) ----------
let worker = null;
function startEngine() {
  if (worker) worker.terminate();
  worker = new Worker('engine-worker.js?v=' + ENGINE_VERSION);
  worker.onmessage = (e) => onEngine(String(e.data));
  // If the engine ever crashes, restart it and ask again, so Hema never "freezes" on its clock.
  worker.onerror = () => {
    startEngine();
    if (!S.over && S.running && S.chess.turn() !== S.you) askEngine();
  };
  send('uci');
  send(`setoption name OpponentElo value ${S.elo}`);
  send(`setoption name UCI_LimitStrength value ${S.strength ? 'true' : 'false'}`);
  if (S.strength) send(`setoption name HumanElo value ${S.strength}`);
}
const send = (cmd) => worker.postMessage(cmd);

function onEngine(line) {
  if (line.startsWith('info string spice')) S.pendingSpice = true;
  if (!line.startsWith('bestmove')) return;
  const uci = line.split(' ')[1];
  if (S.over || S.chess.turn() === S.you || !uci || uci === '(none)') return;
  $('thinking').classList.remove('on');
  const spicy = S.pendingSpice;
  S.pendingSpice = false;
  const game = S.gameId;
  const go = () => {
    if (game !== S.gameId || S.over || S.chess.turn() === S.you) return;
    $('thinking').classList.remove('on');
    play({ from: uci.slice(0, 2), to: uci.slice(2, 4), promotion: uci[4] }, spicy);
  };
  // At limited strength the search is tiny: pause a moment so Hema doesn't move instantly.
  const pause = S.strength && S.clock[S.chess.turn()] > 20000
    ? Math.max(0, 400 + Math.random() * 900 - (performance.now() - S.askedAt)) : 0;
  if (pause) { $('thinking').classList.add('on'); setTimeout(go, pause); } else go();
}

function askEngine() {
  if (S.over) return;
  S.pendingSpice = false;
  S.askedAt = performance.now();
  $('thinking').classList.add('on');
  const moves = S.chess.history({ verbose: true }).map((m) => m.lan).join(' ');
  send('position startpos' + (moves ? ' moves ' + moves : ''));
  send(`go wtime ${Math.round(S.clock.w)} btime ${Math.round(S.clock.b)} winc ${S.inc} binc ${S.inc}`);
}

// ---------- board ----------
const board = $('board');
let drag = null;
let R = null;          // review state after a game: { moves, ply, at, notes, white, stop }
function xy(sq) {
  const f = FILES.indexOf(sq[0]), r = +sq[1] - 1;
  return S.flipped ? [7 - f, r] : [f, 7 - r];
}
function sqAt(clientX, clientY) {
  const b = board.getBoundingClientRect();
  const x = Math.floor((clientX - b.left) / b.width * 8), y = Math.floor((clientY - b.top) / b.height * 8);
  if (x < 0 || x > 7 || y < 0 || y > 7) return null;
  const f = S.flipped ? 7 - x : x, r = S.flipped ? y : 7 - y;
  return FILES[f] + (r + 1);
}
const place = (el, sq) => { const [x, y] = xy(sq); el.style.transform = `translate(${x * 100}%, ${y * 100}%)`; };

function drawSquares() {
  board.querySelectorAll('.sq').forEach((e) => e.remove());
  for (let r = 0; r < 8; r++) for (let f = 0; f < 8; f++) {
    const sq = FILES[f] + (r + 1);
    const d = document.createElement('div');
    d.className = 'sq ' + ((f + r) % 2 ? 'l' : 'd');
    d.dataset.sq = sq;
    const [x, y] = xy(sq);
    d.style.left = x * 12.5 + '%'; d.style.top = y * 12.5 + '%';
    d.style.setProperty('--c', (f + r) % 2 ? 'var(--light)' : 'var(--dark)');
    if (x === 0) d.insertAdjacentHTML('beforeend', `<span class="coord r">${r + 1}</span>`);
    if (y === 7) d.insertAdjacentHTML('beforeend', `<span class="coord f">${FILES[f]}</span>`);
    board.prepend(d);
  }
  S.pieces.forEach((el, sq) => place(el, sq));
  highlight();
}

// The position being looked at: an earlier one while reviewing, else the live game.
const pos = () => (R ? R.at : S.chess);

// The position shown on the board: the one above with the queued premoves applied.
function shown() {
  const v = new Map();
  for (const row of pos().board()) for (const p of row) if (p) v.set(p.square, p.color + p.type.toUpperCase());
  for (const { from, to } of S.premoves) {
    const code = v.get(from);
    if (!code) continue;
    v.delete(from);
    v.set(to, code[1] === 'P' && '18'.includes(to[1]) ? code[0] + 'Q' : code);
    if (code[1] === 'K' && from[0] === 'e' && 'cg'.includes(to[0])) {   // castling: bring the rook too
      const [rf, rt] = to[0] === 'g' ? ['h' + to[1], 'f' + to[1]] : ['a' + to[1], 'd' + to[1]];
      if (v.get(rf) === code[0] + 'R') { v.delete(rf); v.set(rt, code[0] + 'R'); }
    }
  }
  return v;
}

// Make the piece elements match shown(), reusing elements so nothing flickers.
function sync(animate = false) {
  const want = shown(), spare = [];
  for (const [sq, el] of S.pieces) if (want.get(sq) !== el.dataset.p) { spare.push(el); S.pieces.delete(sq); }
  for (const [sq, code] of want) if (!S.pieces.has(sq)) {
    const i = spare.findIndex((e) => e.dataset.p === code);
    let el = i >= 0 ? spare.splice(i, 1)[0] : null;
    const glide = animate && el;
    if (!el) {
      el = document.createElement('div');
      el.className = 'pc'; el.dataset.p = code;
      el.innerHTML = `<img src="pieces/${code}.svg" alt="${code}" draggable="false">`;
      board.appendChild(el);
    }
    el.classList.remove('drag');
    if (!glide) el.style.transition = 'none';
    place(el, sq);
    if (!glide) requestAnimationFrame(() => (el.style.transition = ''));
    S.pieces.set(sq, el);
  }
  spare.forEach((el) => el.remove());
  if (drag && S.pieces.get(drag.sq) !== drag.el) drag = null;   // the dragged piece is gone
}

function highlight() {
  board.querySelectorAll('.sq').forEach((d) => d.classList.remove('last', 'sel', 'check', 'pre'));
  board.querySelectorAll('.dot, .mk').forEach((d) => d.remove());
  const last = R ? R.moves[R.ply - 1] : S.chess.history({ verbose: true }).at(-1);
  const at = (sq) => board.querySelector(`.sq[data-sq="${sq}"]`);
  if (last) { at(last.from).classList.add('last'); at(last.to).classList.add('last'); }
  if (pos().inCheck()) {
    for (const row of pos().board()) for (const p of row)
      if (p && p.type === 'k' && p.color === pos().turn()) at(p.square).classList.add('check');
  }
  if (last && R?.notes?.[R.ply - 1].kind) {          // verdict badge in the corner of the square
    const [x, y] = xy(last.to);
    board.insertAdjacentHTML('beforeend', mark(R.notes[R.ply - 1].kind));
    board.lastElementChild.style.cssText = `left:${x * 12.5 + 7.4}%;top:${y * 12.5 + 0.4}%`;
  }
  for (const m of S.premoves) { at(m.from).classList.add('pre'); at(m.to).classList.add('pre'); }
  if (S.sel) {
    at(S.sel).classList.add('sel');
    const v = shown();
    const targets = myTurn() ? S.chess.moves({ square: S.sel, verbose: true }).map((m) => [m.to, m.captured])
      : premoveTargets(S.sel).map((to) => [to, v.has(to)]);
    for (const [to, cap] of targets) {
      const d = document.createElement('div');
      d.className = 'dot' + (cap ? ' cap' : '');
      const [x, y] = xy(to);
      d.style.left = x * 12.5 + '%'; d.style.top = y * 12.5 + '%';
      board.appendChild(d);
    }
  }
}

// ---------- premoves ----------
const myTurn = () => S.chess.turn() === S.you;
const isMine = (sq) => (shown().get(sq) || '')[0] === S.you;

// Every square the piece could reach if the board changes: blockers are ignored and
// own pieces are allowed as targets (to recapture). Legality is checked when it is played.
function premoveTargets(sq) {
  const type = shown().get(sq)[1], f = FILES.indexOf(sq[0]), r = +sq[1], out = [];
  const add = (x, y) => { if (x >= 0 && x < 8 && y >= 1 && y <= 8) out.push(FILES[x] + y); };
  const D = [[1, 1], [1, -1], [-1, 1], [-1, -1]], O = [[1, 0], [-1, 0], [0, 1], [0, -1]];
  const rays = (dirs, n) => { for (const [a, b] of dirs) for (let i = 1; i <= n; i++) add(f + a * i, r + b * i); };
  if (type === 'P') {
    const up = S.you === 'w' ? 1 : -1;
    add(f, r + up); add(f - 1, r + up); add(f + 1, r + up);
    if (r === (S.you === 'w' ? 2 : 7)) add(f, r + 2 * up);
  } else if (type === 'N') {
    for (const a of [1, 2]) for (const x of [a, -a]) for (const y of [3 - a, a - 3]) add(f + x, r + y);
  } else if (type === 'K') {
    rays([...D, ...O], 1);
    const c = S.chess.getCastlingRights(S.you);
    if (sq === (S.you === 'w' ? 'e1' : 'e8')) { if (c.k) add(6, r); if (c.q) add(2, r); }
  } else rays(type === 'B' ? D : type === 'R' ? O : [...D, ...O], 7);
  return out;
}

function addPremove(from, to) {
  if (!premoveTargets(from).includes(to)) return false;
  S.premoves.push({ from, to });
  S.sel = null;
  sync(); highlight();
  return true;
}
function clearPremoves() {
  if (!S.premoves.length && !S.sel) return;
  S.premoves = []; S.sel = null;
  sync(); highlight();
}
// Hema has just moved: play the next queued move, or drop the whole queue if it is illegal now.
function runPremove() {
  if (!S.premoves.length) return;
  const { from, to } = S.premoves[0];
  const legal = S.chess.moves({ square: from, verbose: true }).filter((m) => m.to === to);
  if (!legal.length) { S.premoves = []; sync(); highlight(); return; }
  const rest = S.premoves.slice(1);
  S.premoves = []; sync();
  play({ from, to, promotion: legal[0].promotion ? 'q' : undefined });
  if (S.over) return;
  S.premoves = rest;
  if (rest.length) { sync(); highlight(); }
}

// ---------- moves ----------
function play(mv, spicy = false) {
  tick();                                  // charge the mover up to this instant
  if (S.over) return false;
  const queue = S.premoves;
  if (queue.length) { S.premoves = []; sync(); }   // back to the real position
  let m;
  try { m = S.chess.move(mv); } catch { return false; }
  // animate: moving piece (and rook when castling), then fix the rest (captures, promotion)
  const cap = S.pieces.get(m.to);
  if (cap) { cap.remove(); S.pieces.delete(m.to); }
  const el = S.pieces.get(m.from);
  if (el) { S.pieces.delete(m.from); S.pieces.set(m.to, el); el.classList.remove('drag'); place(el, m.to); }
  if (m.flags.includes('k') || m.flags.includes('q')) {
    const r = m.to[1], [rf, rt] = m.flags.includes('k') ? ['h' + r, 'f' + r] : ['a' + r, 'd' + r];
    const rook = S.pieces.get(rf);
    if (rook) { S.pieces.delete(rf); S.pieces.set(rt, rook); place(rook, rt); }
  }
  setTimeout(sync, 190);
  sound(m.captured);

  const mover = m.color;
  S.clock[mover] += S.inc;  // Fischer increment
  // The engine flags its own gambles only at full strength, so also look for sacrifices.
  if (mover !== S.you && (spicy || isSacrifice(m))) {
    S.spicyPly.add(S.chess.history().length - 1);
    const lines = ['Hema chose something spicy', 'Hema threw in some spice', 'Hema likes it spicy'];
    toast(lines[Math.floor(Math.random() * lines.length)], true);
    chiliBurst(board, ...xy(m.to));
  }
  if (S.sel && !isMine(S.sel)) S.sel = null;
  highlight(); renderMoves(); renderMaterial(); renderClocks();
  if (!S.running) { S.running = true; S.lastTick = performance.now(); }
  if (checkEnd()) return true;
  if (!myTurn()) askEngine();
  else { S.premoves = queue; runPremove(); }
  return true;
}

function tryUserMove(from, to) {
  const legal = S.chess.moves({ square: from, verbose: true }).filter((m) => m.to === to);
  if (!legal.length) return false;
  S.sel = null;
  if (legal.some((m) => m.promotion)) { askPromotion(from, to); return true; }
  return play({ from, to });
}

function askPromotion(from, to) {
  const box = $('promo');
  box.innerHTML = '<div class="choices">' + ['q', 'r', 'b', 'n'].map((p) =>
    `<button data-p="${p}"><img src="pieces/${S.you}${p.toUpperCase()}.svg" alt="${p}"></button>`).join('') + '</div>';
  box.hidden = false;
  box.onclick = (e) => {
    const b = e.target.closest('button');
    box.hidden = true;
    if (b) play({ from, to, promotion: b.dataset.p });
    else { S.pieces.forEach((el, sq) => place(el, sq)); highlight(); }
  };
}

// pointer input: drag or click-click. On Hema's turn the same input queues premoves.
const userMove = (from, to) => (myTurn() ? tryUserMove(from, to) : addPremove(from, to));
board.addEventListener('contextmenu', (e) => e.preventDefault());
board.addEventListener('pointerdown', (e) => {
  if (S.over || !S.playing || !$('promo').hidden) return;
  if (e.button === 2) {                              // right click cancels premoves
    cancelDrag();
    clearPremoves();
    return;
  }
  if (e.button !== 0 || drag) return;
  const sq = sqAt(e.clientX, e.clientY);
  if (!sq) return;
  if (!isMine(sq)) {
    const from = S.sel; S.sel = null;
    if (from && userMove(from, sq)) return;          // second click on a target
    if (!from) clearPremoves();
    highlight();
    return;
  }
  const wasSel = S.sel === sq;
  S.sel = sq; highlight();
  drag = { sq, el: S.pieces.get(sq), wasSel, moved: false, x0: e.clientX, y0: e.clientY };
  board.setPointerCapture(e.pointerId);
});
function cancelDrag() {
  if (!drag) return;
  drag.el.classList.remove('drag'); place(drag.el, drag.sq);
  drag = null;
}
board.addEventListener('pointercancel', cancelDrag);
board.addEventListener('pointermove', (e) => {
  if (!drag || !drag.el) return;
  if (!drag.moved && Math.hypot(e.clientX - drag.x0, e.clientY - drag.y0) < 4) return;
  drag.moved = true;
  const b = board.getBoundingClientRect(), s = b.width / 8;
  drag.el.classList.add('drag');
  drag.el.style.transform = `translate(${e.clientX - b.left - s / 2}px, ${e.clientY - b.top - s / 2}px)`;
});
board.addEventListener('pointerup', (e) => {
  if (!drag) return;
  const d = drag; drag = null;
  const to = sqAt(e.clientX, e.clientY);
  if (d.moved) {
    d.el.classList.remove('drag');
    if (!to || to === d.sq || !userMove(d.sq, to)) place(d.el, d.sq);
  } else if (d.wasSel) { S.sel = null; highlight(); }
});

// ---------- clocks ----------
const fmt = (ms) => {
  ms = Math.max(0, ms);
  const s = ms / 1000;
  if (s < 10) return s.toFixed(1);
  const m = Math.floor(s / 60), r = Math.floor(s % 60);
  return `${m}:${String(r).padStart(2, '0')}`;
};
function renderClocks() {
  const top = S.you === 'w' ? 'b' : 'w', bottom = S.you;
  for (const [id, c] of [['clock-top', top], ['clock-bottom', bottom]]) {
    const el = $(id);
    el.textContent = fmt(S.clock[c]);
    el.classList.toggle('on', S.running && !S.over && S.chess.turn() === c);
    el.classList.toggle('low', S.clock[c] < 10000 && !S.over);
  }
}
function tick() {
  if (!S.running || S.over) return;
  const now = performance.now();
  const t = S.chess.turn();
  S.clock[t] -= now - S.lastTick;
  S.lastTick = now;
  if (S.clock[t] <= 0) {
    S.clock[t] = 0;
    const winner = t === 'w' ? 'b' : 'w';
    // flag: loss, unless the side with time left has only a bare king (or king + minor)
    const mat = S.chess.board().flat().filter((p) => p && p.color === winner && p.type !== 'k');
    const noMate = mat.length === 0 || (mat.length === 1 && 'nb'.includes(mat[0].type));
    finish(noMate ? 'draw' : winner, 'on time');
  }
  renderClocks();
}
setInterval(tick, 100);

// ---------- material ----------
// Next to each player: the pieces they captured, and "+N" for whoever is ahead on the board.
function renderMaterial() {
  const taken = { w: [], b: [] };
  const played = R ? R.moves.slice(0, R.ply) : S.chess.history({ verbose: true });
  for (const m of played) if (m.captured) taken[m.color].push(m.captured);
  let diff = 0;   // white minus black; counts promotions too
  for (const p of pos().board().flat()) if (p) diff += p.color === 'w' ? VALUE[p.type] : -VALUE[p.type];
  for (const [id, c] of [['taken-top', S.you === 'w' ? 'b' : 'w'], ['taken-bottom', S.you]]) {
    const lead = c === 'w' ? diff : -diff;
    const list = [...'pnbrq'].flatMap((t) => taken[c].filter((x) => x === t));
    $(id).innerHTML = list.map((t, i) =>
      `<i class="${list[i + 1] !== t ? 'end' : ''}" style="--p:url('pieces/w${t.toUpperCase()}.svg')"></i>`).join('')
      + (lead > 0 ? `<b>+${lead}</b>` : '');
    $(id).title = list.length ? 'Captured pieces' : '';
  }
}

// ---------- move list ----------
const CHILI = '<svg role="img" aria-label="spicy"><use href="#i-chili"/></svg>';
function renderMoves() {
  const h = S.chess.history();
  const cur = R ? R.ply - 1 : h.length - 1;
  const ol = $('moves');
  ol.innerHTML = '';
  const kind = (j) => R?.notes?.[j].kind || '';
  for (let i = 0; i < h.length; i += 2) {
    const cell = (j) => j < h.length
      ? `<span data-ply="${j + 1}" class="${j === cur ? 'cur' : ''} ${kind(j)}">${h[j]}${S.spicyPly.has(j) ? CHILI : ''}${'brilliant dumb'.includes(kind(j) || '-') ? mark(kind(j)) : ''}</span>` : '<span></span>';
    ol.insertAdjacentHTML('beforeend', `<li><span>${i / 2 + 1}.</span>${cell(i)}${cell(i + 1)}</li>`);
  }
  const row = ol.children[Math.max(0, cur) >> 1];
  if (row) ol.scrollTop = R ? row.offsetTop - ol.offsetTop - ol.clientHeight / 2 : ol.scrollHeight;
}

// ---------- game end and score ----------
function checkEnd() {
  const c = S.chess;
  if (c.isCheckmate()) return finish(c.turn() === 'w' ? 'b' : 'w', 'by checkmate'), true;
  if (c.isStalemate()) return finish('draw', 'by stalemate'), true;
  if (c.isInsufficientMaterial()) return finish('draw', 'insufficient material'), true;
  if (c.isThreefoldRepetition()) return finish('draw', 'by repetition'), true;
  if (c.isDraw()) return finish('draw', '50-move rule'), true;
  return false;
}

const scoreKey = () => 'hema.score.' + S.name.trim().toLowerCase();
const getScore = () => JSON.parse(localStorage.getItem(scoreKey()) || '{"w":0,"d":0,"l":0}');
function renderScore() {
  const s = getScore(), n = s.w + s.d + s.l;
  $('score-you').textContent = s.w + s.d / 2;
  $('score-hema').textContent = s.l + s.d / 2;
  $('score-sub').textContent = n ? `${s.w} won, ${s.d} drawn, ${s.l} lost` : 'no games yet';
}

let lastResult = null;
function finish(winner, reason, show = true) {
  if (S.over) return;
  S.over = true; S.running = false;
  $('promo').hidden = true;
  clearPremoves();
  $('btn-resign').disabled = true;
  $('thinking').classList.remove('on');
  if (S.chess.turn() !== S.you) startEngine();  // abort a search in progress
  const s = getScore();
  const res = winner === 'draw' ? 'd' : winner === S.you ? 'w' : 'l';
  s[res]++;
  localStorage.setItem(scoreKey(), JSON.stringify(s));
  renderScore(); renderClocks();
  const pgnResult = winner === 'draw' ? '1/2-1/2' : winner === 'w' ? '1-0' : '0-1';
  lastResult = { res, reason, pgnResult };

  $('over-title').textContent = { w: 'You beat Hema!', d: 'Draw', l: 'Hema wins' }[res];
  $('over-reason').textContent = reason;
  $('over-you').textContent = s.w + s.d / 2;
  $('over-hema').textContent = s.l + s.d / 2;
  $('over-fame').hidden = res !== 'w';
  resetReport();
  $('copied').textContent = '';
  const game = S.gameId;
  if (show) setTimeout(() => {
    if (game !== S.gameId) return;
    $('over').showModal();
    if (res === 'w') confetti();
  }, 500);
}

function pgn() {
  const c = S.chess;
  const white = S.you === 'w' ? S.name : 'Hema', black = S.you === 'b' ? S.name : 'Hema';
  c.setHeader('Event', `Hema web game (${S.tcLabel}, Hema ${hemaLabel()}, spice ${S.spice})`);
  c.setHeader('Date', new Date().toISOString().slice(0, 10).replaceAll('-', '.'));
  c.setHeader('White', white); c.setHeader('Black', black);
  c.setHeader('Result', lastResult ? lastResult.pgnResult : '*');
  return c.pgn();
}

async function copy(text, msg) {
  try { await navigator.clipboard.writeText(text); $('copied').textContent = msg; } catch { prompt('Copy this:', text); }
}

$('btn-pgn').onclick = () => copy(pgn(), 'PGN copied');
// ---------- win reports ----------
// Posts to the Netlify form in inbox/index.html. Reports are checked by hand (tools/check_report.py)
// before they go into the Hall of Fame.
const INBOX = 'https://hemachess-reports.netlify.app/';
const winEntry = () => ({
  name: S.name, rating: S.elo, hema: S.strength || 'full', spice: S.spice, tc: S.tcLabel,
  color: S.you === 'w' ? 'white' : 'black', date: new Date().toISOString().slice(0, 10),
  reason: lastResult.reason, moves: S.chess.history().length, pgn: pgn(),
});
function resetReport() {
  $('report-text').textContent = "You've earned a place in the Hall of Fame. Report your win to claim it.";
  $('report-fields').hidden = false;
  $('btn-card').hidden = true;
  $('btn-report').disabled = false;
  $('btn-report').textContent = 'Report my win';
}
$('over-fame').addEventListener('submit', async (e) => {
  e.preventDefault();
  const game = S.gameId;
  $('btn-report').disabled = true;
  $('btn-report').textContent = 'Sending...';
  let ok = false;
  try {
    const body = new URLSearchParams({ 'form-name': 'win', website: '', ...winEntry() });
    ok = (await fetch(INBOX, { method: 'POST', body, signal: AbortSignal.timeout(15000) })).ok;
  } catch { /* offline, blocked or timed out */ }
  if (game !== S.gameId) return;
  if (ok) {
    $('report-text').textContent = "Win reported! You'll be on the wall once the game has been checked.";
    $('report-fields').hidden = true;
    $('btn-card').hidden = true;
  } else {
    $('report-text').textContent = "The report didn't go through. Try again, or copy the victory card and send it to Hema's creator.";
    $('btn-report').disabled = false;
    $('btn-report').textContent = 'Try again';
    $('btn-card').hidden = false;
  }
});
$('btn-card').onclick = () => copy('HEMA HALL OF FAME CLAIM\n' + JSON.stringify(winEntry()), 'Victory card copied');

$('btn-close').onclick = () => $('over').close();
$('btn-rematch').onclick = () => { $('over').close(); newGame(); };
$('btn-settings').onclick = () => { $('over').close(); openSetup(); };
// Two-click confirm: the first click asks, the second (within 3 s) does it.
function confirmClick(id, question, needed, action) {
  const b = $(id), label = b.querySelector('span'), text = label.textContent;
  let timer = 0;
  const reset = () => { clearTimeout(timer); timer = 0; label.textContent = text; b.classList.remove('ask'); };
  b.onclick = () => {
    if (timer || !needed()) { reset(); action(); return; }
    label.textContent = question; b.classList.add('ask');
    timer = setTimeout(reset, 3000);
  };
}
confirmClick('btn-resign', 'Sure?', () => S.chess.history().length > 0, () => {
  if (!S.over && S.chess.history().length) finish(S.you === 'w' ? 'b' : 'w', 'by resignation');
});
confirmClick('btn-new', 'Forfeit?', () => !S.over && S.chess.history().length > 1, () => {
  if (!S.over && S.chess.history().length > 1) finish(S.you === 'w' ? 'b' : 'w', 'game abandoned', false);
  openSetup();
});
$('btn-flip').onclick = () => { S.flipped = !S.flipped; drawSquares(); };

// ---------- game review ----------
const MARKS = { brilliant: '!!', good: '✓', dumb: '??' };
const NAMES = { brilliant: 'Brilliant move', good: 'Good move', dumb: 'Insanely dumb move' };
const mark = (kind) => `<i class="mk ${kind}" title="${NAMES[kind]}">${MARKS[kind]}</i>`;
const pick = (list) => list[Math.floor(Math.random() * list.length)];

// Closing the game-over window, by button or Esc, opens the review.
$('over').addEventListener('close', () => { if (S.over && S.playing && !R) startReview(); });

function startReview() {
  const moves = S.chess.history({ verbose: true });
  if (!moves.length) return;
  worker?.terminate();                       // newGame starts a fresh one
  R = { moves, ply: moves.length, at: new Chess(S.chess.fen()), notes: null, white: null };
  $('game').classList.add('review');
  $('rep-result').textContent = `${{ w: 'You won', d: 'Draw', l: 'Hema won' }[lastResult.res]} ${lastResult.reason}`;
  $('rep-say').textContent = 'Hema is going over the game...';
  $('rep-wait').hidden = false; $('rep-bar').style.width = 0;
  $('rep-table').hidden = true; $('graph').style.display = 'none';
  goTo(moves.length);
  const me = R;
  R.stop = analyse(moves, ENGINE_VERSION, {
    progress: (f) => { $('rep-bar').style.width = f * 100 + '%'; },
    done: (review) => { if (R === me) { Object.assign(R, review); showReport(); } },
    fail: () => {
      if (R !== me) return;
      $('rep-wait').hidden = true;
      $('rep-say').textContent = "Hema couldn't finish the report, but you can still step through the game.";
    },
  });
}
function endReview() {
  if (!R) return;
  R.stop?.();
  R = null;
  $('game').classList.remove('review');
}

function goTo(ply) {
  R.ply = Math.max(0, Math.min(R.moves.length, ply));
  R.at = new Chess(R.ply ? R.moves[R.ply - 1].after : R.moves[0].before);
  sync(true); highlight(); renderMoves(); renderMaterial(); renderVerdict(); renderCursor();
  document.querySelectorAll('#steps-nav button').forEach((b) => {
    b.disabled = 'first prev'.includes(b.dataset.go) ? R.ply === 0 : R.ply === R.moves.length;
  });
}
const step = (to) => goTo({ first: 0, prev: R.ply - 1, next: R.ply + 1, last: R.moves.length }[to]);
$('steps-nav').onclick = (e) => { const b = e.target.closest('button'); if (b && R) step(b.dataset.go); };
$('moves').onclick = (e) => { const s = e.target.closest('[data-ply]'); if (s && R) goTo(+s.dataset.ply); };
$('graph').onclick = (e) => {
  const b = $('graph').getBoundingClientRect();
  if (R?.white) goTo(Math.round((e.clientX - b.left) / b.width * R.moves.length));
};
document.addEventListener('keydown', (e) => {
  const to = { ArrowLeft: 'prev', ArrowRight: 'next', Home: 'first', End: 'last' }[e.key];
  if (!to || !R || $('over').open || $('tab-play').hidden || e.ctrlKey || e.altKey || e.metaKey) return;
  e.preventDefault();
  step(to);
});

function showReport() {
  const { moves, notes, white } = R, n = moves.length, hema = S.you === 'w' ? 'b' : 'w';
  const count = (c, k) => notes.filter((x, i) => moves[i].color === c && x.kind === k).length;
  const acc = { [S.you]: accuracy(moves, notes, S.you), [hema]: accuracy(moves, notes, hema) };
  const pct = (a) => (a === null ? '–' : a + '%');
  $('rep-wait').hidden = true;
  $('rep-table').hidden = false; $('graph').style.display = '';
  $('rep-table').innerHTML = `<thead><tr><th></th><th>You</th><th>Hema</th></tr></thead><tbody>
    <tr><th>Accuracy</th><td>${pct(acc[S.you])}</td><td>${pct(acc[hema])}</td></tr>`
    + ['brilliant', 'good', 'dumb'].map((k) => `<tr><th>${mark(k)}${NAMES[k]}s</th><td>${count(S.you, k)}</td><td>${count(hema, k)}</td></tr>`).join('')
    + '</tbody>';
  const pts = white.map((w, i) => `${i / n * 100},${40 - w * 0.4}`).join(' ');
  $('graph').innerHTML = `<polygon class="w" points="0,40 ${pts} 100,40"/><line id="cursor" y1="0" y2="40"/>`;
  $('rep-say').textContent = comment(count(S.you, 'brilliant'), count(S.you, 'dumb'), count(hema, 'dumb'), acc[S.you]);
  goTo(R.ply);
}
function comment(brilliant, dumb, hemaDumb, acc) {
  const won = lastResult.res === 'w';
  if (brilliant) return won ? 'You sacrificed and it worked. That is my job.' : 'A brilliant move? Against me? I need a moment.';
  if (won && dumb === 0) return pick(['Clean game. I have no excuses.', 'You earned that one. Annoyingly.']);
  if (won) return hemaDumb ? 'We both did dumb things. I did the last one.' : 'It was messy, but a win is a win.';
  if (dumb >= 3) return pick(['Some of those moves were a gift. Thank you.', 'I have seen braver moves, but not dumber ones.']);
  if (dumb) return 'One bad moment can spoil a good game. Find the ?? below.';
  return acc >= 85 ? 'You played well. I just played weirder.' : 'Solid, no disasters. Go for more next time.';
}
function renderCursor() {
  const c = $('cursor');
  if (c) { const x = R.ply / R.moves.length * 100; c.setAttribute('x1', x); c.setAttribute('x2', x); }
}
function renderVerdict() {
  const m = R.moves[R.ply - 1], note = R.notes?.[R.ply - 1];
  if (!m) { $('verdict').textContent = 'Starting position. Use the arrows to step through.'; return; }
  if (!note) { $('verdict').textContent = ''; return; }
  const who = m.color === S.you ? 'You' : 'Hema';
  $('verdict').innerHTML = `<b>${esc(m.san)}</b> by ${who}: ${note.kind ? NAMES[note.kind].toLowerCase() : 'not great, not terrible'}.`
    + (note.best && note.kind !== 'good' && note.kind !== 'brilliant' ? ` Better was <b>${esc(note.best)}</b>.` : '');
}

// ---------- setup ----------
function seg(id) {
  const el = $(id);
  el.onclick = (e) => {
    const b = e.target.closest('button');
    if (!b) return;
    el.querySelectorAll('button').forEach((x) => x.classList.toggle('on', x === b));
  };
  return () => el.querySelector('.on').dataset.v;
}
const getColor = seg('seg-color'), getTc = seg('seg-tc'), getStrength = seg('seg-strength');
// Hema's level for each choice (0 = no limit), as a chess.com blitz rating (engine option HumanElo).
const strengthFor = (elo, choice) => choice === 'full' ? 0
  : Math.max(200, Math.min(3000, Math.round(choice === 'hard' ? elo + 300 : elo)));
const hemaLabel = () => S.strength ? String(S.strength) : 'full power';
$('seg-strength').addEventListener('click', () => {
  const v = getStrength();
  $('strength-hint').textContent = v === 'fair' ? 'Hema plays like a chess.com player of your rating.'
    : v === 'hard' ? 'Hema plays about 300 points above you.' : 'No limit: roughly 3150 on chess.com. Legends only.';
});

function heat(id, spice) {   // ten segments, yellow to red
  $(id).innerHTML = Array.from({ length: 10 }, (_, i) =>
    `<i class="${i < Math.round(spice / 10) ? 'on' : ''}" style="--h:${Math.round(46 - i * 4.6)}"></i>`).join('');
}
function updateSpice() {
  const sp = spiceFor(+$('in-elo').value || 1200);
  $('spice-val').textContent = sp;
  heat('heat-setup', sp);
  $('spice-hint').textContent = sp >= 80 ? 'Hema will gamble a lot to make it fun.'
    : sp >= 50 ? 'Hema plays sharp, with the odd sacrifice.'
    : 'Hema plays close to full strength. Good luck.';
}
$('in-elo').oninput = updateSpice;

function openSetup() {
  endReview();
  const saved = JSON.parse(localStorage.getItem('hema.player') || '{}');
  if (saved.name) $('in-name').value = saved.name;
  if (saved.elo) $('in-elo').value = saved.elo;
  updateSpice();
  S.playing = false; S.running = false; S.over = true; S.gameId++;
  $('thinking').classList.remove('on');
  $('game').classList.add('setting');
}
$('setup').addEventListener('submit', (e) => {
  e.preventDefault();
  S.name = $('in-name').value.trim() || 'You';
  S.elo = Math.max(200, Math.min(3200, +$('in-elo').value || 1200));
  S.spice = spiceFor(S.elo);
  S.strength = strengthFor(S.elo, getStrength());
  const c = getColor();
  S.you = c === 'r' ? (Math.random() < 0.5 ? 'w' : 'b') : c;
  const [base, inc] = getTc().split('+').map(Number);
  S.base = base * 1000; S.inc = inc * 1000; S.tcLabel = `${base / 60}+${inc}`;
  localStorage.setItem('hema.player', JSON.stringify({ name: S.name, elo: S.elo }));
  newGame();
});

function newGame() {
  endReview();
  S.gameId++;
  S.chess = new Chess();
  S.over = false; S.playing = true; S.running = false; S.sel = null; S.premoves = []; drag = null; S.spicyPly.clear();
  $('game').classList.remove('setting');
  $('btn-resign').disabled = false;
  S.clock = { w: S.base, b: S.base };
  S.flipped = S.you === 'b';
  S.pieces.forEach((el) => el.remove()); S.pieces.clear();
  lastResult = null;
  $('name-bottom').textContent = S.name;
  $('sub-bottom').textContent = S.elo;
  $('avatar-bottom').src = `pieces/${S.you}K.svg`;
  $('avatar-top').src = `pieces/${S.you === 'w' ? 'b' : 'w'}N.svg`;
  $('sub-top').textContent = S.strength || 'full power';
  heat('heat-live', S.spice); $('spice-live').textContent = S.spice;
  startEngine();
  send('ucinewgame');
  sync(); drawSquares(); renderMoves(); renderMaterial(); renderClocks(); renderScore();
  if (S.you === 'b') { S.running = true; S.lastTick = performance.now(); askEngine(); }
}

// ---------- little extras ----------
let audio;
function sound(capture) {
  try {
    audio = audio || new AudioContext();
    const o = audio.createOscillator(), g = audio.createGain();
    o.type = 'triangle'; o.frequency.value = capture ? 220 : 330;
    g.gain.setValueAtTime(0.12, audio.currentTime);
    g.gain.exponentialRampToValueAtTime(0.001, audio.currentTime + 0.09);
    o.connect(g).connect(audio.destination); o.start(); o.stop(audio.currentTime + 0.1);
  } catch { /* no audio */ }
}
let toastTimer;
function toast(msg, spicy = false) {
  const t = $('toast');
  t.innerHTML = (spicy ? CHILI : '') + esc(msg); t.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => (t.hidden = true), 2200);
}

// ---------- theme ----------
function setTheme(t) {
  document.documentElement.dataset.theme = t;
  document.querySelector('meta[name="theme-color"]').content = t === 'dark' ? '#111315' : '#f5f6f7';
}
setTheme(document.documentElement.dataset.theme);
$('btn-theme').onclick = () => {
  const t = document.documentElement.dataset.theme === 'dark' ? 'light' : 'dark';
  localStorage.setItem('hema.theme', t);
  setTheme(t);
};
matchMedia('(prefers-color-scheme: dark)').addEventListener('change', (e) => {
  if (!localStorage.getItem('hema.theme')) setTheme(e.matches ? 'dark' : 'light');
});

// ---------- tabs ----------
function showTab() {
  const tab = (location.hash || '#play').slice(1);
  for (const t of ['play', 'fame', 'results']) $('tab-' + t).hidden = t !== tab;
  document.querySelectorAll('nav a').forEach((a) => a.classList.toggle('on', a.dataset.tab === tab));
  if (tab === 'fame') loadFame();
  if (tab === 'results') loadResults();
}
window.addEventListener('hashchange', showTab);

const esc = (s) => String(s).replace(/[&<>"']/g, (c) => `&#${c.charCodeAt(0)};`);
// Old entries (before the strength limit) have no "hema" field: Hema was at full power then.
const hemaOf = (e) => e.hema === undefined || e.hema === 'full' ? 9999 : +e.hema;
const tier = (e) => hemaOf(e) >= 9999 ? ['legend', 'Legend'] : hemaOf(e) >= 2000 ? ['master', 'Master'] : ['challenger', 'Challenger'];

async function loadFame() {
  let list = [];
  try { list = await (await fetch('data/hall_of_fame.json', { cache: 'no-cache' })).json(); } catch { }
  list.sort((a, b) => hemaOf(b) - hemaOf(a) || a.rating - b.rating);
  $('fame-list').innerHTML = list.length ? list.map((e, i) => {
    const [cls, label] = tier(e);
    return `<div class="fame"><span class="rank">${i + 1}</span>
      <div><b>${esc(e.name)}</b><small>rating ${esc(e.rating)} · ${esc(e.color)} · ${esc(e.tc)} · ${esc(e.date)} · won ${esc(e.reason)}</small></div>
      <div class="right"><span class="badge ${cls}">${label}</span><small>Hema ${hemaOf(e) >= 9999 ? 'at full power' : esc(e.hema)}</small></div></div>`;
  }).join('') : '<div class="empty"><p><b>Nobody has beaten Hema yet.</b><br>Be the first name on this wall.</p></div>';
}

async function loadResults() {
  if ($('sf-results').childElementCount) return;
  const d = await (await fetch('data/results.json', { cache: 'no-cache' })).json();
  const newest = d.stockfish.reduce((v, r) => Math.max(v, +r.version), 0);   // older versions' matches would mislead
  $('sf-results').innerHTML = d.stockfish.filter((r) => +r.version === newest).map((r) => {
    const pct = Math.round(r.points / r.games * 100);
    return `<div class="sf"><div class="opp">vs ${esc(r.opponent)}</div><div class="pct">${pct}%</div>
      <div class="bar"><i style="width:${pct}%"></i></div><small>${r.points} / ${r.games} points · v${esc(r.version)}</small></div>`;
  }).join('');
  // One row per step: a dot on a 2000 to 3000 scale, with a trail from the rating before it.
  const x = (elo) => (elo - 2000) / 10, now = d.steps.at(-1);
  $('now').innerHTML = `Hema is now rated about <b>${now.elo}</b> as an engine. That is very roughly <b>${now.chesscom}</b> in chess.com blitz, where Magnus Carlsen sits around 3300.`;
  $('steps').innerHTML = '<div class="step head"><span>What was added</span><span class="track" style="background:none"></span><span>Engine rating</span><span>chess.com</span></div>'
    + d.steps.map((s, i) => {
      const from = i ? d.steps[i - 1].elo : s.elo, gain = s.elo - from;
      return `<div class="step"><span><span class="num">${s.step}</span>${esc(s.label)}</span>
        <div class="track"><i style="left:${x(Math.min(from, s.elo))}%;width:${Math.abs(gain) / 10}%"></i><u style="left:${x(s.elo)}%"></u></div>
        <span><b>${s.elo}</b><small>${i ? (gain > 0 ? '+' : '−') + Math.abs(gain) : 'start'}</small></span><span>~${s.chesscom}</span></div>`;
    }).join('');
}

// ---------- start ----------
drawSquares();
sync();
showTab();
S.base = 180000;
openSetup();
