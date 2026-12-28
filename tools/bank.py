"""The factory programs. Each line names what differs from the defaults in panel.py.
    python tools/bank.py [--level]     writes src/tz_bank.h; --level first moves the volumes to what build/levels.txt measured
"""
import json
import math
import sys
from pathlib import Path

import panel

root = Path(__file__).resolve().parents[1]
TARGET_DB, PEAK_MAX = -19.0, 0.80
PROGRAMS = []


def prog(name, **v):
    for k, x in list(v.items()):
        if isinstance(x, str):
            v[k] = panel.params[panel.ID[k]][7].index(x)
    PROGRAMS.append((name, v))


def ghost(n, mode, reach, level=65, pan=None):
    v = {"g%dmode" % n: mode, "g%dreach" % n: reach, "g%dlevel" % n: level}
    if pan is not None:
        v["g%dpan" % n] = pan
    return v


def steps(d):
    """Reach for an interval of d steps of the scale"""
    return round(50 + d / 0.28, 1)


# ---- a classic theremin -------------------------------------------------------------------------------------------------------
prog("Concert Hall")
prog("Cinema Ghost", wave=22, bright=48, vib=52, vrate=6.2, glide=160, pull=25, scale="Minor", key="A", voice=10, cabinet="Radio", cabmix=45, reverb=52, size=74, echo=26, wow=25, tremble=22)
prog("Cello Hand", low=36, range=3, wave=62, bright=52, vib=40, vrate=5.0, glide=110, scale="Minor", key="D", voice=22, vowel=30, tube=30, bias=45, cabinet="Wood", cabmix=85, taper=30, breath=7, reverb=36, echo=6)
prog("Soprano", low=60, range=2, wave=44, bright=66, vib=48, vrate=5.8, vdelay=.45, voice=58, vowel=52, glide=100, scale="Major", key="F", taper=25, breath=9, reverb=50, size=70, cabmix=30)
prog("Lullaby", low=60, range=2, wave=12, bright=40, vib=24, vrate=4.6, glide=120, pull=70, scale="Major Penta", key="F", tube=8, reverb=48, echo=30, wow=22, close=420)
prog("Bass Theremin", low=24, range=3, wave=70, bright=44, vib=18, glide=70, pull=60, scale="Minor Penta", key="E", sub=45, tube=45, bias=35, cabinet="Wood", cabmix=80, couple=34, reverb=14, echo=0, taper=20, lowcut=24)
prog("Old Parlour", wave=48, bright=36, vib=44, vrate=6.0, pull=30, scale="Harmonic Minor", key="G", cabinet="Horn", cabmix=80, tube=40, bias=55, wow=45, glow=30, tone=-15, reverb=22, size=35, echo=0, breath=8)
prog("Bare Wires", pull=0, field=100, wave=30, bright=80, vib=0, tremble=26, glide=40, range=5, low=36, tube=12, cabinet="Line", reverb=8, echo=0, wow=0, glow=0, couple=45)
prog("Silver Thread", low=60, range=3, wave=5, bright=70, vib=30, glide=200, scale="Lydian", key="E", tube=0, voice=0, cabinet="Line", reverb=60, size=82, shimmer=30, echo=28, close=700)
prog("Baritone Saw", low=36, range=2, wave=100, bright=62, vib=30, vrate=5.2, scale="Dorian", key="D", pull=65, tube=50, cabinet="Wood", cabmix=90, taper=15, reverb=24, echo=14)
# ---- more than two hands ---------------------------------------------------------------------------------------------------------
prog("Three Sisters", low=55, range=2, pull=75, scale="Major", key="G", wave=34, vib=34, voice=35, vowel=48, glide=130, reverb=52, size=72, **ghost(1, "Interval", steps(2), 62, -60), **ghost(2, "Interval", steps(4), 58, 60))
prog("Mirror Lake", scale="Minor", key="A", pull=70, wave=20, vib=26, glide=220, reverb=58, size=80, shimmer=20, echo=24, **ghost(1, "Mirror", 50, 75, 50))
prog("Slow Followers", scale="Minor Penta", key="C", pull=60, wave=30, close=350, reverb=40, echo=0, **ghost(1, "Late", 52, 70, -70), **ghost(2, "Late", 68, 60, 70), **ghost(3, "Late", 78, 50, 0))
prog("Moons", scale="Lydian", key="C", pull=85, wave=16, glide=300, vib=20, close=900, reverb=62, size=84, shimmer=25, **ghost(1, "Orbit", 28, 60, -70), **ghost(2, "Orbit", 41, 52, 70), **ghost(3, "Interval", steps(-7), 55, 0))
prog("Whale", low=24, range=3, pull=0, wave=28, bright=42, glide=620, vib=14, vrate=3.2, open=420, close=1500, voice=45, vowel=12, sub=20, reverb=74, size=94, damp=60, echo=38, etime="1/2", tube=20, tone=-20, **ghost(1, "Late", 88, 60, 60))
prog("Night Choir", low=48, range=2, pull=90, scale="Minor", key="D", voice=82, vowel=26, wave=58, vib=32, vhuman=80, open=220, close=800, breath=12, glide=180, reverb=66, size=88, **ghost(1, "Interval", steps(-3), 72, -55), **ghost(2, "Interval", steps(2), 62, 55), **ghost(3, "Interval", steps(-7), 66, 0))
prog("Round Dance", scale="Dorian", key="E", pull=100, glide=30, wave=40, close=180, echo=22, reverb=28, **ghost(1, "Late", 62, 72, -50), **ghost(2, "Mirror", 50, 55, 50))
# ---- the field misbehaves -----------------------------------------------------------------------------------------------------------
prog("Saucer Landing", pull=0, range=4, wave=26, vib=100, vrate=9.0, vdelay=0, vhuman=8, glide=900, reverb=52, echo=48, etime="1/8", repeats=62, weather=22, close=900, **ghost(1, "Orbit", 88, 40, 60))
prog("Between Stations", spark=82, pull=0, field=60, wave=30, tremble=30, weather=30, cabinet="Radio", cabmix=100, vib=16, echo=10, reverb=20, tube=35, glide=60)
prog("Broken Field", feed=58, weather=62, ring=28, pull=20, scale="Hungarian", key="C#", wave=55, tremble=60, spark=35, tube=48, reverb=36, echo=32, couple=70, **ghost(1, "Orbit", 60, 45, -60))
prog("Mosquito", low=72, range=2, pull=0, wave=88, bright=90, vib=26, vrate=8.6, vdelay=0, tremble=78, glide=50, taper=0, feed=12, tube=10, cabinet="Line", reverb=14, echo=0, lowcut=300, weather=20)
prog("Storm Warning", low=36, range=4, weather=90, spark=40, wave=45, glide=400, scale="Whole Tone", pull=30, close=1200, reverb=64, size=90, echo=30, **ghost(1, "Interval", steps(3), 55, -70), **ghost(2, "Mirror", 62, 50, 70))
prog("Bell In A Bottle", ring=88, wave=8, pull=100, scale="Minor Penta", key="A", glide=20, vib=8, open=12, close=900, swell=80, reverb=46, echo=34, tube=5, cabmix=20)
prog("Feedback Bird", low=60, range=3, feed=42, wave=18, vib=60, vrate=7.4, glide=60, pull=0, reverb=38, echo=36, etime="1/8 D", close=90, tremble=30)
prog("Zero Beat", low=24, range=4, field=100, couple=92, wave=60, bright=55, pull=0, vib=0, tremble=8, tube=38, sub=0, cabinet="Wood", cabmix=60, reverb=20, echo=12, lowcut=22)
prog("Ghost Radio", spark=48, scale="Harmonic Minor", key="B", pull=65, cabinet="Radio", cabmix=90, wow=55, wave=42, vib=46, tremble=20, tone=-10, reverb=34, echo=24, **ghost(1, "Late", 66, 55, 40))
# ---- for keys and pads --------------------------------------------------------------------------------------------------------------------
prog("Key Player", scale="Chromatic", pull=100, wave=52, bright=62, glide=60, open=18, close=160, vdelay=.5, tube=30, reverb=22, echo=12, press=70)
prog("Lead For Loops", scale="Minor Penta", key="C", pull=88, wave=90, bright=72, glide=45, open=12, close=110, tube=55, bias=50, cabinet="Horn", cabmix=55, echo=30, etime="1/8 D", reverb=16, wheelw=40)


def main():
    levels_file = root / "tools/bank_levels.json"
    levels = json.loads(levels_file.read_text()) if levels_file.exists() else {}
    if "--level" in sys.argv:
        for line in "\n".join(f.read_text() for f in sorted((root / "build").glob("levels?.txt"))).splitlines():
            parts = line.split("\t")
            if len(parts) < 4 or parts[0] != "LEVEL":
                continue
            name, rms, peak = parts[1], float(parts[2]), float(parts[3])
            now = levels.get(name, dict(PROGRAMS).get(name, {}).get("volume", panel.params[0][2]))
            step = min(TARGET_DB - rms, 20 * math.log10(PEAK_MAX / max(peak, 1e-6)))
            levels[name] = round(max(-30.0, min(6.0, now + step)), 1)
        levels_file.write_text(json.dumps(levels, indent=1) + "\n")
    names = [n for n, _ in PROGRAMS]
    assert len(set(names)) == len(names)
    out = ["// Written by tools/bank.py: do not edit.", "#pragma once", '#include "tz_params.h"', "namespace tz {",
           "struct BankValue { int id; float value; };", "struct BankProgram { const char* name; int count; BankValue values[64]; };",
           "static const BankProgram factoryBank[] = {"]
    for name, v in PROGRAMS:
        v = dict(v)
        if name in levels:
            v["volume"] = levels[name]
        for k, x in v.items():
            lo, hi = panel.params[panel.ID[k]][3:5]
            assert lo <= x <= hi, (name, k, x)
        assert len(v) <= 64 and len(name) <= 24, name
        items = ", ".join("{k%s, %gf}" % (k, x) if x != int(x) else "{k%s, %d}" % (k, x) for k, x in v.items())
        out.append('    {"%s", %d, {%s}},' % (name, len(v), items))
    out += ["};", "}"]
    (root / "src/tz_bank.h").write_text("\n".join(out) + "\n")
    print("bank: %d programs%s" % (len(PROGRAMS), "" if levels else " (not levelled yet)"))


if __name__ == "__main__":
    main()
