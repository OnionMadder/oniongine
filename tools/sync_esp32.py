# Copyright (C) 2026 Onion Madder
# SPDX-License-Identifier: GPL-3.0-or-later
"""Copy the engine into every ESP32 sketch under esp32/ (each one that has a
.ino), which Arduino needs inside the sketch folder. engine/ is the only place to edit; the copies are overwritten.
Arduino compiles .cpp, so each .cc is copied under that name.

usage: python tools/sync_esp32.py          (copies)
       python tools/sync_esp32.py --check  (exits 1 if the copies are stale)
"""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
SRC = ROOT / "engine"
SKETCHES = sorted(d for d in (ROOT / "esp32").iterdir()
                  if d.is_dir() and (d / (d.name + ".ino")).exists())
NOTE = "// GENERATED COPY of engine/{name}: edit that file and run tools/sync_esp32.py\n"


def wanted():
    out = {}
    for f in sorted(SRC.iterdir()):
        if f.suffix in (".h", ".cc"):
            name = f.stem + (".cpp" if f.suffix == ".cc" else ".h")
            out[name] = NOTE.format(name=f.name) + f.read_text(encoding="utf-8")
    return out


def sync(dst, want, check):
    stale = [n for n, t in want.items()
             if not (dst / n).exists() or (dst / n).read_text(encoding="utf-8") != t]
    extra = [f.name for f in dst.glob("*") if f.name not in want] if dst.exists() else []
    rel = dst.relative_to(ROOT)
    if check:
        for n in stale + extra:
            print(f"stale: {rel}/{n}")
        return bool(stale or extra)
    dst.mkdir(parents=True, exist_ok=True)
    for n in extra:
        (dst / n).unlink()
    for n, t in want.items():
        (dst / n).write_text(t, encoding="utf-8", newline="")
    print(f"copied {len(want)} files to {rel}, removed {len(extra)}")
    return False


def main():
    want = wanted()
    check = "--check" in sys.argv
    bad = False
    for sketch in SKETCHES:
        bad = sync(sketch / "src" / "oniongine", want, check) or bad
    if check:
        sys.exit(1 if bad else 0)


main()
