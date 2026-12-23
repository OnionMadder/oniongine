# Copyright (C) 2026 Onion Madder
# SPDX-License-Identifier: GPL-3.0-or-later
"""Plants faults in a copy of esp32/Beets/Beets.ino, one at a time, and checks
that tools/beets_sketch_test.cc fails for each. Run from the repo root after
sync_esp32.py: python3 tools/plant_beets_sketch.py"""
import shutil, subprocess, sys, tempfile
from pathlib import Path
ROOT = Path(__file__).resolve().parent.parent
SRC = (ROOT / "esp32/Beets/Beets.ino").read_text(encoding="utf-8").replace("\r\n", "\n")
FAULTS = [
    ("two knob pins swapped", '{"KICK TUNE", 14, 0.40f},   {"KICK DECAY", 10, 0.45f}', '{"KICK TUNE", 10, 0.40f},   {"KICK DECAY", 14, 0.45f}'),
    ("engine order wrong", '{"SNAP", 11, 0.50f},        {"SNARE DECAY", 12, 0.40f}', '{"SNARE DECAY", 12, 0.40f}, {"SNAP", 11, 0.50f}'),
    ("clock pin wrong", "PIN_CLOCK = 48", "PIN_CLOCK = 47"),
    ("knobs stop short of the top", ": 3050.0f;", ": 3250.0f;"),
    ("the ends never quite reached", "smooth[a] > 0.999f ? 1.0f : (smooth[a] < 0.001f ? 0.0f : smooth[a])", "smooth[a]"),
    ("CV reads 0 to 3.05 V", "a == A_PATTERN_CV ? 3000.0f : 3050.0f", "3050.0f"),
    ("CV not added", "level[A_PATTERN] + level[A_PATTERN_CV]", "level[A_PATTERN]"),
    ("no hold between beats", "at < beat - 0.25f || at > beat + 1.25f", "at < beat || at > beat + 1"),
    ("no hold on TEMPO", "fabsf(want - (float)bpm) > 0.75f", "fabsf(want - (float)bpm) > 0.5f"),
    ("TEMPO range", "BPM_MAX = 180.0f", "BPM_MAX = 200.0f"),
    ("a beat changes at once", "    seq.Cue(p);\n", "    seq.Cue(p);\n    if (started) seq.Start();\n"),
    ("swing never quite straight", "level[A_SWING] < 0.02f ? 0.0f : ", ""),
    ("no bounce filter", "now - clock_last_us > 1000", "now - clock_last_us > 0 || true"),
    ("swing off under a clock", "    seq.Clock();\n", "    seq.set_swing(0.0f);\n    seq.Clock();\n"),
    ("never lets go of the clock", "now - clock_heard_ms > CLOCK_GONE_MS", "false"),
    ("lets go too soon", "CLOCK_GONE_MS = 4000", "CLOCK_GONE_MS = 400"),
    ("no fresh start after the clock", "    seq.Start();   // the own", "    // the own"),
    ("RESET ignored", "    seq.Reset();\n", ""),
    ("the clock does not wait for RESET", "clocks_ready != clocks_seen", "clock_pulses != clocks_seen"),
    ("half volume", "VOLUME = 1.0f", "VOLUME = 0.5f"),
    ("right channel silent", "frames[2 * i + 1] = s;", "frames[2 * i + 1] = 0;"),
    ("DAC open from the start", "digitalWrite(PIN_XSMT, LOW);", "digitalWrite(PIN_XSMT, HIGH);"),
    ("a knob not sent", "p < DrumKit::NUM_PARAMS; ++p) {\n    const float v", "p < DrumKit::NUM_PARAMS - 1; ++p) {\n    const float v"),
]
missed = 0
with tempfile.TemporaryDirectory() as t:
    t = Path(t)
    shutil.copytree(ROOT / "esp32/Beets/src", t / "src")
    for name, old, new in [("nothing (control)", "", "")] + FAULTS:
        if old and SRC.count(old) != 1: print("NOT PLANTED", name, SRC.count(old)); missed += 1; continue
        (t / "Beets.ino").write_text(SRC.replace(old, new) if old else SRC, encoding="utf-8")
        subprocess.run(["g++", "-O2", "-std=gnu++17", "-w", "-Itools/esp32_stub", f"-I{t}", "engine/drum_kit.cc", "engine/drum_sequencer.cc",
                        "engine/drum_patterns.cc", "tools/beets_sketch_test.cc", "-o", str(t / "x")], cwd=ROOT, check=True)
        try: r = subprocess.run([str(t / "x")], capture_output=True, text=True, timeout=30); bad, out = r.returncode != 0, r.stdout
        except subprocess.TimeoutExpired: bad, out = True, "FAIL  never finished"
        ok = bad == bool(old)
        missed += not ok
        print("ok    " if ok else "MISSED", name, "|", next((l[6:] for l in out.splitlines() if l.startswith("FAIL")), ""))
print(f"{missed} missed of {len(FAULTS)}"); sys.exit(missed > 0)
