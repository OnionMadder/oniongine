// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine audio worklet: runs the WebAssembly engine on the audio thread.
// The step sequencer is in the engine (engine/sequencer.*), the same one the
// ESP32 runs; this file only passes messages in and reports steps out.
// The page sends the compiled WebAssembly.Module in processorOptions.
'use strict';

class OniongineProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super();
    const inst = new WebAssembly.Instance(options.processorOptions.module, {});
    this.w = inst.exports;
    if (this.w.__wasm_call_ctors) this.w.__wasm_call_ctors();
    this.w.og_init(sampleRate);
    this.out = new Float32Array(this.w.memory.buffer, this.w.og_output(), 128);
    this.lastCount = 0;
    this.port.onmessage = (e) => this.onMessage(e.data);
  }

  onMessage(m) {
    const w = this.w;
    switch (m.type) {
      case 'param': w.og_set_param(m.index, m.value); break;
      case 'on': w.og_note_on(m.note, m.accent ? 1 : 0, m.slide ? 1 : 0); break;
      case 'off': w.og_note_off(); break;
      case 'pattern':
        m.steps.forEach((s, i) => w.og_seq_set_step(i, s.note,
          (s.accent ? 1 : 0) | (s.slide ? 2 : 0) | (s.rest ? 4 : 0)));
        w.og_seq_set_length(m.steps.length);
        w.og_seq_set_root(m.root);
        break;
      case 'random': {
        // the engine writes the line; send it back so the page can show it
        w.og_seq_set_length(m.length);
        w.og_seq_randomize(m.seed);
        const steps = [];
        for (let i = 0; i < m.length; i++) {
          const p = w.og_seq_get_step(i);
          steps.push({ note: Math.floor(p / 8), accent: !!(p & 1), slide: !!(p & 2), rest: !!(p & 4) });
        }
        this.port.postMessage({ type: 'pattern', steps });
        break;
      }
      case 'bpm': w.og_seq_set_bpm(m.bpm); break;
      case 'play': w.og_seq_start(); break;
      case 'stop': w.og_seq_stop(); break;
    }
  }

  process(inputs, outputs) {
    const ch = outputs[0];
    const frames = ch[0].length;
    this.w.og_render(frames);
    if (this.out.buffer !== this.w.memory.buffer) {
      this.out = new Float32Array(this.w.memory.buffer, this.w.og_output(), 128);
    }
    for (let c = 0; c < ch.length; c++) ch[c].set(this.out.subarray(0, frames));
    const count = this.w.og_seq_count();
    if (count !== this.lastCount) {
      this.lastCount = count;
      const step = this.w.og_seq_current();
      if (step >= 0) this.port.postMessage({ type: 'step', step });
    }
    return true;
  }
}

registerProcessor('oniongine', OniongineProcessor);
