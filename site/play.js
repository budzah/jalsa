// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 Budzah
// The cards under the FM-1: each works a control of the panel as a hand would, and shows which one it was. It uses the
// page's own names (base/web/emu/index.html): buttons, knobs, keys, turn, holdDown, letGo, controls, device.
"use strict";
if (matchMedia("(pointer: coarse)").matches || (navigator.maxTouchPoints > 0 && Math.min(screen.width, screen.height) < 600)) document.body.classList.add("touch");
{
  const cards = [...document.querySelectorAll(".cards button")], now = document.getElementById("now");
  const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
  const show = (c) => { c.g.classList.remove("show"); void c.g.getBoundingClientRect(); c.g.classList.add("show"); setTimeout(() => c.g.classList.remove("show"), 1900); };
  async function press(label, ms = 90) {
    show(buttons[label]);
    holdDown("card" + label, "btn", buttons[label].bit);
    await sleep(ms);
    letGo("card" + label);
    await sleep(60);
  }
  async function knob(label, n) {
    show(knobs[label]);
    for (let i = 0; i < Math.abs(n); i++) { turn(knobs[label], Math.sign(n)); await sleep(70); }
  }
  const playing = () => !!buttons.PLAY.wasLit;            // PLAY's own light says whether the band plays
  // the language is kept by the FM-1 itself; what it was last set to here is kept beside it, for the next visit
  const arabic = () => { try { return !!localStorage.getItem(STORE_KEY) && !!prefs.arabic; } catch { return false; } };
  const DO = {
    async play() { const was = playing(); await press("PLAY"); return was ? "The band has stopped." : "The band is playing. Try the keys, or ask for a song."; },
    async song() { await press("ARP", 750); return "JALSA is writing a song. It lasts a few minutes. Press it again to stop it, or play along."; },
    async rhythm() { await knob("SELECT", 1); return "A new rhythm, with its own place on the screen. There are nine."; },
    async instrument() { await knob("PRESETS", 1); return "A new instrument for your keys. There are eight, so press a few keys."; },
    async scale() { await knob("ALGORITHM", 1); return "A new Arabic scale (maqam). The keys and the band have both moved to it."; },
    async drums() { await press("SEL"); return "More drums. On the FM-1, hold SEL for fewer."; },
    async fill() { await press("EDIT"); return playing() ? "A drum fill is coming at the end of the bar." : "The fill needs the band. Start the band first."; },
    async drone() { await press("ENV"); return "The drone, then the accompaniment, then both, then neither."; },
    async steps() { await press("SEQ"); return "The white keys are now the steps of the beat. Touch one to add or remove a stroke. Press this again to go back."; },
    async language() {
      holdDown("cardHOME", "btn", buttons.HOME.bit); show(buttons.HOME); await sleep(80);
      await press("GLO"); letGo("cardHOME"); await sleep(120);
      await knob("SELECT", 2); await sleep(120); await knob("KNOB1", arabic() ? -1 : 1);
      prefs.arabic = !arabic(); savePrefs();
      await sleep(600); await knob("SELECT", -2); await press("HOME");                        // the page is left on its first leaf, as it was
      return "The screen has changed language. On the FM-1, you will find this on the Settings page.";
    },
  };
  let busy = false;
  for (const b of cards) b.addEventListener("click", async (e) => {
    if (busy || b.disabled) return;
    busy = true;
    b.classList.add("down");
    try { now.textContent = await DO[b.dataset.do](); } finally { b.classList.remove("down"); busy = false; }
    if (e.detail) knobs.SELECT.hit.focus({ preventScroll: true });      // a mouse or a finger: the letter keys play again
  });
  const start = document.querySelector('[data-do="play"] b');
  setInterval(() => { const s = playing() ? "Stop the band" : "Start the band"; if (start.textContent !== s) start.textContent = s; }, 250);

  // the letters play from anywhere on the page, not only while the panel has the focus (there the page's own code answers)
  document.addEventListener("keydown", (e) => {
    const m = KEYMAP[e.code];
    if (!m || controls.inert || !shortcuts.checked || e.target !== document.body || e.repeat || e.metaKey || e.ctrlKey || e.altKey) return;
    knobs.SELECT.hit.focus({ preventScroll: true });
    holdDown("k" + e.code, m.key !== undefined ? "key" : "btn", m.key !== undefined ? m.key : m.btn);
  });

  // the computer keys, written on the keys they play
  const put = (i, s) => { const r = keys[i].g.querySelector("rect"), t = panel.text(keys[i].g, +r.getAttribute("x") + r.getAttribute("width") / 2,
    +r.getAttribute("y") + +r.getAttribute("height") - 14, s, 17); t.setAttribute("class", "letter"); t.removeAttribute("fill"); };
  "QWERTYUIASDFGHJK".split("").forEach((c, i) => put(PANEL_WHITE_K[i], c));
  "1234567890-".split("").forEach((c, i) => put(PANEL_BLACK_K[i], c));
  const letters = () => document.body.classList.toggle("letters-off", !shortcuts.checked);
  shortcuts.addEventListener("change", letters);
  letters();

  // the cards wait for the switch
  new MutationObserver(() => {
    if (controls.inert) return;
    for (const b of cards) b.disabled = false;
    now.textContent = "It's on. Press “Start the band”, then play the keys.";
    knobs.SELECT.hit.focus({ preventScroll: true });
  }).observe(controls, { attributes: true, attributeFilter: ["inert"] });
}
