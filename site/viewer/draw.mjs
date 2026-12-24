// draw.mjs – the viewer outside a browser: node draw.mjs <viewer.wasm>
// Reads a JSON list of texts, writes the list of its answers (viewer.cc).
import { readFileSync } from 'node:fs';

const zero = () => 0;
const { instance } = await WebAssembly.instantiate(
  readFileSync(process.argv[2]), {
    wasi_snapshot_preview1: {
      environ_get: zero, environ_sizes_get: zero,
      fd_close: zero, fd_seek: zero, fd_write: zero,
      proc_exit: (code) => process.exit(code || 1),
    },
  });
const x = instance.exports;
x._initialize?.();

function draw(text) {
  const bytes = new TextEncoder().encode(text);
  const at = x.alloc(bytes.length);
  new Uint8Array(x.memory.buffer, at, bytes.length).set(bytes);
  const from = x.draw(at, bytes.length);
  const memory = new Uint8Array(x.memory.buffer);
  return JSON.parse(new TextDecoder().decode(
    memory.subarray(from, memory.indexOf(0, from))));
}

process.stdout.write(JSON.stringify(
  JSON.parse(readFileSync(0, 'utf8')).map(draw)));
