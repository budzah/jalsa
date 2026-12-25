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

  // What the FM-1's screen shows, read from its own picture (app/ui/pages.c draws it): a page has a coloured strip over an ink
  // line, and the steps, which have the strip too, are dark under it. A page of more than one leaf has a dot for each, the one
  // that shows filled: on the right in English, on the left in Arabic. A page opens on the leaf where it was left, by the
  // panel as well as by a card, so a card looks and never counts on where it was.
  const px = (x, y) => lctx.getImageData(x, y, 1, 1).data, light = (x, y) => { const c = px(x, y); return c[0] + c[1] + c[2] > 640; };
  const ink = (x, y) => { const c = px(x, y); return c[0] + c[1] + c[2] < 90; };
  const pageOpen = () => { for (let x = 0; x < 240; x += 3) if (!ink(x, 43)) return false; return !ink(1, 41) && !ink(1, 60); };
  function leafOf(n) {                                     // { leaf, arabic } of the open page of n leaves, or null
    if (!pageOpen()) return null;
    for (const arabic of [false, true]) {
      const x0 = arabic ? 14 : 240 - 14 * n, at = [...Array(n).keys()].map((i) => x0 + 14 * i);
      if (!at.every((x) => light(x - 4, 33) && light(x + 4, 33))) continue;
      const full = at.map((x) => light(x, 33));
      if (full.filter(Boolean).length === 1) return { leaf: full.indexOf(true), arabic };
    }
    return null;
  }
  async function until(f, ms = 900) {
    for (const end = performance.now() + ms; ; await sleep(20)) { const v = f(); if (v || performance.now() > end) return v; }
  }
  // no page open, and nothing held down from before (a Shift-click): SELECT turns the rhythms again and not a page's leaves
  async function home() {
    if (latched || keyLatched) { latched = keyLatched = 0; syncButtons(); syncKeys(); await sleep(60); }
    if (pageOpen()) { await press("HOME"); await until(() => !pageOpen()); }
  }
  async function language() {
    const LEAVES = 3, LANGUAGE = 2;                        // the Settings page: three leaves, the language on the last, KNOB1
    holdDown("cardHOME", "btn", buttons.HOME.bit); show(buttons.HOME); await sleep(80);
    await press("GLO"); letGo("cardHOME");
    const was = await until(() => leafOf(LEAVES));
    if (!was) { await home(); return false; }
    await knob("SELECT", LANGUAGE - was.leaf);
    const there = await until(() => { const s = leafOf(LEAVES); return s && s.leaf === LANGUAGE && s; });
    if (there) await knob("KNOB1", there.arabic ? -1 : 1);
    const done = there && await until(() => { const s = leafOf(LEAVES); return s && s.arabic !== there.arabic; });
    await sleep(500);
    if (there) { await knob("SELECT", was.leaf - LANGUAGE); await until(() => (leafOf(LEAVES) || {}).leaf === was.leaf); }   // the leaf it was on
    await home();
    return !!done;
  }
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
      return await language() ? "The screen has changed language. On the FM-1, you will find this on the Settings page."
        : "The language did not change. Hold HOME and press GLO to open Settings, and look for it there.";
    },
  };
  let busy = false;
  for (const b of cards) b.addEventListener("click", async (e) => {
    if (busy || b.disabled) return;
    busy = true;
    b.classList.add("down");
    try { await home(); now.textContent = await DO[b.dataset.do](); } finally { b.classList.remove("down"); busy = false; }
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

  // MIDI: the base's own part (base/web/emu/parts/midi.js) puts its button and its two lists into the bar when the FM-1 is
  // switched on. Here it gets a plainer name and the first place, and a keyboard that is there is chosen by itself
  const noMidi = !navigator.requestMIDIAccess;
  document.querySelector(noMidi ? ".has-midi" : ".no-midi").remove();
  function midiBox(box) {
    if (noMidi) { box.remove(); return; }
    const [ask, pick] = box.children, [input] = pick.querySelectorAll("select");
    ask.textContent = "Connect a MIDI keyboard";
    document.querySelector(".bar").prepend(box);
    const said = (s) => { now.textContent = s; };
    function look() {
      if (pick.hidden) return;
      const ports = [...input.options].map((o) => o.value).filter(Boolean);
      const real = ports.filter((n) => !/through|virtual|iac/i.test(n));
      if (!input.value && !chosen && real.length) { input.value = real[0]; input.dispatchEvent(new Event("change")); }
      const s = input.value ? `${input.value} is connected. Play it.` : ports.length ? "Choose your keyboard under MIDI in." : "No MIDI keyboard found. Plug one in, and it will appear here.";
      if (s !== last) { last = s; said(s); }
    }
    let chosen = false, last = "";
    input.addEventListener("change", (e) => { if (e.isTrusted) chosen = true; look(); });
    new MutationObserver(look).observe(pick, { attributes: true, childList: true, subtree: true });
    look();
  }
  new MutationObserver((_, o) => { const box = document.querySelector(".bar .midi"); if (box) { o.disconnect(); midiBox(box); } })
    .observe(document.querySelector(".bar"), { childList: true });

  // the cards wait for the switch
  new MutationObserver(() => {
    if (controls.inert) return;
    for (const b of cards) b.disabled = false;
    now.textContent = "It's on. Press “Start the band”, then play the keys.";
    knobs.SELECT.hit.focus({ preventScroll: true });
  }).observe(controls, { attributes: true, attributeFilter: ["inert"] });
}
