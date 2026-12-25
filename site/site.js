// site.js – what the pages do: the theme, the tabs, copying.
"use strict";

const root = document.documentElement;
const theme = document.querySelector(".theme");
const system = matchMedia("(prefers-color-scheme: dark)");
const dark = () => root.dataset.theme ? root.dataset.theme === "dark" : system.matches;

// What the style does not reach: the button's state, and which picture is taken.
function follow() {
  theme.setAttribute("aria-pressed", dark());
  if (!root.dataset.theme) return;
  for (const source of document.querySelectorAll("picture source")) source.media = dark() ? "all" : "not all";
}
theme.addEventListener("click", () => {
  root.dataset.theme = dark() ? "light" : "dark";
  try { localStorage.setItem("theme", root.dataset.theme); } catch { /* it is only not kept */ }
  follow();
});
system.addEventListener("change", follow);
follow();

// Told to those who do not see the button change.
const heard = document.createElement("p");
heard.className = "unseen";
heard.setAttribute("role", "status");
document.body.append(heard);

async function copy(button, text) {
  const said = button.textContent;
  try {
    await navigator.clipboard.writeText(text);
    button.textContent = "Copied";
  } catch {
    button.textContent = "Not allowed";
  }
  heard.textContent = button.textContent;
  setTimeout(() => { button.textContent = said; heard.textContent = ""; }, 1600);
}

for (const pre of document.querySelectorAll(".code pre")) {
  const button = document.createElement("button");
  button.className = "copy";
  button.type = "button";
  button.textContent = "Copy";
  button.addEventListener("click", () => copy(button, pre.innerText.trimEnd()));
  pre.after(button);
}

for (const tabs of document.querySelectorAll(".tabs")) {
  const buttons = [...tabs.querySelectorAll("button")];
  for (const b of buttons) {
    const panel = b.getAttribute("aria-controls");
    b.id = `${panel}-tab`;
    document.getElementById(panel).setAttribute("aria-labelledby", b.id);
  }
  const show = (chosen) => {
    for (const b of buttons) {
      const on = b === chosen;
      b.setAttribute("aria-selected", on);
      b.tabIndex = on ? 0 : -1;
      document.getElementById(b.getAttribute("aria-controls")).hidden = !on;
    }
  };
  tabs.addEventListener("click", (e) => { if (e.target.matches("button")) show(e.target); });
  tabs.addEventListener("keydown", (e) => {
    const step = { ArrowRight: 1, ArrowLeft: -1 }[e.key];
    if (!step) return;
    const at = buttons.indexOf(document.activeElement);
    const next = buttons[(at + step + buttons.length) % buttons.length];
    show(next);
    next.focus();
  });
  show(buttons[0]);
}
