// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine drum bench: pads, a step grid and the knobs, all talking to the
// drum kit and drum sequencer in drums_worklet.js.
'use strict';
(() => {
  // In the engine's order (engine/drum_kit.cc kParams and the Drum enum).
  // The bench checks both counts against the engine so they cannot drift.
  const PARAMS = ['KICK TUNE', 'KICK DECAY', 'KICK PUNCH', 'SNARE TUNE', 'SNARE SNAP', 'SNARE DECAY',
    'TOM TUNE', 'TOM DECAY', 'CLAP DECAY', 'HAT TONE', 'CH DECAY', 'OH DECAY', 'ACCENT'];
  const DRUMS = ['Kick', 'Snare', 'Clap', 'Rim', 'Tom', 'Closed hat', 'Open hat'];
  const MAX = 32;

  const $ = (id) => document.getElementById(id);
  let ctx = null, node = null, module = null, defaults = [];
  const send = (m) => { if (node) node.port.postMessage(m); };

  // ---- the beat: one row per drum, then the accent row ----
  const START = [
    'x...x...x...x.x.',   // kick
    '....x.......x...',   // snare
    '............x...',   // clap
    '..x.......x.....',   // rim
    '..............xx',   // tom
    'x.x.x.x.x.x.x...',   // closed hat
    '..............x.',   // open hat
    'x...x.......x...',   // accent
  ];
  const cells = START.map((row) => Array.from({ length: MAX }, (_, s) => row[s] === 'x'));
  let length = 16;

  function sendCell(r, s) {
    if (r < DRUMS.length) send({ type: 'cell', drum: r, step: s, on: cells[r][s] });
    else send({ type: 'accent', step: s, on: cells[r][s] });
  }
  function sendBeat() {
    for (let r = 0; r < cells.length; r++) for (let s = 0; s < MAX; s++) sendCell(r, s);
    send({ type: 'length', length });
  }

  function buildGrid() {
    const g = $('grid');
    g.innerHTML = '';
    const head = g.insertRow();
    head.appendChild(Object.assign(document.createElement('th'), { textContent: 'Step' }));
    for (let s = 0; s < length; s++) {
      const th = document.createElement('th');
      th.scope = 'col'; th.textContent = s + 1; th.dataset.step = s;
      head.appendChild(th);
    }
    [...DRUMS, 'Accent'].forEach((label, r) => {
      const tr = g.insertRow();
      const th = document.createElement('th');
      th.scope = 'row'; th.textContent = label;
      tr.appendChild(th);
      for (let s = 0; s < length; s++) {
        const td = tr.insertCell();
        td.dataset.step = s;
        const el = document.createElement('input');
        el.type = 'checkbox'; el.checked = cells[r][s];
        el.setAttribute('aria-label', `${label}, step ${s + 1}`);
        el.onchange = () => { cells[r][s] = el.checked; sendCell(r, s); };
        td.appendChild(el);
      }
    });
  }

  $('length').onchange = () => { length = +$('length').value; buildGrid(); send({ type: 'length', length }); };
  $('clear').onclick = () => { cells.forEach((row) => row.fill(false)); buildGrid(); sendBeat(); };
  $('bpm').oninput = () => { $('bpmv').value = $('bpm').value; send({ type: 'bpm', bpm: +$('bpm').value }); };

  // ---- pads ----
  function hit(drum, accent) {
    if (!node) { $('status').textContent = 'Start the sound first.'; return; }
    send({ type: 'hit', drum, accent });
  }
  DRUMS.forEach((name, d) => {
    const b = document.createElement('button');
    b.type = 'button';
    b.innerHTML = `${name} <kbd>${d + 1}</kbd>`;
    b.onclick = (e) => hit(d, e.shiftKey);
    $('pads').appendChild(b);
  });
  document.addEventListener('keydown', (e) => {
    if (e.repeat || e.ctrlKey || e.metaKey || e.altKey) return;
    // with Shift held, the number row types symbols, so read the key code
    const m = /^Digit([1-7])$/.exec(e.code);
    if (!m) return;
    e.preventDefault();
    hit(+m[1] - 1, e.shiftKey);
  });

  // ---- knobs ----
  function buildKnobs() {
    const box = $('knobs');
    PARAMS.forEach((name, i) => {
      const lab = document.createElement('label');
      const v = Math.round(defaults[i] * 100);
      lab.innerHTML = `${name} <input type="range" min="0" max="100" value="${v}"> <output>${v}</output>`;
      const input = lab.querySelector('input'), out = lab.querySelector('output');
      input.oninput = () => { out.value = input.value; send({ type: 'param', index: i, value: input.value / 100 }); };
      box.appendChild(lab);
    });
  }

  // ---- start ----
  async function load() {
    const bytes = await (await fetch('out/oniongine_drums.wasm')).arrayBuffer();
    module = await WebAssembly.compile(bytes);
    const probe = (await WebAssembly.instantiate(module, {})).exports;
    if (probe.og_num_params() !== PARAMS.length) {
      throw new Error(`engine has ${probe.og_num_params()} knobs, the bench lists ${PARAMS.length}`);
    }
    if (probe.og_num_drums() !== DRUMS.length) {
      throw new Error(`engine has ${probe.og_num_drums()} drums, the bench lists ${DRUMS.length}`);
    }
    defaults = PARAMS.map((_, i) => probe.og_param_default(i));
    buildKnobs();
  }

  $('start').onclick = async () => {
    if (ctx) return;
    $('status').textContent = 'Loading...';
    try {
      ctx = new AudioContext({ sampleRate: 48000 });
      await ctx.audioWorklet.addModule('drums_worklet.js');
      node = new AudioWorkletNode(ctx, 'oniongine-drums', {
        numberOfInputs: 0, outputChannelCount: [2], processorOptions: { module },
      });
      node.connect(ctx.destination);
      node.port.onmessage = (e) => {
        if (e.data.type !== 'step') return;
        document.querySelectorAll('#grid .now').forEach((el) => el.classList.remove('now'));
        document.querySelectorAll(`#grid [data-step="${e.data.step}"]`).forEach((el) => el.classList.add('now'));
      };
      document.querySelectorAll('#knobs input').forEach((inp, i) => send({ type: 'param', index: i, value: inp.value / 100 }));
      sendBeat();
      send({ type: 'bpm', bpm: +$('bpm').value });
      $('start').textContent = 'Sound on';
      $('start').disabled = true;
      $('play').disabled = false;
      $('status').textContent = '';
    } catch (err) {
      $('status').textContent = 'Could not start: ' + err.message;
    }
  };

  const play = $('play');
  play.setAttribute('aria-pressed', 'false');
  play.onclick = () => {
    const on = play.getAttribute('aria-pressed') !== 'true';
    play.setAttribute('aria-pressed', String(on));
    play.textContent = on ? 'Stop' : 'Play';
    send({ type: on ? 'play' : 'stop' });
    if (!on) document.querySelectorAll('#grid .now').forEach((el) => el.classList.remove('now'));
  };

  buildGrid();
  load().catch((err) => { $('status').textContent = 'Could not load the engine: ' + err.message; });
})();
