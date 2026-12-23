// Copyright (C) 2026 Onion Madder
// SPDX-License-Identifier: GPL-3.0-or-later
// Oniongine drums audio worklet: runs the drum kit and the drum sequencer
// (engine/drum_kit.*, engine/drum_sequencer.*) on the audio thread. This
// file only passes messages in and reports steps and hits out.
// The page sends the compiled WebAssembly.Module in processorOptions.
'use strict';

class OniongineDrumsProcessor extends AudioWorkletProcessor {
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
      case 'hit': w.og_trigger(m.drum, m.accent ? 1 : 0); break;
      case 'cell': w.og_seq_set_hit(m.drum, m.step, m.on ? 1 : 0); break;
      case 'accent': w.og_seq_set_accent(m.step, m.on ? 1 : 0); break;
      case 'length': w.og_seq_set_length(m.length); break;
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

registerProcessor('oniongine-drums', OniongineDrumsProcessor);
