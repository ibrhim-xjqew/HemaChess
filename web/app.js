import { Chess } from './vendor/chess.js';

const $ = (id) => document.getElementById(id);
const FILES = 'abcdefgh';
const ENGINE_VERSION = '0.9';  // bump to make browsers fetch a new engine build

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
  if (S.strength) send(`setoption name UCI_Elo value ${S.strength}`);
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
  const go = () => {
    if (S.over || S.chess.turn() === S.you) return;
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

function sync() {
  const want = new Map();
  for (const row of S.chess.board()) for (const p of row) if (p) want.set(p.square, p.color + p.type.toUpperCase());
  for (const [sq, el] of S.pieces) if (want.get(sq) !== el.dataset.p) { el.remove(); S.pieces.delete(sq); }
  for (const [sq, code] of want) if (!S.pieces.has(sq)) {
    const el = document.createElement('div');
    el.className = 'pc'; el.dataset.p = code;
    el.innerHTML = `<img src="pieces/${code}.svg" alt="${code}" draggable="false">`;
    el.style.transition = 'none';
    place(el, sq);
    board.appendChild(el);
    requestAnimationFrame(() => (el.style.transition = ''));
    S.pieces.set(sq, el);
  }
}

function highlight() {
  board.querySelectorAll('.sq').forEach((d) => d.classList.remove('last', 'sel', 'check'));
  board.querySelectorAll('.dot').forEach((d) => d.remove());
  const hist = S.chess.history({ verbose: true });
  const last = hist[hist.length - 1];
  const at = (sq) => board.querySelector(`.sq[data-sq="${sq}"]`);
  if (last) { at(last.from).classList.add('last'); at(last.to).classList.add('last'); }
  if (S.chess.inCheck()) {
    for (const row of S.chess.board()) for (const p of row)
      if (p && p.type === 'k' && p.color === S.chess.turn()) at(p.square).classList.add('check');
  }
  if (S.sel) {
    at(S.sel).classList.add('sel');
    for (const m of S.chess.moves({ square: S.sel, verbose: true })) {
      const d = document.createElement('div');
      d.className = 'dot' + (m.captured ? ' cap' : '');
      const [x, y] = xy(m.to);
      d.style.left = x * 12.5 + '%'; d.style.top = y * 12.5 + '%';
      board.appendChild(d);
    }
  }
}

// ---------- moves ----------
function play(mv, spicy = false) {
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
  if (spicy) { S.spicyPly.add(S.chess.history().length - 1); toast('🌶 Hema went spicy'); }
  S.sel = null;
  highlight(); renderMoves(); renderClocks();
  if (!S.running) { S.running = true; S.lastTick = performance.now(); }
  if (checkEnd()) return true;
  if (S.chess.turn() !== S.you) askEngine();
  return true;
}

function tryUserMove(from, to) {
  const legal = S.chess.moves({ square: from, verbose: true }).filter((m) => m.to === to);
  if (!legal.length) return false;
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
    else { S.pieces.forEach((el, sq) => place(el, sq)); }
  };
}

// pointer input: drag or click-click
let drag = null;
board.addEventListener('pointerdown', (e) => {
  if (S.over || S.chess.turn() !== S.you || !$('promo').hidden) return;
  const sq = sqAt(e.clientX, e.clientY);
  if (!sq) return;
  const p = S.chess.get(sq);
  if (S.sel && (!p || p.color !== S.you)) {          // second click on a target
    const from = S.sel; S.sel = null;
    if (!tryUserMove(from, sq)) highlight();
    return;
  }
  if (!p || p.color !== S.you) { S.sel = null; highlight(); return; }
  const wasSel = S.sel === sq;
  S.sel = sq; highlight();
  const el = S.pieces.get(sq);
  drag = { sq, el, wasSel, moved: false, x0: e.clientX, y0: e.clientY };
  board.setPointerCapture(e.pointerId);
});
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
    if (!to || to === d.sq || !tryUserMove(d.sq, to)) place(d.el, d.sq);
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
setInterval(() => {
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
}, 100);

// ---------- move list ----------
function renderMoves() {
  const h = S.chess.history();
  const ol = $('moves');
  ol.innerHTML = '';
  for (let i = 0; i < h.length; i += 2) {
    const cell = (j) => j < h.length
      ? `<span class="${j === h.length - 1 ? 'cur' : ''} ${S.spicyPly.has(j) ? 'spicy' : ''}">${h[j]}</span>` : '<span></span>';
    ol.insertAdjacentHTML('beforeend', `<li><span>${i / 2 + 1}.</span>${cell(i)}${cell(i + 1)}</li>`);
  }
  ol.scrollTop = ol.scrollHeight;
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
  $('score-sub').textContent = n ? `${n} game${n > 1 ? 's' : ''} · ${s.w} won · ${s.d} drawn · ${s.l} lost` : 'no games yet';
}

let lastResult = null;
function finish(winner, reason) {
  if (S.over) return;
  S.over = true; S.running = false;
  $('thinking').classList.remove('on');
  if (S.chess.turn() !== S.you) startEngine();  // abort a search in progress
  const s = getScore();
  const res = winner === 'draw' ? 'd' : winner === S.you ? 'w' : 'l';
  s[res]++;
  localStorage.setItem(scoreKey(), JSON.stringify(s));
  renderScore(); renderClocks();
  const pgnResult = winner === 'draw' ? '1/2-1/2' : winner === 'w' ? '1-0' : '0-1';
  lastResult = { res, reason, pgnResult };

  $('over-emoji').textContent = { w: '🏆', d: '🤝', l: '🌶' }[res];
  $('over-title').textContent = { w: 'You beat Hema!', d: 'Draw', l: 'Hema wins' }[res];
  $('over-reason').textContent = reason;
  $('over-you').textContent = s.w + s.d / 2;
  $('over-hema').textContent = s.l + s.d / 2;
  $('over-fame').hidden = res !== 'w';
  setTimeout(() => $('over').showModal(), 500);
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
  try { await navigator.clipboard.writeText(text); toast(msg); } catch { prompt('Copy this:', text); }
}

$('btn-pgn').onclick = () => copy(pgn(), 'PGN copied');
$('btn-card').onclick = () => {
  const entry = {
    name: S.name, rating: S.elo, hema: S.strength || 'full', spice: S.spice, tc: S.tcLabel,
    color: S.you === 'w' ? 'white' : 'black', date: new Date().toISOString().slice(0, 10),
    reason: lastResult.reason, moves: S.chess.history().length,
    pgn: pgn(),
  };
  copy('HEMA HALL OF FAME CLAIM\n' + JSON.stringify(entry), 'Victory card copied, send it over!');
};
$('btn-rematch').onclick = () => { $('over').close(); newGame(); };
$('btn-settings').onclick = () => { $('over').close(); openSetup(); };
$('btn-resign').onclick = () => {
  if (S.over || !S.chess.history().length) return;
  if (confirm('Resign this game?')) finish(S.you === 'w' ? 'b' : 'w', 'by resignation');
};
$('btn-new').onclick = () => {
  if (!S.over && S.chess.history().length > 1 && !confirm('Leave this game? It counts as a loss.')) return;
  if (!S.over && S.chess.history().length > 1) finish(S.you === 'w' ? 'b' : 'w', 'game abandoned');
  $('over').close();
  openSetup();
};
$('btn-flip').onclick = () => { S.flipped = !S.flipped; drawSquares(); };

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
// Hema's UCI_Elo for each choice (0 = no limit). Calibrated on the Stockfish UCI_Elo scale.
const strengthFor = (elo, choice) => choice === 'full' ? 0
  : Math.max(600, Math.min(2900, Math.round(choice === 'hard' ? elo + 300 : elo)));
const hemaLabel = () => S.strength ? String(S.strength) : 'full power';
$('seg-strength').addEventListener('click', () => {
  const v = getStrength();
  $('strength-hint').textContent = v === 'fair' ? 'Hema plays at about your level.'
    : v === 'hard' ? 'Hema plays about 300 points above you.' : 'No limit: Hema at about 2850. Legends only.';
});

function updateSpice() {
  const sp = spiceFor(+$('in-elo').value || 1200);
  $('spice-val').textContent = sp;
  $('spice-bar').style.width = ((sp - 25) / 75 * 100) + '%';
  $('spice-hint').textContent = sp >= 80 ? 'Hema will gamble a lot to make it fun.'
    : sp >= 50 ? 'Hema plays sharp, with the odd sacrifice.'
    : 'Hema plays close to full strength. Good luck.';
}
$('in-elo').oninput = updateSpice;

function openSetup() {
  const saved = JSON.parse(localStorage.getItem('hema.player') || '{}');
  if (saved.name) $('in-name').value = saved.name;
  if (saved.elo) $('in-elo').value = saved.elo;
  updateSpice();
  $('setup').showModal();
}
$('setup').addEventListener('close', () => {
  if ($('setup').returnValue !== 'start') return;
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
$('setup').addEventListener('cancel', (e) => { if (!S.name) e.preventDefault(); });

function newGame() {
  S.gameId++;
  S.chess = new Chess();
  S.over = false; S.running = false; S.sel = null; S.spicyPly.clear();
  S.clock = { w: S.base, b: S.base };
  S.flipped = S.you === 'b';
  S.pieces.forEach((el) => el.remove()); S.pieces.clear();
  lastResult = null;
  $('name-bottom').textContent = S.name;
  $('sub-bottom').textContent = `rating ${S.elo}`;
  $('avatar-you').textContent = (S.name[0] || 'Y').toUpperCase();
  $('sub-top').textContent = `${hemaLabel()} · spice ${S.spice}`;
  $('spice-pill').textContent = `🌶 spice ${S.spice}`;
  startEngine();
  send('ucinewgame');
  sync(); drawSquares(); renderMoves(); renderClocks(); renderScore();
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
function toast(msg) {
  const t = $('toast');
  t.textContent = msg; t.hidden = false;
  clearTimeout(toastTimer);
  toastTimer = setTimeout(() => (t.hidden = true), 2200);
}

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
      <span class="badge ${cls}">${label} · Hema ${hemaOf(e) >= 9999 ? 'full power' : esc(e.hema)}</span></div>`;
  }).join('') : '<div class="empty"><div class="big">🏆</div><p><b>Nobody has beaten Hema yet.</b><br>Be the first name on this wall.</p></div>';
}

async function loadResults() {
  if ($('sf-results').childElementCount) return;
  const d = await (await fetch('data/results.json')).json();
  $('sf-results').innerHTML = d.stockfish.map((r) => {
    const pct = Math.round(r.points / r.games * 100);
    return `<div class="sf"><div class="opp">vs ${esc(r.opponent)}</div><div class="pct">${pct}%</div>
      <div class="bar"><i style="width:${pct}%"></i></div><small>${r.points} / ${r.games} games · ${esc(r.tc)} · v${esc(r.version)}</small></div>`;
  }).join('');
  const max = Math.max(...d.steps.map((s) => Math.abs(s.elo)));
  $('steps').innerHTML = d.steps.map((s) =>
    `<div class="step"><span>${esc(s.label)}</span><div class="bar"><i class="${s.elo < 0 ? 'neg' : ''}" style="width:${Math.abs(s.elo) / max * 100}%"></i></div><b>${s.elo > 0 ? '+' : ''}${s.elo}</b></div>`).join('');
}

// ---------- start ----------
drawSquares();
sync();
showTab();
S.base = 180000;
openSetup();
