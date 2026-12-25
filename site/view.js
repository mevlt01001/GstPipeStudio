// view.js – draws a pipeline from its text, with the program's own code as
// WebAssembly (viewer/viewer.cc). It is loaded when it is first needed.
"use strict";

const here = document.currentScript.src.replace(/view\.js.*/, "");

let program;  // a promise of its exports
let ready = false;
function load() {
  program ??= (async () => {
    const zero = () => 0;
    const system = {
      environ_get: zero,
      environ_sizes_get: zero,
      fd_close: zero,
      fd_seek: zero,
      fd_write: zero,
      proc_exit: (code) => { throw new Error(`the viewer ended: ${code}`); },
    };
    const answer = await fetch(`${here}viewer.wasm`);
    if (!answer.ok) throw new Error(`viewer.wasm: ${answer.status}`);
    const { instance } = await WebAssembly.instantiate(
      await answer.arrayBuffer(), { wasi_snapshot_preview1: system });
    instance.exports._initialize?.();
    ready = true;
    return instance.exports;
  })();
  return program;
}

// {svg, conf, launch, link, private, elements} or {error}
async function draw(text) {
  const x = await load();
  const bytes = new TextEncoder().encode(text);
  const at = x.alloc(bytes.length);
  new Uint8Array(x.memory.buffer, at, bytes.length).set(bytes);
  const from = x.draw(at, bytes.length);
  const memory = new Uint8Array(x.memory.buffer);
  return JSON.parse(new TextDecoder().decode(
    memory.subarray(from, memory.indexOf(0, from))));
}

const field = document.getElementById("text");
const place = document.getElementById("drawing");
const said = document.getElementById("said");
const large = document.body.classList.contains("viewer");
const larger = document.getElementById("larger");  // only on the first page
const begin = large ? [...place.childNodes] : [];  // what an empty page shows
let shown = null;  // what the last good text gave

function say(text, bad = false) {
  said.textContent = text;
  said.classList.toggle("bad", bad);
}

// The page has the picture's style, for its own light and dark, and its ground.
function put(svg) {
  const picture = new DOMParser().parseFromString(svg, "image/svg+xml")
    .documentElement;
  picture.querySelectorAll("style, .paper").forEach((part) => part.remove());
  picture.classList.add("pipeline");
  if (large) picture.style.minWidth = `${picture.getAttribute("width") * 0.75}px`;
  place.replaceChildren(document.importNode(picture, true));
}

async function look() {
  const text = field.value;
  if (!text.trim()) {
    shown = null;
    place.replaceChildren(...begin);
    say("");
    return;
  }
  if (!ready) say("One moment …");
  let answer;
  try {
    answer = await draw(text);
  } catch (error) {
    program = null;
    say(`The viewer did not start (${error.message}).`, true);
    return;
  }
  if (field.value !== text) return;  // a newer one is on its way
  if (answer.error) {
    say(answer.error, true);  // the last good picture stays
    return;
  }
  shown = answer;
  put(answer.svg);
  if (larger) larger.href = larger.href.replace(/#.*|$/, new URL(answer.link).hash);
  const n = answer.elements;
  say(n === 1 ? "1 element" : `${n} elements`);
}

let waiting;
field.addEventListener("input", () => {
  clearTimeout(waiting);
  waiting = setTimeout(look, 150);
});

async function examples() {
  examples.all ??= await (await fetch(`${here}examples.json`)).json();
  return examples.all;
}

for (const button of document.querySelectorAll("[data-example]")) {
  button.addEventListener("click", async () => {
    field.value = (await examples())[button.dataset.example].launch.trim();
    await look();
    if (!button.isConnected) place.focus();  // it stood where the drawing is
  });
}

if (!large) {
  field.addEventListener("focus", load, { once: true });
} else {
  const press = (id, act) => document.getElementById(id).addEventListener(
    "click", (e) => shown ? act(e.currentTarget)
                          : say("There is no pipeline to take yet.", true));
  const save = (name, type, text) => {
    const link = document.createElement("a");
    link.href = URL.createObjectURL(new Blob([text], { type }));
    link.download = name;
    link.click();
    setTimeout(() => URL.revokeObjectURL(link.href), 10000);
  };
  press("svg", () => save("pipeline.svg", "image/svg+xml", shown.svg));
  press("conf", () => save("pipeline.conf", "text/plain", shown.conf));
  press("launch", (button) => copy(button, shown.launch));
  press("share", (button) => {
    history.replaceState(null, "", new URL(shown.link).hash);
    copy(button, shown.link);
    const out = shown.private;
    if (out.length) say(`Left out of the link: ${out.join(", ")}.`);
  });
  const open = async () => {
    const [, kind, value] = location.hash.match(/^#(p|example)=(.+)$/) ?? [];
    if (kind === "example") {
      field.value = (await examples())[value]?.launch.trim() ?? "";
    } else if (kind === "p") {
      const answer = await draw(location.hash);
      if (answer.error) { say(answer.error, true); return; }
      field.value = answer.launch.trim();
    }
    look();
  };
  addEventListener("hashchange", open);
  open();
}
