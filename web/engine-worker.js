// Runs the HemaChess WebAssembly build in a Web Worker so the page never freezes while
// Hema thinks. The page posts UCI lines; every line the engine prints is posted back.
const V = new URL(location.href).searchParams.get('v') || '0';
importScripts('engine/hemachess.js?v=' + V);

let engine = null;
const queue = [];

HemaChess({
  locateFile: (file) => 'engine/' + file + '?v=' + V,
  print: (line) => postMessage(line),
  printErr: (line) => postMessage('info string err ' + line),
}).then((mod) => {
  engine = mod;
  postMessage('ready');
  while (queue.length) run(queue.shift());
});

function run(cmd) {
  engine.ccall('hema_command', null, ['string'], [cmd]);
}

onmessage = (e) => {
  if (engine) run(e.data);
  else queue.push(e.data);
};
