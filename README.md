# Oniongine

An original sound engine by Onion Madder, written from scratch in C++. The same
voice code runs on an ESP32 and in a web browser. Flash one of the modules
here, or use the engine to make your own.

Oniongine contains no Mutable Instruments code. Emilie Gillet's choice to open
source her work is a big part of why this is open too.

## The modules

- **CARROTS**: a choir of three little critters with a groove sequencer.
- **BEETS**: a drum machine. Seven synthesized drums, 16 two-bar beats, no samples.
- **PICKLE**: an acid line. One oscillator, a filter that screams, a step sequencer.

Play them in your browser first:
[CARROTS](https://messopedals.com/virtual/carrots/),
[BEETS](https://messopedals.com/virtual/beets/),
[PICKLE](https://messopedals.com/virtual/pickle/).
The browser versions may be newer than the code here.

The three modules in this repo are a snapshot, and they stay as they are. The
engine itself is what gets updates.

## Flash an ESP32

The easiest start is `esp32/Carrots`, which needs no knobs or jacks: just an
ESP32 DevKit (the original ESP32, such as a WROOM-32E) and a PCM5102A DAC board.

1. Wire the DAC's VIN to 3V3 and its GND to GND.
2. Connect the DAC's SCK to GND.
3. Wire the DAC's BCK to GPIO 25.
4. Wire the DAC's LCK to GPIO 27.
5. Wire the DAC's DIN to GPIO 26.
6. In the Arduino IDE, install the "esp32" boards by Espressif, 3.0 or later.
7. Open `esp32/Carrots/Carrots.ino` and pick the board "ESP32 Dev Module".
8. Set the upload speed to 115200 and upload.
9. Plug headphones or an amp into the DAC board. Start with the volume low.
10. Tap the BOOT button for the next groove. Hold it for about a second to change the chorus.

All three modules have been run on real hardware.

| sketch | what it is |
|---|---|
| `esp32/Carrots` | CARROTS with no knobs, and a CPU meter |
| `esp32/CarrotsKnobs` | CARROTS with eight pots, ROLL, and CV jacks |
| `esp32/Beets` | BEETS with knobs and jacks on an ESP32-S3, or with no knobs on an original ESP32 |
| `esp32/Pickle` | PICKLE with knobs, V/OCT, gates, and clock |

Each sketch lists its pins and settings at the top.

**Never plug Eurorack jacks straight into an ESP32.** Its pins take 0 to 3.3 V,
and modular signals go well past that. Every input needs a circuit that scales
and clamps it first. Those circuits are not in this repo.

## Make your own module

Everything you edit is in `engine/`. The copies inside each sketch are
generated, so changes made there get overwritten.

1. Make a class that extends `Voice` (`engine/voice.h`): `Init`, the knob list,
   `set_param`, `NoteOn`, `NoteOff`, and `Render`. `acid_voice.*` is the
   simplest one to copy from.
2. Use the helpers in `engine/dsp.h`: pitch, soft clip, band-limited edges,
   noise, a state variable filter.
3. Copy `esp32/Carrots` to a new folder, rename the `.ino` to match the folder,
   and swap in your voice.
4. Run `python tools/sync_esp32.py`, then upload.

House rules that keep it fast and portable:

- Use `float`, never `double`. The ESP32 does doubles in software, slowly.
- Every knob is 0 to 1. The voice decides what the range means.
- Do expensive math (`exp2f`, `tanf`) every few samples, not every sample.
- The engine never touches hardware. Pins and audio output belong in the sketch.
- Voices live in static storage, with no `new` or `delete`.

## Layout

```
engine/   the engine and voices, plain C++
esp32/    one Arduino sketch per module
web/      browser builds, and test pages for PICKLE and BEETS
tools/    tests, and the script that copies engine/ into the sketches
```

## Tests

On Linux or WSL, with g++ and Python 3:

```bash
mkdir -p build
g++ -O2 -std=c++17 -Iengine engine/acid_voice.cc tools/render_test.cc -o build/render_test && build/render_test build/acid.wav
g++ -O2 -std=c++17 -Iengine engine/sequencer.cc engine/patterns.cc tools/seq_test.cc -o build/seq_test && build/seq_test
g++ -O2 -std=c++17 -Iengine engine/critter_choir.cc engine/choir_sequencer.cc tools/choir_test.cc -o build/choir_test && build/choir_test build/choir.wav build/chorus.wav
g++ -O2 -std=c++17 -Iengine engine/drum_kit.cc engine/drum_sequencer.cc engine/drum_patterns.cc tools/drum_test.cc -o build/drum_test && build/drum_test build/drums.wav
g++ -O2 -std=gnu++17 -Itools/esp32_stub -Iesp32/Beets engine/drum_kit.cc engine/drum_sequencer.cc engine/drum_patterns.cc tools/beets_sketch_test.cc -o build/beets_test && build/beets_test
bash tools/check_sketch.sh
```

`check_sketch.sh` compiles the sketches against stand-in headers. It catches
typos, not hardware problems.

For the test pages, run `python -m http.server` inside `web/` and open
`http://localhost:8000`.

## Contributing

Bug reports and ideas are welcome, but I'm not taking code contributions.

## License

Copyright (C) 2026 Onion Madder. Oniongine is free software under the
[GNU General Public License, version 3](LICENSE) or later. You can use it,
change it, and sell things made with it. If you distribute it or firmware built
on it, you have to pass on the source under the same license.

The license covers the code. It does not cover the names Onion Madder,
Oniongine, CARROTS, BEETS, and PICKLE, or the panel art. Say your module is
built on Oniongine, but give it its own name.
