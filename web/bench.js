// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine test bench: knobs, a 16-step pattern and the computer keys,
// all talking to the engine in worklet.js.
'use strict';
(() => {
  // In the engine's order (engine/acid_voice.cc kParams). The bench checks the
  // count against the engine so the two cannot drift silently.
  const PARAMS = ['TUNE', 'CUTOFF', 'RESO', 'ENV MOD', 'DECAY', 'ACCENT', 'WAVE'];
  const NAMES = ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'];
  const noteName = (n) => NAMES[((n % 12) + 12) % 12] + (Math.floor(n / 12) - 1);

  const $ = (id) => document.getElementById(id);
  let ctx = null, node = null, module = null, defaults = [];
  const send = (m) => { if (node) node.port.postMessage(m); };

  // ---- the pattern: notes are semitones above the root ----
  let steps = [
    [0, 1, 0, 0], [0, 0, 0, 0], [12, 0, 1, 0], [0, 0, 0, 0],
    [3, 1, 0, 0], [0, 0, 0, 1], [0, 0, 1, 0], [7, 0, 0, 0],
    [0, 0, 0, 0], [10, 1, 1, 0], [12, 0, 0, 0], [0, 0, 0, 1],
    [5, 0, 0, 0], [3, 1, 0, 0], [15, 0, 1, 0], [12, 0, 0, 0],
  ].map(([note, accent, slide, rest]) => ({ note, accent: !!accent, slide: !!slide, rest: !!rest }));

  const root = $('root');
  for (let n = 33; n <= 57; n++) root.add(new Option(noteName(n), n, false, n === 45));

  function sendPattern() { send({ type: 'pattern', steps, root: +root.value }); }

  function buildGrid() {
    const g = $('grid');
    g.innerHTML = '';
    const head = g.insertRow();
    head.appendChild(Object.assign(document.createElement('th'), { textContent: 'Step' }));
    steps.forEach((_, i) => {
      const th = document.createElement('th');
      th.scope = 'col'; th.textContent = i + 1; th.dataset.step = i;
      head.appendChild(th);
    });
    const rows = [['Note', 'note'], ['Accent', 'accent'], ['Slide', 'slide'], ['Rest', 'rest']];
    for (const [label, key] of rows) {
      const tr = g.insertRow();
      const th = document.createElement('th');
      th.scope = 'row'; th.textContent = label;
      tr.appendChild(th);
      steps.forEach((st, i) => {
        const td = tr.insertCell();
        td.dataset.step = i;
        let el;
        if (key === 'note') {
          el = document.createElement('select');
          for (let s = 0; s <= 24; s++) el.add(new Option('+' + s, s, false, s === st.note));
          el.onchange = () => { st.note = +el.value; sendPattern(); };
        } else {
          el = document.createElement('input');
          el.type = 'checkbox'; el.checked = st[key];
          el.onchange = () => { st[key] = el.checked; sendPattern(); };
        }
        el.setAttribute('aria-label', `${label}, step ${i + 1}`);
        td.appendChild(el);
      });
    }
  }

  // The engine writes the random line (Sequencer::Randomize) and sends it
  // back, so the bench shows exactly what the ESP32 would play from that seed.
  $('random').onclick = () => {
    if (!node) { $('status').textContent = 'Start the sound first.'; return; }
    send({ type: 'random', length: steps.length, seed: Math.floor(Math.random() * 0x7fffffff) });
  };
  root.onchange = sendPattern;
  $('bpm').oninput = () => { $('bpmv').value = $('bpm').value; send({ type: 'bpm', bpm: +$('bpm').value }); };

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
    const bytes = await (await fetch('out/oniongine.wasm')).arrayBuffer();
    module = await WebAssembly.compile(bytes);
    const probe = (await WebAssembly.instantiate(module, {})).exports;
    if (probe.og_num_params() !== PARAMS.length) {
      throw new Error(`engine has ${probe.og_num_params()} knobs, the bench lists ${PARAMS.length}`);
    }
    defaults = PARAMS.map((_, i) => probe.og_param_default(i));
    buildKnobs();
  }

  $('start').onclick = async () => {
    if (ctx) return;
    $('status').textContent = 'Loading...';
    try {
      ctx = new AudioContext({ sampleRate: 48000 });
      await ctx.audioWorklet.addModule('worklet.js');
      node = new AudioWorkletNode(ctx, 'oniongine', {
        numberOfInputs: 0, outputChannelCount: [2], processorOptions: { module },
      });
      node.connect(ctx.destination);
      node.port.onmessage = (e) => {
        if (e.data.type === 'pattern') {
          steps = e.data.steps;
          buildGrid();
          send({ type: 'pattern', steps, root: +root.value });
          return;
        }
        if (e.data.type !== 'step') return;
        document.querySelectorAll('#grid .now').forEach((el) => el.classList.remove('now'));
        document.querySelectorAll(`#grid [data-step="${e.data.step}"]`).forEach((el) => el.classList.add('now'));
      };
      document.querySelectorAll('#knobs input').forEach((inp, i) => send({ type: 'param', index: i, value: inp.value / 100 }));
      sendPattern();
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

  // ---- computer keys ----
  const KEYMAP = 'awsedftgyhujk';   // C up to the next C
  const held = [];
  const inField = (t) => t && (t.tagName === 'SELECT' || (t.tagName === 'INPUT' && t.type !== 'range' && t.type !== 'checkbox'));
  document.addEventListener('keydown', (e) => {
    if (e.repeat || e.ctrlKey || e.metaKey || e.altKey || inField(e.target)) return;
    const k = KEYMAP.indexOf(e.key.toLowerCase());
    if (k < 0 || !node) return;
    e.preventDefault();
    const note = +$('oct').value + k;
    const slide = $('slidekeys').checked && held.length > 0;
    held.push(e.key.toLowerCase());
    send({ type: 'on', note, accent: e.shiftKey, slide });
  });
  document.addEventListener('keyup', (e) => {
    const key = e.key.toLowerCase();
    const i = held.indexOf(key);
    if (i < 0) return;
    held.splice(i, 1);
    if (held.length === 0) send({ type: 'off' });
    else {
      // fall back to the last key still held
      const last = held[held.length - 1];
      send({ type: 'on', note: +$('oct').value + KEYMAP.indexOf(last), accent: false, slide: $('slidekeys').checked });
    }
  });

  buildGrid();
  load().catch((err) => { $('status').textContent = 'Could not load the engine: ' + err.message; });
})();
